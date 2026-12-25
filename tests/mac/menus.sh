#!/usr/bin/env bash
# Opens every menu and window in three languages and takes pictures. Also starts from a saved place that is off screen.
# Usage: menus.sh <output folder>
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$1
mkdir -p "$out"
trap 'pkill -x NekoDesk' EXIT # never leave one running for the next step

menu() { osascript -e "tell application \"System Events\" to tell (first process whose bundle identifier is \"com.enfpdev.nekodesk\") to $1"; }
open_menu() { # with the mouse, as a person would
    local at
    at=$(menu "get position of menu bar item 1 of last menu bar") # "1474, 0"
    build/drive --mouse $((${at%%,*} + 10)) 12
}

for lang in ko en ja; do
    open "build/Neko Desk.app" --args --lang $lang
    sleep 3
    screencapture -x "$out/$lang-hello.png"
    open_menu
    sleep 1.5
    screencapture -x "$out/$lang-menu.png"
    osascript -e 'tell application "System Events" to key code 53'
    sleep 1
    for item in 10:today 11:phone 14:about; do # places in the menu, separators included
        menu "click menu item ${item%%:*} of menu 1 of menu bar item 1 of last menu bar"
        sleep 1.5
        screencapture -x "$out/$lang-${item##*:}.png"
    done
    pkill -x NekoDesk
    sleep 1
done

defaults write com.enfpdev.nekodesk placeX -float -5000
defaults write com.enfpdev.nekodesk placeY -float 9000
open "build/Neko Desk.app" --args -greeted YES
sleep 3
screencapture -x "$out/off-screen-place.png"
build/drive --on-screen

# Two of the switches. A tick in the menu is what the app itself knows about them.
entry() { echo "menu item $1 of menu 1 of menu bar item 1 of last menu bar"; }
flip() { menu "click $(entry $1)" > /dev/null; sleep 1; menu "get value of attribute \"AXMenuItemMarkChar\" of $(entry $1)"; }
failed=0
check() { if [ "$2" = "$3" ]; then echo "ok   $1 : $2"; else echo "FAIL $1 : $2 instead of $3"; failed=1; fi; }
check "letters off" "$(flip 4)" "missing value"
check "letters on" "$(flip 4)" "✓"
check "opens at login" "$(flip 8)" "✓"
check "no longer" "$(flip 8)" "missing value"
screencapture -x "$out/switches.png"
echo "network connections: $(lsof -nP -i -a -p $(pgrep -x NekoDesk) | wc -l)"
exit $failed
