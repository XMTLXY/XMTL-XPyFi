@echo off
title XMTL-XPyFi 6 - reset crash guard
echo If the driver crashed during start-up, it won't try again until this is reset.
echo After this, go to Device Manager, right-click the XMTL-XPyFi 6 adapter,
echo click Disable, then Enable (or just reboot).
echo.
reg add HKLM\SYSTEM\CurrentControlSet\Services\xmtlax\Parameters /v BringUpPending /t REG_DWORD /d 0 /f
echo.
pause
