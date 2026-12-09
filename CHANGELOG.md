# Changelog

## 0.8.5 – Phase 8: speed update 🚀
- **Wi-Fi 4 (802.11n):** HT capabilities + WMM in the association, 2x2 MIMO, short GI, LDPC/STBC when the router supports them (144.4 Mbps link)
- **Rate control:** firmware TLC configured after association; EDCA parameters from the router's WMM element; HT/ERP protection flags
- **RX aggregation:** accepts ADDBA (firmware BAID session), Linux-style reorder buffer, firmware frame-release handling, 100 ms hole timeout
- **Interrupts:** legacy INTx with ISR/DPC (XP has no MSI); 20 ms poll kept as a backup; `UseInterrupts = 0` in the registry turns them off
- 128 receive buffers, 64-entry send queue
- Packet counters (OID_GEN_XMIT_OK / RCV_OK) and link speed reported to Windows
- Power save off + 25 s keep-alive
- Fix: EDCA traffic classes were mapped one TX FIFO off from what the firmware expects
- Diagnostics: disconnect log, TX rate/retries, interrupt and aggregation counters
- New: `speed_tweak.cmd` (XP TCP window scaling, with undo) and `speedtest.cmd` / `xmtlnet.exe` (1 vs 4 connection download test)
- Dev history: 0.8.2–0.8.4 had regressions (TX write pointer wrapped at the ring size instead of 65536, scan abort on every connect request, wrong power command size), all fixed in 0.8.5; the experimental QoS data queue is off by default (`QosTx = 1` to try it)

## 0.7.3 – Phase 7: first working connection 🎉
- **Connects to WPA2-Personal networks** and stays connected (tested: 2.4 GHz, 54 Mbps)
- Fix: XP re-asking for the network it's already connecting to no longer tears down a working link (reconnect loop)
- XP's random "idle" key is accepted and ignored instead of failing the request

## 0.7.2 – Phase 7b: WPA2
- Stays associated and reports media connect to NDIS
- EAPOL frames passed to and from XP's Wireless Zero Config; `OID_802_11_ASSOCIATION_INFORMATION` with the real request/response IEs
- `OID_802_11_ADD_KEY` → `SEC_KEY_CMD` (CCMP pairwise + group keys), hardware encryption/decryption
- Data path: 802.3 ↔ 802.11 conversion, NDIS packet indications, send path on the AP queue
- Disconnect handling (router deauth, `OID_802_11_DISASSOCIATE`, network change, 30 s handshake timeout)
- Teardown now follows Linux (full link command, link remove + re-add), fixing the firmware crash on disconnect

## 0.7.1 – Phase 7a fix
- Authentication replies (30 bytes) were dropped by a beacon-size filter
- Queue remove command sent at full size

## 0.7.0 – Phase 7a: association
- PHY context, RLC, link activation, station, management TX queue, session protection
- Authentication + association request (with RSN IE), management TX path (gen3 TX command)

## 0.6.0 – Phase 6: running adapter
- Driver stays loaded as a normal wireless adapter (no more Code 10)
- 20 ms poll timer, background scans, `OID_802_11_BSSID_LIST_SCAN` / `BSSID_LIST` with IEs for XP's network list
- Crash guard (`BringUpPending`) and registry status saves from a work item

## 0.5.1 – Phase 5 fix
- Legacy (group 0) commands are now sent as `LONG_GROUP` (1), like Linux `iwl_trans_send_cmd`. The firmware asserted on `MCC_UPDATE` sent as group 0.

## 0.5.0 – Phase 5 (testing)
- First Wi-Fi scan: LAR regulatory (`MCC_UPDATE`), TX antennas, MLD MAC + link, scan config v5, UMAC scan request v17 (passive, 2.4 + 5 GHz)
- Beacon/probe-response parser, results saved as readable `ScanNetNN` strings
- Renamed to **XMTL-XPyFi 6**

## 0.4.0 – Phase 4
- Host command channel (gen2 TFDs, wide headers) and RX ring processing with restocking
- PNVM calibration loading (fragmented format), `INIT_EXTENDED_CFG`, `NVM_ACCESS_COMPLETE`, `INIT_COMPLETE`, `NVM_GET_INFO`

## 0.3.0 – Phase 3
- Firmware boot to ALIVE: TLV parsing, DMA placement of LMAC/UMAC/paging sections, gen3 context info, IML, RX/TX rings
- One-shot arming, stage markers flushed to disk, polled with interrupts masked, clean DMA shutdown

## 0.2.0 – Phase 2
- APM power-up, NIC access, MAC address from CSR strap/OTP

## 0.1.0 – Phase 1
- NDIS 5.1 miniport skeleton, PCI and CSR register probe
