@echo off
title XMTL-XPyFi 6 - collect probe results
echo Collecting probe results...
echo.
reg query HKLM\SYSTEM\CurrentControlSet\Services\xmtlax\Parameters > "%~dp0probe_results.txt" 2>&1
echo. >> "%~dp0probe_results.txt"
echo ==== Device info ==== >> "%~dp0probe_results.txt"
ver >> "%~dp0probe_results.txt"
type "%~dp0probe_results.txt"
echo.
echo Saved to probe_results.txt - send that file back.
pause
