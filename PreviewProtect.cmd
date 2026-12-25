@echo off
cd /d "%~dp0"
FixProtect.exe --preview-protect
if errorlevel 1 pause
