@echo off
setlocal
rem XMTL-XPyFi speed test - writes speed_results.txt next to this file
cd /d "%~dp0"
set OUT=speed_results.txt
set KEY=HKLM\SYSTEM\CurrentControlSet\Services\xmtlax\Parameters

echo XMTL-XPyFi speed test - %date% %time% > %OUT%
echo Running... this takes about 2-3 minutes. Keep the window open.

echo. >> %OUT%
echo ==== ipconfig ==== >> %OUT%
ipconfig /all >> %OUT%

set GW=
for /f "tokens=2 delims=:" %%a in ('ipconfig ^| find "Default Gateway"') do (
    for /f "tokens=1" %%b in ("%%a") do if not defined GW set GW=%%b
)
echo Router: %GW%

echo. >> %OUT%
echo ==== 1. Wi-Fi link to router (50 big pings, %GW%) ==== >> %OUT%
echo [1/4] Pinging router (Wi-Fi link only)...
if defined GW (ping -n 50 -l 1400 %GW% >> %OUT%) else (echo no gateway found >> %OUT%)

echo. >> %OUT%
echo ==== 2. Internet latency (20 pings to 8.8.8.8) ==== >> %OUT%
echo [2/4] Pinging the internet...
ping -n 20 8.8.8.8 >> %OUT%

echo. >> %OUT%
echo ==== driver counters BEFORE download ==== >> %OUT%
reg query %KEY% /v P7DataRx >> %OUT% 2>nul
reg query %KEY% /v P7DataTx >> %OUT% 2>nul
reg query %KEY% /v P7TxDrop >> %OUT% 2>nul
reg query %KEY% /v P7RxDrop >> %OUT% 2>nul
reg query %KEY% /v P8Isr >> %OUT% 2>nul
reg query %KEY% /v P8BaStored >> %OUT% 2>nul
reg query %KEY% /v P8BaFlushes >> %OUT% 2>nul
reg query %KEY% /v P8TlcRate >> %OUT% 2>nul

echo. >> %OUT%
echo ==== 3a. Download speed, 1 connection (20 s) ==== >> %OUT%
echo [3/4] Downloading: 1 connection for 20 seconds...
xmtlnet.exe http://ipv4.download.thinkbroadband.com/100MB.zip 20 1 >> %OUT%

echo. >> %OUT%
echo ==== 3b. Download speed, 4 connections (20 s) ==== >> %OUT%
echo [3/4] Downloading: 4 connections for 20 seconds...
xmtlnet.exe http://ipv4.download.thinkbroadband.com/100MB.zip 20 4 >> %OUT%

echo. >> %OUT%
echo ==== driver counters AFTER download (saved every 5 s) ==== >> %OUT%
ping -n 7 127.0.0.1 > nul
reg query %KEY% /v P7DataRx >> %OUT% 2>nul
reg query %KEY% /v P7DataTx >> %OUT% 2>nul
reg query %KEY% /v P7TxDrop >> %OUT% 2>nul
reg query %KEY% /v P7RxDrop >> %OUT% 2>nul
reg query %KEY% /v P8Isr >> %OUT% 2>nul
reg query %KEY% /v P8BaStored >> %OUT% 2>nul
reg query %KEY% /v P8BaFlushes >> %OUT% 2>nul
reg query %KEY% /v P8TlcRate >> %OUT% 2>nul

echo. >> %OUT%
echo ==== 4. Wi-Fi link to router while idle again ==== >> %OUT%
echo [4/4] Pinging router again...
if defined GW ping -n 20 -l 1400 %GW% >> %OUT%

echo.
echo Done! Send speed_results.txt
type %OUT% | find "RESULT"
type %OUT% | find "Lost"
pause
