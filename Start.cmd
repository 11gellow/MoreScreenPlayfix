@echo off
cd /d "%~dp0"
Observer.exe --seconds 900
if errorlevel 1 (
  echo Observer unavailable or already running.
  pause
  exit /b 1
)
where python >nul 2>nul && python analyze.py
pause
