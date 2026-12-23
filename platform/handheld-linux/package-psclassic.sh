#!/bin/bash
# PlayStation Classic package: reclaw-psclassic.zip, for a console with
# Project Eris on a USB stick: the zip's project_eris/ folder goes over the
# one on the stick, ReClaw shows up among the launchers.
# The player copies CLAW.REZ (from his own copy of the game) to
# .../SUP/launchers/reclaw/data/pl or data/en.
# Usage: platform/handheld-linux/package-psclassic.sh <build dir> <out dir>
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
BUILD="$1"; OUT="$2"
[ -x "$BUILD/reclaw" ] || { echo "usage: $0 <build dir> <out dir>"; exit 1; }

# The console's SDL2 is 2.0.5: a function it does not have (and
# psc_sdl_compat.c does not add) would stop the game at the start.
missing="$(readelf -W --dyn-syms "$BUILD/reclaw" | awk '$7=="UND"{print $8}' | grep '^SDL_' | LC_ALL=C sort -u |
    LC_ALL=C comm -23 - <(LC_ALL=C sort -u "$HERE/psc_sdl_symbols.txt"))"
[ -z "$missing" ] || { echo "not in the console's SDL 2.0.5, add to psc_sdl_compat.c:"; echo "$missing"; exit 1; }

mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
STAGE="$OUT/psclassic-stage"; PKG="$STAGE/project_eris/etc/project_eris/SUP/launchers/reclaw"
rm -rf "$STAGE"; mkdir -p "$PKG"
"$REPO/scripts/stage_bundle.sh" "$PKG" "$HERE/config-portmaster.xml"
"$REPO/scripts/make_reclaw_tree.sh" "$PKG"
cp "$BUILD/reclaw" "$PKG/reclaw"
python3 -m ziglang objcopy --strip-all "$PKG/reclaw" "$PKG/reclaw.s" 2>/dev/null && mv "$PKG/reclaw.s" "$PKG/reclaw" ||
    { rm -f "$PKG/reclaw.s"; llvm-strip-18 "$PKG/reclaw" 2>/dev/null || llvm-strip "$PKG/reclaw" 2>/dev/null || true; }
chmod +x "$PKG/reclaw"

cat > "$PKG/launcher.cfg" <<'CFG'
launcher_filename="reclaw"
launcher_title="ReClaw"
launcher_publisher="Herbaciarz"
launcher_year="2026"
launcher_sort="no"
CFG

cat > "$PKG/launch.sh" <<'RUN'
#!/bin/bash
# ReClaw on the PlayStation Classic (Project Eris)
source "/var/volatile/project_eris.cfg"
cd "/var/volatile/launchtmp"
chmod +x ./reclaw
echo -n 2 > "/data/power/disable"
# The console's own pad last, so it wins: SDL 2.0.5 knows its D-pad only as a stick
export SDL_GAMECONTROLLERCONFIG="$(cat ${PROJECT_ERIS_PATH}/etc/boot_menu/gamecontrollerdb.txt 2>/dev/null)
030000004c050000da0c000011010000,PlayStation Classic Controller,platform:Linux,a:b2,b:b1,back:b8,leftshoulder:b6,lefttrigger:b4,leftx:a0,lefty:a1,rightshoulder:b7,righttrigger:b5,start:b9,x:b3,y:b0,"
./reclaw &> "${RUNTIME_LOG_PATH}/reclaw.log"
echo -n 1 > "/data/power/disable"
echo "launch_StockUI" > "/tmp/launchfilecommand"
RUN
chmod +x "$PKG/launch.sh"
# AutoBleem: the same folder also works as USB:/Apps/reclaw
cat > "$PKG/app.ini" <<'INI'
Title=ReClaw
Author=Herbaciarz
Startup=run.sh
Kernel=false
Readme=README.txt
Image=reclaw.png
INI
cat > "$PKG/run.sh" <<'RUN'
#!/bin/sh
# ReClaw on the PlayStation Classic (AutoBleem)
cd /media/Apps/reclaw
export HOME=/media/Apps/reclaw
export SDL_GAMECONTROLLERCONFIG="030000004c050000da0c000011010000,PlayStation Classic Controller,platform:Linux,a:b2,b:b1,back:b8,leftshoulder:b6,lefttrigger:b4,leftx:a0,lefty:a1,rightshoulder:b7,righttrigger:b5,start:b9,x:b3,y:b0,"
./reclaw > save/console.log 2>&1
RUN
chmod +x "$PKG/run.sh"
cp "$REPO/platform/vita/sce_sys/icon0.png" "$PKG/reclaw.png"
cp "$HERE/README-psclassic.txt" "$PKG/README.txt"
rm -f "$OUT/reclaw-psclassic.zip"
(cd "$STAGE" && zip -qr "$OUT/reclaw-psclassic.zip" project_eris)
rm -rf "$STAGE"
echo "$OUT/reclaw-psclassic.zip"
