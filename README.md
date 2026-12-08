# XMTL-XPyFi 6

**Wi-Fi 6 hardware on Windows XP.** A from-scratch NDIS 5.1 driver that runs an Intel Wi-Fi 6E AX210 card on Windows XP x86.

> [!WARNING]
> **Alpha.** It connects to WPA2-Personal networks on real hardware, but it's early.
> It's a kernel driver that uses DMA, so **make a System Restore point before installing**.

## Status

| Phase | What it does | Status |
|---|---|---|
| 1 | Find the card, read chip IDs | ✅ Working |
| 2 | Power-up, read MAC address | ✅ Working |
| 3 | Boot Intel firmware to ALIVE | ✅ Working (firmware v86) |
| 4 | Command channel, calibration (PNVM), init, NVM read | ✅ Working (Wi-Fi 6, 2x2, 110 channels) |
| 5 | Wi-Fi scan (2.4 + 5 GHz) | ✅ Working |
| 6 | Runs as a normal adapter, networks show in XP's wireless list | ✅ Working |
| 7 | Join a network + WPA2-Personal through XP's Wireless Zero Config | ✅ Working |
| 8 | Speed (Wi-Fi 4/5/6 rates), interrupts, packet counters, sleep/resume | ⏳ Next (part of 6E) |
| 9 | 6 GHz + WPA3 (becomes **XMTL-XPyFi 6E**) | ⏳ Planned |

## Roadmap

| | Milestone | Status |
|---|---|---|
| 1 | **Wi-Fi 6:** Intel AX210 working on Windows XP x86 | ✅ Done (v0.7.3, alpha, 54 Mbps for now) |
| 2 | **Wi-Fi 6E:** 6 GHz + WPA3, full Wi-Fi 6 speeds → **XMTL-XPyFi 6E** | ⏳ Next |
| 3 | **More Intel Wi-Fi 6E cards** (beyond the AX210) | ⏳ Planned |
| 4 | **Windows XP x64** build | ⏳ Planned |
| 5 | **Wi-Fi 7** cards | 💭 Maybe, if possible |

Tested on real hardware: an Intel AX210 mini PCIe card in an ASUS Eee PC running Windows XP SP3 x86, connected to a WPA2/WPA3 router on 2.4 GHz.

### What works
- Shows up as a wireless adapter. **View Available Wireless Networks** lists nearby 2.4 and 5 GHz networks
- Connects to **WPA2-Personal (AES)** networks with XP's built-in wireless manager (no extra software). Open networks should work too but haven't been tested yet
- Encryption is done in hardware by the card
- Stays connected; reconnects when you pick another network

### Known limitations (alpha)
- Connects in legacy 802.11a/g mode only: **54 Mbps max** for now
- No WPA3, no WPA2-Enterprise, no TKIP/WEP
- No 6 GHz yet
- The card is polled every 20 ms instead of using interrupts (a bit more CPU use)
- The adapter's Sent/Received packet counters stay at 0
- No sleep/hibernate support yet: disable the adapter before sleeping
- No background scans while connected, so the network list doesn't refresh until you disconnect
- **Connection can be spotty:** it sometimes disconnects out of the blue. Reconnect from the wireless icon

## Supported hardware

| Card | PCI ID | Status |
|---|---|---|
| Intel Wi-Fi 6E AX210 (and AX210-based cards like the MPE-AXE3000H) | `PCI\VEN_8086&DEV_2725` | ✅ Tested |

Other Intel Wi-Fi 6/6E/7 chips share most of this code in Linux, so they may get added later. Non-Intel chips (Realtek, MediaTek, Qualcomm) would each need their own driver.

**OS:** Windows XP x86 (32-bit), **SP3** (or SP2 with the WPA2 update, KB893357). XP x64 isn't supported yet.

## Installing

1. Download the latest zip from [Releases](https://github.com/XMTLXY/XMTL-XPyFi/releases) and extract the **whole** folder.
   `xmtlax.sys`, `xmtlax.inf` and both Intel firmware files must be in the same folder.
2. **Make a System Restore point.**
3. Device Manager → the AX210 (*Network Controller* under *Other devices*, or *XMTL-XPyFi 6* if an older build is installed) →
   **Update Driver** → *No, not this time* → *Install from a list or specific location* → *Don't search* →
   **Have Disk** → pick `xmtlax.inf` → **Continue Anyway** on the unsigned-driver warning.
4. Restart.
5. Click the wireless icon (or **View Available Wireless Networks**), pick your network, enter the password, **Connect**.

If something goes wrong, run `collect_probe.cmd` and attach `probe_results.txt` to an issue. See [docs/TESTING.md](docs/TESTING.md) for what every value means.

### Safety features
- **Crash guard:** if the card's start-up is interrupted by a crash, the driver stays off on the next boot instead of crash-looping. Run `reset_crash_guard.cmd` to re-enable it.
- **Status saved to the registry** as it goes, so a crash still leaves a trail.
- **Clean shutdown:** the card's DMA is always stopped and the card reset before memory is freed.
- **Firmware crash handling:** if the card's firmware crashes, the driver reports "disconnected" instead of taking Windows down. Disable + Enable the adapter to restart it.

To remove it: uninstall the device in Device Manager and delete `C:\WINDOWS\system32\drivers\xmtlax.sys` and the two `iwlwifi-ty-a0-gf-a0*` files in `system32\drivers`.

## Building

The driver is cross-compiled on Linux. No Windows DDK needed.

```sh
sudo apt install gcc-mingw-w64-i686 python3-pefile
./build.sh            # -> out/xmtlax.sys
./make_release.sh     # -> out/XMTL-XPyFi-<version>.zip (driver + INF + scripts + firmware)
```

`include/ndis.h` is the mingw-w64 DDK header with three small fixes (see [THIRD_PARTY.md](THIRD_PARTY.md)).

## How it works

XP's network stack is NDIS 5.1, while Intel's own Wi-Fi 6 drivers need Windows 10's NDIS 6 + WDI, so they can't be ported. XMTL-XPyFi is a new NDIS 5.1 miniport written from scratch. It talks to the card the same way Linux's `iwlwifi` driver does:

- **Boot:** places the firmware in DMA memory, builds the gen3 context info and RX/TX rings, kicks the card's self-loader and waits for **ALIVE**
- **Init:** hands over the PNVM calibration data for the card's SKU, waits for **INIT_COMPLETE**, reads the NVM
- **Scan:** sets the regulatory domain (LAR), registers a station MAC + link (MLD API), runs UMAC scans and parses beacons into XP's network list
- **Connect:** sets up a PHY context, link, station and TX queue, sends authentication and association frames, then hands the WPA2 4-way handshake to XP's Wireless Zero Config and installs the keys it returns in the card
- **Data:** converts between Ethernet and 802.11 frames; the card encrypts and decrypts (CCMP)

Register layouts and command structures are checked at compile time against the Linux definitions.

## Credits

* Vibecoded by: [XMTLXY](https://github.com/XMTLXY)
* AI used: [Claude Code](https://claude.com/claude-code) (Claude Opus 5.5)
* Hardware testing: [MrChairmannn](https://github.com/MrChairmannn)
* AX210 register map and boot, init, scan and connect sequences: based on the Linux [iwlwifi](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/tree/drivers/net/wireless/intel/iwlwifi) driver (BSD-3-Clause, dual-licensed with GPL-2.0)
* Firmware: Intel's `iwlwifi-ty-a0-gf-a0` firmware and PNVM from [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git), unmodified (Intel redistribution licence)
* NDIS headers: [mingw-w64](https://www.mingw-w64.org/) DDK headers, originally from ReactOS (public domain)

Intel is a trademark of Intel Corporation. Windows and Windows XP are trademarks of Microsoft. Wi-Fi 6 and Wi-Fi 6E are trademarks of the Wi-Fi Alliance. XMTL-XPyFi is not affiliated with or endorsed by Intel, Microsoft or the Wi-Fi Alliance.

## License

XMTL-XPyFi is released under the [MIT License](https://github.com/XMTLXY/XMTL-XPyFi/blob/main/LICENSE). The Linux-derived code, the Intel firmware and the NDIS headers keep their own terms; see `LICENSE` and [THIRD_PARTY.md](THIRD_PARTY.md).
