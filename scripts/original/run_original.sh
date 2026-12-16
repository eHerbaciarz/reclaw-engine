#!/bin/bash
# usage: run.sh SECONDS ARGS...   (CLAW.exe under Xvfb + PulseAudio null sink, clean env)
secs=$1; shift
cd "${CLAW_DIR:-/tmp/orig/g}"
export XDG_RUNTIME_DIR=/tmp/orig/xdg; mkdir -p $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
exec env -i HOME=/root PATH=/usr/bin:/bin XDG_RUNTIME_DIR=$XDG_RUNTIME_DIR WINEPREFIX=${WINEPREFIX_CLAW:-/tmp/orig/wp4} WINEARCH=win32 WINEDEBUG=-all WINEDLLOVERRIDES="ddraw=n,b" \
  xvfb-run -a -s "-screen 0 1024x768x24" bash -c "pulseaudio -n --daemonize=yes --exit-idle-time=-1 --system=false -L 'module-null-sink sink_name=null' -L 'module-native-protocol-unix' >/dev/null 2>&1; sleep 1; pactl set-default-sink null; wine CLAW.exe $* & p=\$!; sleep $secs; import -window root ${SHOT:-/tmp/orig/shot.png}; sleep 1; wineserver -k; pulseaudio -k; wait"
