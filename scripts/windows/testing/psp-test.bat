@echo off
rem ReClaw PSP (galaz claw-experimental): pobierz najnowszy build, uruchom w PPSSPP, logi do logs\claw-psp
rem (pobrane skrypty Windows oznacza jako obce: odblokowane raz, bez pytania przy kazdym uruchomieniu)
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath '%~dp0skrypty' -Filter *.ps1 | Unblock-File" >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0skrypty\test_psp.ps1" %*
if errorlevel 1 pause
