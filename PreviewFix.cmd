@echo off
cd /d "%~dp0"
Fix.exe --preview
if errorlevel 1 pause
