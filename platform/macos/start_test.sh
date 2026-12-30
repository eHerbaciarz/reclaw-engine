#!/bin/bash
# Starts the packaged ReClaw.app on a Mac (GitHub Actions) and checks that it
# gets as far as it can without the game's data: the app is unpacked from the
# release zip, opened as from Finder, and must
#   - have a valid (ad-hoc) signature after unpacking,
#   - be running 10 s later, with a window ("game data needed"),
#   - have written save/reclaw.log with the "CLAW.REZ not found" message.
# Homebrew / MacPorts are hidden meanwhile: a library missing from the app is
# not found, as on a player's Mac.
# Leaves in <out dir>: screen.png, reclaw.log, windows.txt, crash reports.
# Usage: platform/macos/start_test.sh <reclaw-macos-*.zip> <out dir>
set -u
if [ "${GITHUB_ACTIONS:-}" != true ]; then
    echo "only for GitHub's machines: it moves /opt/homebrew and /opt/local away for a moment"; exit 1
fi
ZIP="$1"; OUT="$2"
[ -f "$ZIP" ] || { echo "usage: $0 <zip> <out dir>"; exit 1; }
mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
DIR="$(mktemp -d)"; DIR="$(cd "$DIR" && pwd -P)"
fail=0
ok()  { echo "ok:     $1"; }
bad() { echo "::error::macOS start test: $1"; fail=1; }

ditto -x -k "$ZIP" "$DIR" || { bad "the zip does not unpack"; exit 1; }
APP="$DIR/ReClaw.app"; LOG="$DIR/save/reclaw.log"
if codesign --verify --deep --strict "$APP"; then ok "signature"; else bad "the signature is not valid"; fi

# Before the package managers go: lists the windows of one process (its number,
# size and layer; needs no screen recording permission)
cat > "$DIR/windows.swift" <<'SWIFT'
import CoreGraphics
import Foundation
let pid = Int(CommandLine.arguments[1])!
let all = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] ?? []
for w in all where (w[kCGWindowOwnerPID as String] as? Int) == pid {
    let b = w[kCGWindowBounds as String] as? [String: Any] ?? [:]
    print("window \(w[kCGWindowNumber as String] ?? "?") \(b["Width"] ?? "?")x\(b["Height"] ?? "?") layer \(w[kCGWindowLayer as String] ?? "?")")
}
SWIFT
swiftc -o "$DIR/windows" "$DIR/windows.swift" || bad "the window lister does not compile"

restore() {
    pkill -x reclaw 2>/dev/null
    pkill -x openclaw 2>/dev/null
    for d in /opt/homebrew /opt/local; do [ -d "$d.hidden" ] && sudo mv "$d.hidden" "$d"; done
}
trap restore EXIT
for d in /opt/homebrew /opt/local; do [ -d "$d" ] && sudo mv "$d" "$d.hidden"; done

touch "$DIR/started"
open "$APP" || bad "macOS refused to open the app"
ENGINE=reclaw
[ ! -x "$APP/Contents/MacOS/openclaw" ] || ENGINE=openclaw
PID=""
for i in $(seq 1 30); do PID="$(pgrep -x "$ENGINE" | head -1)"; [ -n "$PID" ] && break; sleep 1; done
sleep 10
if [ -n "$PID" ] && kill -0 "$PID" 2>/dev/null; then
    ok "running (pid $PID)"
    "$DIR/windows" "$PID" > "$OUT/windows.txt" 2>&1
    cat "$OUT/windows.txt"
    if grep -q '^window' "$OUT/windows.txt"; then ok "has a window"; else bad "no window"; fi
else
    bad "the game is not running 10 s after the start"
fi
# (a picture for people; whether macOS allows it does not decide the test)
screencapture -x "$OUT/screen.png" || echo "::warning::no screenshot (screencapture not allowed here)"

if [ -f "$LOG" ]; then
    cp "$LOG" "$OUT/"
    echo "---- reclaw.log"; cat "$LOG"; echo "----"
    if grep -q "log started" "$LOG" && grep -q "CLAW.REZ not found" "$LOG"; then ok "log, stopped at the missing CLAW.REZ"; else bad "reclaw.log without the expected messages"; fi
else
    bad "no save/reclaw.log"; find "$DIR" -maxdepth 2 | head -40
fi
find "$HOME/Library/Logs/DiagnosticReports" -name 'reclaw*' -newer "$DIR/started" -exec cp {} "$OUT/" \; 2>/dev/null
ls "$OUT"
exit $fail
