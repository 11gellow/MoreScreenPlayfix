@echo off
cd /d "%~dp0"
Fix.exe --stop
if "%errorlevel%"=="8" powershell.exe -NoProfile -Command "Start-Process -FilePath (Resolve-Path -LiteralPath '.\Fix.exe').Path -WorkingDirectory (Get-Location).Path -ArgumentList '--stop' -Verb RunAs -Wait -WindowStyle Hidden"
