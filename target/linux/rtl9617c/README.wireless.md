# TYFZA1 wireless merge

This branch carries the wireless portion of
[nKsyn/PonWRT-TYFZA1](https://github.com/nKsyn/PonWRT-TYFZA1) (`main`,
`80c5abe2`) into `rtl9617c-immortalwrt` (`master`, `410d43d9`).

## What was merged

| Area | Destination |
| :--- | :--- |
| RTL8852C / RTL8192XB native AP driver | `target/linux/rtl9617c/files-6.18/drivers/net/wireless/realtek/rtl_ax_ap/` |
| Wi-Fi platform headers | `target/linux/rtl9617c/files-6.18/include/linux/rtl9617c-*.h`, `tyfza1-led.h` |
| PE radio firmware sources | `target/linux/rtl9617c/pe/` |
| PE firmware build / ISA check | `scripts/build_pe_radio_wd.sh`, `scripts/check_pe_isa.py`, `tools/verify_wifi_ne_payload.py` |
| Kernel Wi-Fi / mac80211 patches | `target/linux/rtl9617c/patches-6.18/8*.patch` (renumbered from PonWRT `2xx`) |
| Package patches | `wireless-regdb`, `iwinfo`, `rpcd`, `hostapd`, `wifi-scripts` |
| LuCI radio patches | `target/linux/rtl9617c/luci-patches/` |
| Kernel config, target packages, board defaults | `config-6.18`, `modules.mk`, `Makefile`, `base-files/etc/board.d/03_wireless`, `uci-defaults/92-tyfza1-wireless-country` |
| Design notes and measurements | `docs/wireless/` |

## Adaptations made

- Driver Kconfig now uses this tree's symbols: `ARCH_REALTEK_TAURUS` and
  `RTL9617C_NI` instead of `ARCH_RTL9617C` / `RTL9617C_XRAM_ETH`; the
  non-existent `LEDS_TYFZA1` select was dropped.
- Kernel patches were renumbered into the 8xx range so they do not collide
  with this tree's existing 3xx–7xx patches.
- Package patch headers were rewritten to be package-relative where the
  original used OpenWrt-tree-relative paths (`wireless-regdb`, `wifi-scripts`).
- The PE build script now resolves sources under `target/linux/rtl9617c/pe/`.

## Taurus NI Wi-Fi interface port

The PonWRT `202-native-wifi-ne.patch` semantics are now provided natively by
this tree's Taurus NI driver:

- `ni/ni_wifi.c` implements `rtl9617c_ni_wifi_attach()`, `_detach()`, `_id()`,
  `_enabled()`, `_peer_route()` and `_lookup()`. Each VIF owns an FE port
  identity (source 18, destination 16, llid = NE interface ID).
- `ni/ni_dma.c` adds `rtl_ni_dma_tx_wifi()`: an Ethernet frame is reinjected
  with the NE lookup command in the descriptor control word and no DMA_LSO
  header, matching the native PonWRT TX path.
- `ni/ni_qm.c` dispatches EPP frames carrying a Wi-Fi ID to the radio
  endpoint, including the full-header FE-miss metadata case; ordinary LAN/PON
  frames keep the existing `rtl_ni_qm_deliver()` path.
- `rtl9617c-wifi.c` is built into `rtl9617c-ni` and registers its netdevice
  notifier from the NI probe (`rtl_wifi_start()` / `rtl_wifi_stop()`).
- `802-native-wifi-ne.patch` supplies `skb->rtl9617c_wifi_miss`; all 8xx Wi-Fi
  patches use this tree's `CONFIG_ARCH_REALTEK_TAURUS` symbol.
- `803-mac80211-encap-tx-band.patch` and `824-rtl9617c-wifi-udp-fraglist-ipids.patch`
  were rebased onto kernel 6.18.64 (MLD band handling and the
  `CONFIG_RTL9617C_SKB_EXT` guard used by this tree's 664 patch).
- The AX3000 datapath patch (`833`) is carried together with its PonWRT
  bridge/UDP local-egress dependencies, rebased as `827` (local UDP egress
  queue), `828` (linear UDP send checksum), and `829` (neighbour egress).
  All 8xx Wi-Fi patches were dry-run applied against kernel 6.18.64 with
  this tree's existing patches before the run.

## Per-peer hardware routes

`rtl_fe_wifi_peer_route()` in `fe/fe_main.c` mirrors PonWRT's station routing:
a non-zero `destination` registers/updates a peer (STA VIFs use one peer, AP
VIFs match by station MAC) and rewrites the MCGID of every installed flow
whose output is that VIF. Each action entry is aged out, patched in the
shared action table and re-published. A zero `destination` withdraws the peer
and restores the port's default MCGID. Peer records are released when the
FE port is flushed, removed or destroyed.

## Remaining limitations

- This branch has **not** been compile-tested or flashed.

## PE firmware

```sh
sh scripts/build_pe_radio_wd.sh artifacts/pe-wd
cp artifacts/pe-wd/pe-tx-code.h \
   target/linux/rtl9617c/files-6.18/drivers/net/wireless/realtek/rtl_ax_ap/
```

Requires `clang-18`, `ld.lld-18` and `llvm-objcopy-18`.

## LuCI patches

After `./scripts/feeds update -a && ./scripts/feeds install -a`:

```sh
sh target/linux/rtl9617c/luci-patches/apply-luci-patches.sh .
```
