@echo off
rem ReClaw z galezi claw-experimental obok oryginalu (lustro klawiszy), build w builds\reclaw-windows-experimental (stara fizyka Box2D)
rem (pobrane skrypty Windows oznacza jako obce: odblokowane raz, bez pytania przy kazdym uruchomieniu)
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath '%~dp0skrypty' -Filter *.ps1 | Unblock-File" >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0skrypty\reclaw-windows.ps1" -Galaz claw-experimental -Nazwa experimental -Porownanie %*
if errorlevel 1 pause
