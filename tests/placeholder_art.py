#!/usr/bin/env python3
"""Stand-ins for the keyboard pictures, so the app builds and runs before the real ones are in the repository."""
import json
from pathlib import Path
from PIL import Image, ImageDraw

assets = Path(__file__).resolve().parent.parent / "assets"
FUR = {"cheese": "#ffa944", "russian": "#7e8187", "ragdoll": "#fff3e2"}
SCALE = {"cheese": 1.0, "russian": 0.871, "ragdoll": 0.917}


def picture(path, size, draw=None, base=None):
    image = base.copy() if base else Image.new("RGBA", size)
    if draw:
        draw(ImageDraw.Draw(image))
    (assets / path).parent.mkdir(parents=True, exist_ok=True)
    image.save(assets / path)


def box(size, fill):
    return lambda d: d.rounded_rectangle((4, 4, size[0] - 5, size[1] - 5), 12, fill=fill, outline="black", width=8)


cats = {}
for cat, fur in FUR.items():
    body = Image.open(assets / f"cats/{cat}/loaf.png").convert("RGBA")
    size = (body.width, body.height + 40)
    canvas = Image.new("RGBA", size)
    canvas.paste(body)
    x = size[0] // 2
    picture(f"cats/{cat}/desk/body.png", size, base=canvas)
    for eyes in ["open", "closed", "happy"]:
        picture(f"cats/{cat}/desk/eyes_{eyes}.png", size)
    for side, dx in [("l", -50), ("r", 50)]:
        paw = (x + dx - 32, size[1] - 110, x + dx + 32, size[1] - 6)
        picture(f"cats/{cat}/desk/paw_{side}.png", size,
                lambda d: d.rounded_rectangle(paw, 30, fill=fur, outline="black", width=9))
    cats[cat] = {"anchor": [x, body.height - 16], "tip_l": [x - 50, size[1] - 10], "tip_r": [x + 50, size[1] - 10],
                 "scale": SCALE[cat], "weight": {"cheese": 5, "russian": 3, "ragdoll": 2}[cat], "tempo": 1.0}
cats["ragdoll"]["poses"] = {p: {"layer": "front"} for p in ["loaf", "sleep", "stretch"]}

for name, size, fill in [("base", (1108, 146), "#b6a6e0"), ("key", (84, 50), "white"), ("key_down", (84, 50), "#d0c8e8"),
                         ("space", (348, 50), "#ffc4bd"), ("space_down", (348, 50), "#e8a49c")]:
    picture(f"keyboard/{name}.png", size, box(size, fill))
for name, side in [("app-1024", 1024), ("tray-template", 18), ("tray-template@2x", 36)]:
    picture(f"icon/{name}.png", (side, side), lambda d: d.ellipse((side * 0.1, side * 0.1, side * 0.9, side * 0.9), fill="black"))

json.dump({
    "scene": {"w": 1240, "h": 610}, "pt_per_px": 0.3175, "seat": {"x": 620, "y": 497, "gap": 352}, "nap_y": 532,
    "keyboard": {"base": [66, 440], "space": [446, 500], "key_down_px": 7,
                 "keys": [[138 + 88 * i, 449] for i in range(11)] + [[94 + 88 * i, 500] for i in [0, 1, 2, 3, 8, 9, 10, 11]]},
    "press": {"down_px": 9, "lift_px": 24, "other_lift_px": 12, "down_s": 0.045, "hold_s": 0.05, "up_s": 0.09,
              "settle_s": 0.12, "squash": 0.03, "lean_deg": 1.2},
    "cats": cats}, open(assets / "motion.json", "w"), indent=1)
