@echo off
cd /d "%~dp0"
FixProtect.exe --protect
if errorlevel 1 pause
