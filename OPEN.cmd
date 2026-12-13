@echo off
setlocal
cd /d "%~dp0"
start "" "Windows\DARKFORGE.exe"
if errorlevel 1 pause
