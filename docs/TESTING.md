# Testing and reading results

The driver saves its status and counters to:

    HKLM\SYSTEM\CurrentControlSet\Services\xmtlax\Parameters

Run `collect_probe.cmd` to dump them into `probe_results.txt`. While the adapter is running they're refreshed every few seconds.

## Phase 1–2: probe and power-up

| Value | Good result | Meaning |
|---|---|---|
| `ProbeStatus` | `0` | Card found and registers read. 1 = no 802.3 medium, 2/3 = no PCI resources, 4 = BAR too small, 5 = map failed, 6 = card not responding |
| `PciVenDev` | `0x27258086` | Intel AX210 |
| `CsrHwRev` | `0x420` | MAC type TY (AX210) |
| `CsrRfId` | `0x10d000` | RF type GF (Wi-Fi 6E radio) |
| `P2Status` | `0` | Powered up and read a valid MAC. 1 = clock never came up, 2 = NIC access refused, 3 = no valid MAC |
| `MacAddress` | | Should match the card's sticker |

## Phase 3: firmware boot

| `P3Status` | Meaning |
|---|---|
| **0** | Firmware booted and reported ALIVE OK |
| 10 / 11 | Firmware file missing / damaged |
| 12 / 13 / 14 | DMA setup failed |
| 20 / 21 | Card not ready / clock didn't start |
| 40 / 41 / 42 | No ALIVE / firmware error / hardware error |
| 50–53 | ALIVE bit but no valid ALIVE message |
| 98 / 99 | Skipped |

`P3Stage` = last step reached: 10 file, 20 DMA, 30 reset, 40 start, 50 kick, 60 wait ALIVE, 70 ALIVE, 80 message read, 85 phase 4, 87 phase 5, 90 cleaned up.
`P3AliveStatus` should be `0xcafe`.

## Phase 4: init

| `P4Status` | Meaning |
|---|---|
| **0** | Init complete and NVM read |
| 61 | PNVM never confirmed |
| 62 / 63 / 65 | No reply to `INIT_EXTENDED_CFG` / `NVM_ACCESS_COMPLETE` / `NVM_GET_INFO` |
| 64 | No `INIT_COMPLETE` |
| 66 | Firmware crashed (`P4FwErrInt`) |

`P4SkuFlags` bits: 0 = 2.4 GHz, 1 = 5 GHz, 2 = 11n, 3 = 11ac, 4 = 11ax.
`P4RxLog` lists every firmware packet, 8 bytes each: group, cmd, seq (2), length (2), first payload word (2).

## Phase 5: scan

| `P5Status` | Meaning |
|---|---|
| **0** | Scan finished |
| 70–75 | No reply to MCC / TX antenna / MAC / link / scan config / scan request |
| 76 | Scan never reported complete |
| 77 | Firmware crashed |
| 78 | No usable channels |

`P5Step`: 0 MCC, 1 antennas, 2 MAC, 3 link, 4 scan config, 5 scan request, 6 collecting, 7 done.
Networks are the `ScanNet00`, `ScanNet01`… values: `SSID | BSSID | channel | signal | security | Wi-Fi generation`.

## Phase 6: running adapter

| `P6Status` | Meaning |
|---|---|
| **0** | Running normally (polling, scanning, answering XP) |
| 95 | Adapter was stopped normally (disabled / shutdown) |
| 96 | Firmware crashed while running (`P4FwErrInt` has the error bits). Disable + Enable the adapter to restart it |

`P6ScansStarted` / `P6ScansDone`: background scans (every 60 s while not connected).
`P6ScanRequests`: scans XP asked for.
`BringUpPending` = 1 after a reboot means the last start crashed mid-way; the driver then stays off until `reset_crash_guard.cmd` is run.

## Phase 7: connecting

| `P7Status` | Meaning |
|---|---|
| **0** | Associated with the router |
| 1 | Network wasn't in the scan list |
| 11–17 | Firmware refused a setup step (PHY / RLC / link / activate / station / queue / session) |
| 20 / 21 | No authentication reply / router rejected it (`P7AuthStatus`) |
| 22 / 23 | No association reply / router rejected it (`P7AssocStatus`) |
| 77 | Firmware crashed |
| 78 / 79 | Couldn't set up receive packets / TX memory |
| 98 | Not tried yet |

| Value | Meaning |
|---|---|
| `P7Connects` / `P7Disconnects` | Successful joins / link drops |
| `P7DiscReason` | Last drop: 1 router kicked us, 2 XP disconnected, 3 WPA2 handshake timeout (30 s), 4 XP picked another network, 5 reconnect |
| `P7DeauthReason` | `0x1RRRR` with the router's 802.11 reason code (`0x0C` in the top byte = deauth, `0x0A` = disassoc) |
| `P7MediaUp` | Times XP was told "connected" |
| `P7EapolRx` / `P7EapolTx` | WPA2 handshake packets passed to XP / sent for XP |
| `P7KeysOk` | Keys installed in the card (2 per connection: pairwise + group) |
| `P7KeyErr` | `0x2NN` install failed for key NN, `0x4LL` unsupported key length LL (XP's random idle key is 32 bytes and is ignored) |
| `P7DataRx` / `P7DataTx` | Data packets in / out |
| `P7RxDecryptFail` | Encrypted packets the card couldn't decrypt (a few right after connecting is normal) |
| `P7CleanupOk` | Teardown steps that succeeded: `0x20` session, `0x10` queue, `0x08` station, `0x04` link off, `0x02` link reset, `0x01` PHY. `0xDExx` = firmware crashed during teardown |
| `P7SsidRepeats` | Times XP asked again for the network we're already on (ignored) |
| `P7NoMatch` | XP asked for a network that isn't visible (XP does this on purpose when idle) |

## Phase 8: speed

| Value | Meaning |
|---|---|
| `P8Ht` | bits: 1 HT, 2 WMM, 4 two streams, 8 short GI, 0x10 LDPC, 0x20 CTS protection |
| `P8PostAssoc` | 1 link QoS set, 2 rate control set, 4 HT rates live (7 = all good) |
| `P8LinkSpeed` | speed shown to Windows (100 bps units: 1444000 = 144.4 Mbps) |
| `P8IntState` | 1 interrupts on, 3 off by registry, 4 no IRQ, `0x2xx` registering failed (polling) |
| `P8Isr` / `P8IntDpc` | interrupts handled |
| `P8AddbaReqs` / `P8BaAccepted` / `P8BaActive` | router aggregation requests / accepted / sessions live |
| `P8BaStored` / `P8BaFlushes` / `P8BaDropped` | frames reordered / gaps given up on / duplicates dropped |
| `P8TxRate` / `P8TxMgmtRate` / `P8TxRetries` / `P8TxFailed` | TX rate used, air retries, unacknowledged frames |
| `P8Power` | 1 device power set, 2 MAC power set (3 = power save off) |
| `P8DiscLog` | last 4 drops: code (low byte = reason) + seconds connected |
| `P8WantSsid` / `P8VisibleAtConnect` | network XP asked for / networks visible at the last connect |

`speedtest.cmd` (release zip) writes `speed_results.txt`: router + internet pings, a 1-connection and a 4-connection download.

## Test log

Tested by [MrChairmannn](https://github.com/MrChairmannn).

| Date | Build | Hardware | Result |
|---|---|---|---|
| 2026-12-07 | Phase 2 | AX210 (subsys `0x0024`), Eee PC, XP x86 | ✅ MAC read from OTP |
| 2026-12-07 | Phase 3 | same | ✅ ALIVE `0xCAFE`, firmware 86.fb5c9aeb |
| 2026-12-07 | Phase 4 | same | ✅ PNVM SKU `0x610D0` loaded, INIT_COMPLETE, NVM: 11ax, 2x2, 110 channels |
| 2026-12-07 | 0.5.0 | same | ❌ Firmware assert on `MCC_UPDATE` (sent as group 0) |
| 2026-12-07 | 0.5.1 | same | ✅ 38 channels scanned, 7 networks on 2.4 + 5 GHz |
| 2026-12-07 | 0.6.0 | same | ✅ Stays loaded, networks in XP's wireless list |
| 2026-12-07 | 0.7.0 | same | ❌ No auth reply seen (short frames were filtered), firmware crash on teardown |
| 2026-12-07 | 0.7.1 | same | ✅ Authenticated + associated (AID 1), router sent WPA2 message 1. Teardown crash at link deactivate |
| 2026-12-07 | 0.7.2 | same | ⚠️ WPA2 handshake completes, data flows, but reconnect loop |
| 2026-12-07 | 0.7.3 | same | ✅ **Connected** to a WPA2 router (2.4 GHz, 54 Mbps), stays connected, keys installed, data both ways |
| 2026-12-08 | 0.8.0 | same | ✅ Wi-Fi 4 mode: 144.4 Mbps link, 2 streams, rate control live, no disconnects |
| 2026-12-08 | 0.8.1 | same | ✅ Interrupts + 2 RX aggregation sessions, reorder buffer working; ~10 Mbps single download |
| 2026-12-08 | 0.8.2 | same | ❌ Download died after 0.4 MB (TX write pointer wrapped at ring size) |
| 2026-12-08 | 0.8.3 / 0.8.4 | same | ❌ Never joined (scan aborted on every connect request) |
| 2026-12-09 | 0.8.5 | same | ✅ Stable; **9.8 Mbps** with 1 connection (XP TCP window limit), **31.9 Mbps** with 4 connections, 0 RX drops |
