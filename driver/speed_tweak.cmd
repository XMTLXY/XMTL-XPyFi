@echo off
setlocal
rem XMTL-XPyFi speed tweak for Windows XP
rem Turns on TCP window scaling (RFC 1323) and a 512 KB TCP window, so a single
rem download is no longer capped at ~10 Mbps. System-wide; needs a restart.
set KEY=HKLM\SYSTEM\CurrentControlSet\Services\Tcpip\Parameters
set BACKUP=%~dp0tcpip_backup.reg

echo.
echo  XMTL-XPyFi speed tweak (Windows XP TCP window scaling)
echo  -------------------------------------------------------
echo  Stock XP limits each download to 64 KB "in flight", which caps a single
echo  download at about 10 Mbps to a server ~50 ms away. This lets it go much faster.
echo  It changes TCP for the whole PC (not just Wi-Fi). You can undo it any time.
echo.
echo   1 = Enable the tweak
echo   2 = Undo (back to XP defaults)
echo   3 = Exit
echo.
set /p CH=Choose 1, 2 or 3: 
if "%CH%"=="1" goto enable
if "%CH%"=="2" goto undo
goto end

:enable
if not exist "%BACKUP%" (
    reg export "%KEY%" "%BACKUP%" > nul 2>&1
    if exist "%BACKUP%" echo Backup of your current settings saved: tcpip_backup.reg
)
reg add "%KEY%" /v Tcp1323Opts /t REG_DWORD /d 1 /f > nul
reg add "%KEY%" /v TcpWindowSize /t REG_DWORD /d 513920 /f > nul
reg add "%KEY%" /v GlobalMaxTcpWindowSize /t REG_DWORD /d 513920 /f > nul
if errorlevel 1 (
    echo.
    echo  Failed. Run this as an Administrator.
    goto end
)
echo.
echo  Done: window scaling ON, TCP window 512 KB.
echo  RESTART the PC for it to take effect.
goto end

:undo
reg delete "%KEY%" /v Tcp1323Opts /f > nul 2>&1
reg delete "%KEY%" /v TcpWindowSize /f > nul 2>&1
reg delete "%KEY%" /v GlobalMaxTcpWindowSize /f > nul 2>&1
echo.
echo  Done: back to XP defaults. RESTART the PC for it to take effect.
if exist "%BACKUP%" echo  (If you had custom TCP settings before, double-click tcpip_backup.reg to restore them.)
goto end

:end
echo.
pause
