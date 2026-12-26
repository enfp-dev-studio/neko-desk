# Neko Desk

One to three cats on the desktop, at one keyboard of nine large keys, three to a cat, type along with you: sitting while it is slow, lying down when it is fast. Native macOS and Windows apps, one C++ core.

## Layout
- `core/` C++17, no platform code. Decides everything the cats do and returns a list of pictures with matrices, and of words. `keys.cpp` tells which part of the real keyboard a key code is in; the cats have one large key for each part, from left to right.
- `mac/` AppKit: window, key listening, drawing, menu, settings.
- `win/` Win32 and Direct2D: the same for Windows 10 (1809) or later, as one program file with everything inside.
- `assets/` artwork and sounds. `scene/` has the keyboard and one picture of a whole cat for every step of what it does: resting and pressing each of its keys, sitting, lying and on the way between, with a few more for a paw that sets out: the core takes the one that keeps the head from jerking. Blinking, yawning, smiling and looking at the pointer are small pictures of the face over a cat that sits. There are more than a thousand, so an app opens them a little before they are drawn (`nk_soon`) and keeps only the last few. Nothing about them is in the code: `motion.json` tells where each picture goes, which steps a press has, how far a key goes down with each, and which part of the real keyboard it stands for; the build turns it into `build/motion_data.h`. On the Mac `tools/pack_cels.swift` puts the pictures into one file inside the app, `scene.cels`, at the largest size they have on screen, that opens in a fraction of the time.
- `site/` the introduction page: `tools/make_site.py build/site` writes it in three languages. It loads nothing from other places.
- `tests/` core checks and the real-input run used by GitHub Actions.

## Commands
- `./tests/run.sh` core checks
- `./build.sh` builds `build/Neko Desk.app` for Apple silicon and Intel
- `cmake -S win -B build/win && cmake --build build/win --config Release` builds the Windows program (Visual Studio 2022)
- `"build/Neko Desk.app/Contents/MacOS/NekoDesk" --script tests/demo.txt --speed 20 --lang en -greeted YES` runs without a keyboard

## Rules
- A key code becomes one of the cats' few keys, and the letter for one floating keycap, the moment it arrives and is then forgotten. The letter goes with its keycap, after a second or so, and at once when a password field takes the keyboard. Never log, store, send or list what was typed. Only the number of presses per day is saved.
- Letters come from the keyboard layout in use. Asking for them must not disturb accents half typed in other apps.
- Where the mouse is and its clicks are used the same way: for the next frame only, never logged, stored or sent.
- Listen to keys only through the system's official way, with permission: on macOS a listen-only event tap and Input Monitoring, on Windows Raw Input. The mouse comes from AppKit event monitors, which need no permission, and Raw Input. No hooks, no workarounds.
- While a password field has the keyboard, the cats close their eyes and no key moves.
- The app makes no network connections. Menu items may open the browser.
- Behaviour goes in `core/` so every platform gets it. Words go in `core/neko_text.cpp`, in Korean, English and Japanese.
- Leave `LICENSE` untouched. New artwork or sounds need a line in `assets/LICENSE-ART.md` or `assets/sounds/SOURCES.md`.
