@echo off
rem ReClaw z galezi claw-experimental z NOWA FIZYKA (kafelki) obok oryginalu (lustro klawiszy).
rem Build ten sam co experimental (builds\reclaw-windows\experimental), fizyka wlaczona tylko w tym uruchomieniu.
rem Nagrania przyciskow: builds\reclaw-windows\experimental\save\rec_*.txt
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath '%~dp0' -Filter *.ps1 | Unblock-File" >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0reclaw-windows.ps1" -Galaz claw-experimental -Nazwa experimental -Porownanie -Fizyka tiles %*
if errorlevel 1 pause
