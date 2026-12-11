@echo off
rem ReClaw BEZ Box2D (build Windows z RECLAW_NO_BOX2D, fizyka jak na PS2) obok oryginalu (lustro klawiszy).
rem Build nie jest pobierany: rozpakuj reclaw-windows-nobox.zip do builds\reclaw-windows\nobox
rem (tak, zeby byl builds\reclaw-windows\nobox\ReClaw.exe); CLAW.REZ kopiuje skrypt jak zwykle.
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath '%~dp0' -Filter *.ps1 | Unblock-File" >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0reclaw-windows.ps1" -Galaz claw-experimental -Nazwa nobox -Porownanie -BezPobierania %*
if errorlevel 1 pause
