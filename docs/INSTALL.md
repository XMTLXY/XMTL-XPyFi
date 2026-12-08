# XMTL-XPyFi 6 (alpha)

Wi-Fi driver for the **Intel Wi-Fi 6E AX210** on **Windows XP SP3 x86**.
Connects to WPA2-Personal networks (54 Mbps max in this version).

## Install
1. Extract this whole folder. Keep all the files together.
2. **Make a System Restore point.**
3. Device Manager → the AX210 (*Network Controller*) → **Update Driver** → *No, not this time* →
   *Install from a list or specific location* → *Don't search* → **Have Disk** → pick `xmtlax.inf` →
   **Continue Anyway**.
4. Restart.
5. Wireless icon → pick your network → enter the password → **Connect**.

## If something goes wrong
- Run `collect_probe.cmd` and send `probe_results.txt` (see `TESTING.md`).
- Card stopped finding networks: Network Connections → right-click the adapter → **Disable**, then **Enable**.
- Driver stays off after a crash: run `reset_crash_guard.cmd`, then Disable + Enable.

## Remove
Uninstall the device in Device Manager, then delete `xmtlax.sys` and the two `iwlwifi-ty-a0-gf-a0*` files from `C:\WINDOWS\system32\drivers`.

Not affiliated with Intel or Microsoft. MIT License (see `LICENSE`, `THIRD_PARTY.md`).
