#!/usr/bin/env python3
"""assets/icon/*.png -> the two .ico files inside the Windows program. Needs Pillow. Run again when the icons change."""
from pathlib import Path
from PIL import Image

icons = Path(__file__).resolve().parent.parent / "assets/icon"
big = Image.open(icons / "app-1024.png").convert("RGBA")
drawn = {n: Image.open(icons / f"app-{n}.png").convert("RGBA") for n in (16, 32)}  # drawn for these sizes: just the face
app = [drawn.get(n) or big.resize((n, n), Image.LANCZOS) for n in (256, 128, 64, 48, 32, 24, 16)]
app[0].save(icons / "app.ico", sizes=[i.size for i in app], append_images=app[1:])
tray = [Image.open(icons / f"tray-{n}.png").convert("RGBA") for n in (48, 32, 24, 20, 16)]
tray[0].save(icons / "tray.ico", sizes=[i.size for i in tray], append_images=tray[1:])
