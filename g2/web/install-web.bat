@echo off
rem NACO G2 web installer for Windows: double-click. Serves this folder on http://localhost:8724 and opens the page in your browser.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-web.ps1"
if errorlevel 1 pause
