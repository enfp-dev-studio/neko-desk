#!/usr/bin/env bash
# Opens every menu and window in three languages and takes pictures. Also starts from a saved place that is off screen.
# Usage: menus.sh <output folder>
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$1
mkdir -p "$out"
trap 'pkill -x NekoDesk' EXIT # never leave one running for the next step

menu() { osascript -e "tell application \"System Events\" to tell (first process whose bundle identifier is \"com.enfpdev.nekodesk\") to $1"; }
open_menu() { # clicking a menu waits for it to close, so let it go on its own
    osascript -e "ignoring application responses
tell application \"System Events\" to tell (first process whose bundle identifier is \"com.enfpdev.nekodesk\") to click menu bar item 1 of last menu bar
end ignoring"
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
    for item in 9:today 10:phone 13:about; do # places in the menu, separators included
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
echo "network connections: $(lsof -nP -i -a -p $(pgrep -x NekoDesk) | wc -l)"
