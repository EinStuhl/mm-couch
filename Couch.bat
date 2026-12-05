@echo off
cd /d "%~dp0"
py -3 mm-coop
if errorlevel 1 pause
