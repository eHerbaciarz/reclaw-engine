#!/bin/bash
# usage: run.sh SECONDS ARGS...   (runs CLAW.exe under Xvfb with a clean env)
secs=$1; shift
cd "${CLAW_DIR:-/tmp/orig/g}"
exec env -i HOME=/root PATH=/usr/bin:/bin WINEPREFIX=${WINEPREFIX_CLAW:-/tmp/orig/wp4} WINEARCH=win32 WINEDEBUG=-all WINEDLLOVERRIDES="ddraw=n,b" \
  xvfb-run -a -s "-screen 0 1024x768x24" bash -c "wine CLAW.exe $* & p=\$!; sleep $secs; import -window root ${SHOT:-/tmp/orig/shot.png}; sleep 1; wineserver -k; wait"
