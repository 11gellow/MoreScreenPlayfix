@echo off
cd /d "%~dp0"
powershell.exe -NoProfile -Command "Start-Process -FilePath (Resolve-Path -LiteralPath '.\Fix.exe').Path -WorkingDirectory (Get-Location).Path -ArgumentList '--apply' -Verb RunAs"
if errorlevel 1 pause
