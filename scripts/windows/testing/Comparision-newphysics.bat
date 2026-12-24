@echo off
rem ReClaw z galezi claw-experimental BEZ Box2D (build Windows z RECLAW_NO_BOX2D, nowa fizyka
rem na kafelkach tiles5 - to samo co PS2) obok oryginalu (lustro klawiszy).
rem Build w builds\reclaw-windows-nobox-newphysics (stara fizyka Box2D: Comparision-main-experimental.bat).
rem Nagrania przyciskow: builds\reclaw-windows-nobox-newphysics\save\rec_*.txt
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath '%~dp0skrypty' -Filter *.ps1 | Unblock-File" >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0skrypty\reclaw-windows.ps1" -Galaz claw-experimental -Nazwa nobox-newphysics -Paczka reclaw-windows-nobox-x86_64 -Porownanie -Fizyka tiles5 %*
if errorlevel 1 pause
