@echo off
cd /d "%~dp0"
powershell.exe -NoProfile -Command "Start-Process -FilePath (Resolve-Path -LiteralPath '.\FixProtect.exe').Path -WorkingDirectory (Get-Location).Path -ArgumentList '--protect' -Verb RunAs"
if errorlevel 1 pause
