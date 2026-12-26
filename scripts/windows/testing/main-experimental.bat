@echo off
rem Najnowszy ReClaw z galezi claw-experimental (samo okno ReClaw), build w builds\reclaw-windows-experimental
rem (pobrane skrypty Windows oznacza jako obce: odblokowane raz, bez pytania przy kazdym uruchomieniu)
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath '%~dp0skrypty' -Filter *.ps1 | Unblock-File" >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0skrypty\reclaw-windows.ps1" -Galaz claw-experimental -Nazwa experimental %*
if errorlevel 1 pause
