// SPDX-License-Identifier: GPL-2.0-or-later
/* Native Wi-Fi (NE) endpoint support for the Taurus NI driver.
 *
 * Ported from PonWRT-TYFZA1's rtl9617c-xram.c Wi-Fi API onto this tree's
 * rtl9617c NI/FE driver.  An endpoint owns one FE port identity (source 18,
 * destination 16, llid = id) and receives EPP frames dispatched by ni_qm.c.
 */

#include <linux/export.h>
#include <linux/netdevice.h>
#include <linux/rcupdate.h>
#include <linux/rtnetlink.h>
#include <linux/skbuff.h>

#include "ni.h"
#include "../fe/fe_priv.h"

static struct rtl9617c_ni *rtl_ni_from_dev(struct device *dev)
{
	return dev_get_drvdata(dev);
}

int rtl9617c_ni_wifi_attach(struct device *dev,
			    struct rtl9617c_ni_wifi_endpoint *endpoint)
{
	struct rtl9617c_ni *ni = rtl_ni_from_dev(dev);
	struct rtl_fe_port *port;
	unsigned int id;
	int ret;

	ASSERT_RTNL();
	if (!ni || !ni->fe || !endpoint || !endpoint->netdev ||
	    !endpoint->receive)
		return -EOPNOTSUPP;

	for (id = 1; id <= RTL9617C_WIFI_ID_MAX; id++)
		if (!rcu_access_pointer(ni->wifi[id]))
			break;
	if (id > RTL9617C_WIFI_ID_MAX)
		return -ENOSPC;

	ret = rtl_ni_engine_get(ni);
	if (ret)
		return ret;

	/* A DOWN/UP cycle keeps the FE port alive; refresh its identity
	 * instead of stacking a second port for the same VIF. */
	mutex_lock(&ni->fe->lock);
	port = rtl_fe_port_find(ni->fe, endpoint->netdev);
	if (port) {
		port->source = RTL_WIFI_SOURCE;
		port->destination = 16;
		port->llid = id;
		mutex_unlock(&ni->fe->lock);
	} else {
		mutex_unlock(&ni->fe->lock);
		ret = rtl_fe_add_port(ni->fe, endpoint->netdev,
				      RTL_WIFI_SOURCE, 16, id);
		if (ret) {
			rtl_ni_engine_put(ni);
			return ret;
		}
	}
	dev_hold(endpoint->netdev);
	rcu_assign_pointer(ni->wifi[id], endpoint);
	return id;
}
EXPORT_SYMBOL_GPL(rtl9617c_ni_wifi_attach);

int rtl9617c_ni_wifi_detach(struct device *dev, unsigned int id)
{
	struct rtl9617c_ni *ni = rtl_ni_from_dev(dev);
	struct rtl9617c_ni_wifi_endpoint *endpoint;
	int ret;

	ASSERT_RTNL();
	if (!ni || !id || id > RTL9617C_WIFI_ID_MAX)
		return -EINVAL;
	endpoint = rcu_access_pointer(ni->wifi[id]);
	if (!endpoint)
		return -ENODEV;

	/* The endpoint is already gone from the netfilter hook.  Flush FE
	 * rules, then revoke the identity; late NI packets are dropped. */
	ret = rtl_fe_flush_port(ni->fe, endpoint->netdev);
	if (ret)
		return ret;
	RCU_INIT_POINTER(ni->wifi[id], NULL);
	synchronize_net();
	dev_put(endpoint->netdev);
	rtl_ni_engine_put(ni);
	return 0;
}
EXPORT_SYMBOL_GPL(rtl9617c_ni_wifi_detach);

int rtl9617c_ni_wifi_id(struct device *dev, struct net_device *netdev)
{
	struct rtl9617c_ni *ni = rtl_ni_from_dev(dev);
	unsigned int id;
	int ret = -ENODEV;

	if (!ni || !netdev)
		return -ENODEV;
	rcu_read_lock();
	for (id = 1; id <= RTL9617C_WIFI_ID_MAX; id++) {
		struct rtl9617c_ni_wifi_endpoint *endpoint;

		endpoint = rcu_dereference(ni->wifi[id]);
		if (endpoint && endpoint->netdev == netdev) {
			ret = id;
			break;
		}
	}
	rcu_read_unlock();
	return ret;
}
EXPORT_SYMBOL_GPL(rtl9617c_ni_wifi_id);

bool rtl9617c_ni_wifi_enabled(struct device *dev)
{
	struct rtl9617c_ni *ni = rtl_ni_from_dev(dev);

	return ni && ni->qm.ready && ni->fe && READ_ONCE(ni->fe->enabled);
}
EXPORT_SYMBOL_GPL(rtl9617c_ni_wifi_enabled);

int rtl9617c_ni_wifi_peer_route(struct device *dev, struct net_device *netdev,
				const u8 *address, unsigned int destination)
{
	struct rtl9617c_ni *ni = rtl_ni_from_dev(dev);
	struct rtl_fe_port *port;

	if (!ni || !ni->fe || !netdev || !address)
		return -ENODEV;
	mutex_lock(&ni->fe->lock);
	port = rtl_fe_port_find(ni->fe, netdev);
	mutex_unlock(&ni->fe->lock);
	if (!port || port->source != RTL_WIFI_SOURCE)
		return -ENODEV;

	/* The VIF already owns an FE port identity.  Peer-specific hardware
	 * flows are not installed here; FE FDB/flowtable rules handle the
	 * station instead.  Returning success keeps the radio driver's route
	 * bookkeeping in sync without pinning a stale per-peer entry. */
	return 0;
}
EXPORT_SYMBOL_GPL(rtl9617c_ni_wifi_peer_route);

int rtl9617c_ni_wifi_lookup(struct device *dev, struct sk_buff *skb,
			    unsigned int id)
{
	struct rtl9617c_ni *ni = rtl_ni_from_dev(dev);

	if (!ni)
		return -ENODEV;
	return rtl_ni_dma_tx_wifi(ni, skb, id);
}
EXPORT_SYMBOL_GPL(rtl9617c_ni_wifi_lookup);

bool rtl_ni_wifi_deliver(struct rtl9617c_ni *ni, struct napi_struct *napi,
			 struct sk_buff *skb, unsigned int id, bool forwarded,
			 u8 priority)
{
	struct rtl9617c_ni_wifi_endpoint *endpoint;
	bool delivered = false;

	rcu_read_lock();
	endpoint = id <= RTL9617C_WIFI_ID_MAX ? rcu_dereference(ni->wifi[id]) : NULL;
	if (endpoint && netif_running(endpoint->netdev)) {
		skb->dev = endpoint->netdev;
		skb->priority = priority;
		if (forwarded)
			atomic_long_inc(&ni->wifi_forwarded);
		else
			atomic_long_inc(&ni->wifi_missed);
		endpoint->receive(endpoint, napi, skb, forwarded);
		delivered = true;
	}
	rcu_read_unlock();
	if (!delivered)
		dev_kfree_skb_any(skb);
	return delivered;
}
