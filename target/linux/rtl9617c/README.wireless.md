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

## Known gaps — read before building

- PonWRT's `202-native-wifi-ne.patch` was **not** merged: it patches the old
  `rtl9617c-xram`/`rtl9617c-eth` driver layout, while this tree uses the
  Taurus NI driver (`drivers/net/ethernet/realtek/rtl9617c/`).
- `rtl9617c-wifi.c` and `rtl9617c-wifi-format.h` were copied for reference but
  are **not** added to the driver Makefile. The Taurus NI driver here does not
  provide the `rtl9617c_ni_wifi_*()` API they require, so the AP driver still
  has unresolved `rtl9617c_wifi_setup_tc()`, `rtl9617c_wifi_peer_route()` and
  `rtl9617c_wifi_id()` symbols. Porting that NI API is required before a
  wireless build can succeed.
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
