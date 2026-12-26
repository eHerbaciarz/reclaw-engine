@echo off
rem Test wszystkich wlasnych poziomow (CUSTOM) w ReClaw z claw-experimental: czy sie wczytuja,
rem dzialaja i czy da sie wejsc na mete. Wyniki: logs\custom-levels\wyniki.csv
rem Najpierw raz main-experimental.bat (pobiera build). Potrzebny Python 3.
where py >nul 2>&1 && (py -3 "%~dp0skrypty\custom_levels_test.py" %*) || (python "%~dp0skrypty\custom_levels_test.py" %*)
pause
