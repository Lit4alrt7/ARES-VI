@echo off
rem Double-click: turn on A.R.I.A.'s optional online conversation mode (stores your API key in your user environment).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Enable-AriaUplink.ps1" %*
pause
