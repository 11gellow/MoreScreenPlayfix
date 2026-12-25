@echo off
cd /d "%~dp0"
Fix.exe --apply
if errorlevel 1 pause
