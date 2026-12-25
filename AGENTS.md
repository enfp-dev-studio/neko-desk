# Neko Desk

Three cats sit behind a keyboard on the desktop and knead along with your typing. Native macOS app, C++ core.

## Layout
- `core/` C++17, no platform code. Decides everything the cats do and returns a list of pictures with matrices.
- `mac/` AppKit: window, key counter, drawing, menu, settings.
- `assets/` artwork and sounds. `motion.json` holds every position and timing; the build turns it into `build/motion_data.h`.
- `tests/` core checks and the real-input run used by GitHub Actions.

## Commands
- `./tests/run.sh` core checks
- `./build.sh` builds `build/Neko Desk.app` for Apple silicon and Intel
- `"build/Neko Desk.app/Contents/MacOS/NekoDesk" --script tests/demo.txt --speed 20 --lang en -greeted YES` runs without a keyboard

## Rules
- Only count key presses. Never read, log or store which key it was, and never ask for input permission.
- The app makes no network connections. Menu items may open the browser.
- Behaviour goes in `core/` so every platform gets it. Words go in `core/neko_text.cpp`, in Korean, English and Japanese.
- Leave `LICENSE` untouched. New artwork or sounds need a line in `assets/LICENSE-ART.md` or `assets/sounds/SOURCES.md`.
