#!/usr/bin/env python3
"""Stand-ins for the keyboard pictures, so the app builds and runs before the real ones are in the repository."""
import json, runpy
from pathlib import Path
from PIL import Image, ImageDraw

assets = Path(__file__).resolve().parent.parent / "assets"
SCALE = {"cheese": 1.0, "russian": 0.871, "ragdoll": 0.917}


def picture(path, size, draw=None, base=None):
    image = base.copy() if base else Image.new("RGBA", size)
    if draw:
        draw(ImageDraw.Draw(image))
    (assets / path).parent.mkdir(parents=True, exist_ok=True)
    image.save(assets / path)


def box(size, fill):
    return lambda d: d.rounded_rectangle((4, 4, size[0] - 5, size[1] - 5), 12, fill=fill, outline="black", width=8)


PRESS = {"cheese": ([0.06, 0.042], [0.03, 0], [23, 35], 0.36, 56, 0.085, 2.5),
         "russian": ([0.045, 0.04], [0.065, 0.025], [28, 34], 0.68, 50, 0.045, 2),
         "ragdoll": ([0.085, 0.065], [0.07, 0.03], [17, 22], 0.52, 62, 0.11, 5)}
cats = {}
for cat, colour in {"cheese": "#ffd966", "russian": "#ffbec9", "ragdoll": "#a0d9fa"}.items():
    body = Image.open(assets / f"cats/{cat}/loaf.png").convert("RGBA")
    picture(f"cats/{cat}/desk/body.png", body.size, base=body)
    for eyes in ["open", "closed", "happy"]:
        picture(f"cats/{cat}/desk/eyes_{eyes}.png", body.size)
    picture(f"cats/{cat}/desk/shadow.png", (200, 40))
    picture(f"keyboard/cap_{cat}.png", (388, 280), box((388, 280), colour))
    cats[cat] = {"anchor": [body.width / 2, body.height - 16], "scale": SCALE[cat], "rest": 0.975, "breath": [3.5, 0], "shadow": [0, 0],
                 "press": dict(zip(["down_s", "hold_s", "spring", "damping", "depth", "squash", "dip"], PRESS[cat]))}
trays = []
for n in [1, 2, 3]:
    size = (1302 - 404 * (3 - n), 234)
    picture(f"keyboard/tray_back_{n}.png", size, box(size, "#b5aae2"))
    picture(f"keyboard/tray_front_{n}.png", size,
            lambda d: d.rounded_rectangle((4, 148, size[0] - 5, size[1] - 5), 30, fill="#9286ce", outline="black", width=8))
    trays.append([680 - size[0] / 2, 530])

for name, side in [("app-1024", 1024), ("app-16", 16), ("app-32", 32), ("tray-template", 18), ("tray-template@2x", 36),
                   *((f"tray-{n}", n) for n in (16, 20, 24, 32, 48))]:
    picture(f"icon/{name}.png", (side, side), lambda d: d.ellipse((side * 0.1, side * 0.1, side * 0.9, side * 0.9), fill="black"))

runpy.run_path(str(assets.parent / "tools/make_ico.py"))

json.dump({"scene": {"w": 1360, "h": 770}, "pt_per_px": 0.317, "seat": {"x": 680, "y": 568, "gap": 404},
           "rapid": {"within_s": 0.12, "rise": 0.16, "wait_s": 0.13}, "eyes": {"max_shut_s": 0.25, "min_gap_s": 0.45},
           "keyboard": {"trays": trays, "cap_y": 488, "cap_clip_y": 690}, "cats": cats},
          open(assets / "motion.json", "w"), indent=1)
