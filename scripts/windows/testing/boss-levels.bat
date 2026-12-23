@echo off
rem Plansze-skroty do bossow: z CLAW.REZ (albo Assets) w builds\crazyhook-windows robi
rem wlasne poziomy CUSTOM\BOSS_xx_*.WWD ze startem tuz przed walka - dla oryginalu
rem (Load Custom Level) i dla ReClaw (Wlasne poziomy; folder podpina reclaw-windows.ps1).
rem Potrzebny Python 3 (python.org albo: winget install Python.Python.3.12).
where py >nul 2>&1 && (py -3 "%~dp0skrypty\boss_levels.py" %*) || (python "%~dp0skrypty\boss_levels.py" %*)
pause
