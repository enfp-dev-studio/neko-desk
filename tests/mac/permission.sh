#!/usr/bin/env bash
# The whole story of the Input Monitoring permission: asked on the first launch, put off, asked for again from the menu,
# switched on, switched off, switched on again. Nothing may be counted while it is off.
# Usage: permission.sh <output folder>
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$1
mkdir -p "$out"
start() { open "build/Neko Desk.app" --args --lang en; sleep 4; }
shot() { screencapture -x "$out/permission-$1.png"; }
counted() { build/drive --quit; defaults read com.enfpdev.nekodesk dayCount 2>/dev/null || echo 0; }
expect() { [ "$2" = "$3" ] && echo "ok   $1: $2" || { echo "FAIL $1: $2, not $3"; failed=1; }; }
failed=0
trap 'build/drive --quit' EXIT

# The mouse needs no permission: an app that was allowed nothing hears it.
probe=build/HearsMouse.app/Contents
mkdir -p $probe/MacOS
clang -c tests/mac/hears-mouse/heard.c -o build/heard.o
swiftc -O -import-objc-header tests/mac/hears-mouse/heard.h tests/mac/hears-mouse/main.swift mac/Mouse.swift build/heard.o -o $probe/MacOS/HearsMouse
plutil -create xml1 $probe/Info.plist
plutil -insert CFBundleIdentifier -string com.enfpdev.nekodesk.hearsmouse $probe/Info.plist
plutil -insert CFBundleExecutable -string HearsMouse $probe/Info.plist
codesign --force --sign - build/HearsMouse.app
rm -f "$out/mouse.txt"
open build/HearsMouse.app --args "$PWD/$out/mouse.txt"
sleep 2
build/drive --use-mouse
for _ in $(seq 30); do [ -e "$out/mouse.txt" ] && break; sleep 0.5; done
expect "mouse without permission" "$(cat "$out/mouse.txt")" \
    "may listen to keys false, trusted false: left 4 down 4 up, right 1 down 1 up, wheel turned, moved yes, ended at 0.75 0.75"

start
shot 1-first-launch
build/drive --type 12
expect "counted before being allowed" "$(counted)" 0

start
build/drive --click "Allow…"
sleep 2
shot 2-system-asks
pkill -x universalAccessAuthWarn || true # the system's own question, left unanswered
sleep 1
shot 3-where-to-switch-it-on
build/drive --click "Not Now"
sleep 1
at=$(osascript -e 'tell application "System Events" to tell (first process whose bundle identifier is "com.enfpdev.nekodesk") to get position of menu bar item 1 of last menu bar')
build/drive --mouse $((${at%%,*} + 10)) 12
sleep 1.5
shot 4-menu-while-off
osascript -e 'tell application "System Events" to key code 53'
sleep 1
osascript -e 'tell application "System Events" to tell (first process whose bundle identifier is "com.enfpdev.nekodesk") to click menu item 1 of menu 1 of menu bar item 1 of last menu bar'
sleep 1
build/drive --click "Allow…"
sleep 1

tests/mac/input-monitoring.sh on
sleep 3
shot 5-just-switched-on
if build/drive --click "Got It"; then
    echo "ok   noticed without reopening"
else
    echo "     noticed only after reopening"
    build/drive --click "Reopen"
    sleep 5
    shot 6-reopened
fi
build/drive --type 12
expect "counted once allowed" "$(counted)" 12

start
tests/mac/input-monitoring.sh off
sleep 3
build/drive --type 6
shot 7-switched-off-while-running
build/drive --quit
start
build/drive --type 6
before=$(counted)
start
tests/mac/input-monitoring.sh on
sleep 1
build/drive --quit
start
build/drive --type 12
expect "counted after being allowed again" "$(($(counted) - before))" 12
exit $failed
