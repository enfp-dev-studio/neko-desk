#!/usr/bin/env python3
"""Stand-ins for the pictures of the scene, so the app builds and runs before the real ones are in the repository."""
import json, runpy
from pathlib import Path
from PIL import Image, ImageDraw

assets = Path(__file__).resolve().parent.parent / "assets"
SIDE, EDGE = 627, 330  # of the square every piece is cut from; where the keyboard begins
FUR = {"cheese": "#ffb154", "russian": "#8c8c91", "ragdoll": "#fff6e6"}
KEYS = [("#f7d070", 142), ("#f4a7b5", 258), ("#94cdf7", 375)]  # colour, middle
places = {}


def picture(name, draw, place=True):
    """Drawn on a cat's whole square, saved without the empty room around it."""
    image = Image.new("RGBA", (SIDE, SIDE))
    draw(ImageDraw.Draw(image))
    box = image.getbbox()
    if place:
        places[name] = box[:2]
    path = assets / f"{name}.png"
    path.parent.mkdir(parents=True, exist_ok=True)
    image.crop(box).save(path)


def slab(d, left, right, top, bottom, fill, width=8):
    d.rounded_rectangle((left, EDGE + top, right, EDGE + bottom), 20, fill=fill, outline="black", width=width)


def blob(d, x, y, w, h, fill, width=8):
    d.ellipse((x - w / 2, y - h / 2, x + w / 2, y + h / 2), fill=fill, outline="black", width=width)


for cat, fur in FUR.items():
    face = lambda d, eye: [eye(d, x, 214) for x in (242, 348)]
    picture(f"scene/{cat}/body", lambda d: (blob(d, 480, 270, 180, 260, fur), blob(d, 295, 245, 370, 270, fur)))
    picture(f"scene/{cat}/eyes_open", lambda d: face(d, lambda d, x, y: blob(d, x, y, 26, 28, "black")))
    picture(f"scene/{cat}/eyes_blink", lambda d: face(d, lambda d, x, y: d.line((x - 16, y, x + 16, y), fill="black", width=8)))
    picture(f"scene/{cat}/eyes_sleep", lambda d: face(d, lambda d, x, y: d.line((x - 16, y + 4, x + 16, y + 4), fill="black", width=8)))
    picture(f"scene/{cat}/eyes_joy", lambda d: face(d, lambda d, x, y: d.arc((x - 16, y - 12, x + 16, y + 16), 180, 360, fill="black", width=8)))
    picture(f"scene/{cat}/mouth", lambda d: d.arc((275, 225, 311, 251), 0, 180, fill="black", width=8))
    picture(f"scene/{cat}/mouth_joy", lambda d: blob(d, 293, 245, 36, 36, "#ff8c9b"))
    picture(f"scene/{cat}/asleep", lambda d: (blob(d, 480, 280, 180, 240, fur), blob(d, 295, 290, 380, 210, fur)))
    for paw, home, reach in (("left", 142, (0, 1)), ("right", 375, (1, 2))):
        picture(f"scene/{cat}/{paw}_up", lambda d: blob(d, home, EDGE + 4, 84, 60, "white"))
        for k in reach:
            for name, y in (("mid", 30), ("down", 60)):
                picture(f"scene/{cat}/{paw}_{name}{k + 1}", lambda d: blob(d, KEYS[k][1], EDGE + y, 84, 70, "white"))
picture("scene/keyboard/base", lambda d: slab(d, 60, 460, 0, 150, "#ffffff"))
for k, (colour, x) in enumerate(KEYS):
    picture(f"scene/keyboard/key{k + 1}_up", lambda d: slab(d, x - 55, x + 55, 20, 120, colour))
    picture(f"scene/keyboard/key{k + 1}_down", lambda d: slab(d, x - 55, x + 55, 40, 124, colour))
picture("scene/keyboard/letter", lambda d: (d.rounded_rectangle((9, 9, 91, 96), 21, fill="#080808"), d.rounded_rectangle((16, 16, 84, 89), 14, fill="#d6cbe2"),
                                  d.rounded_rectangle((16, 16, 84, 80), 14, fill="#fffcf6")), place=False)

for name, side in [("app-1024", 1024), ("app-16", 16), ("app-32", 32), ("tray-template", 18), ("tray-template@2x", 36),
                   *((f"tray-{n}", n) for n in (16, 20, 24, 32, 48))]:
    icon = Image.new("RGBA", (side, side))
    ImageDraw.Draw(icon).ellipse((side * 0.1, side * 0.1, side * 0.9, side * 0.9), fill="black")
    (assets / "icon").mkdir(exist_ok=True)
    icon.save(assets / f"icon/{name}.png")
runpy.run_path(str(assets.parent / "tools/make_ico.py"))

json.dump({"scene": {"w": 1800, "h": 640}, "pt_per_px": 0.34, "square": {"side": SIDE, "gap": 580, "y": 20},
           "keys": [{"up_to": 4.0, "paws": "L", "letter": [142, 530]}, {"up_to": 6.6, "paws": "LR", "letter": [258, 530]},
                    {"up_to": 99, "paws": "R", "letter": [375, 530]}],
           "letter": {"fan": 34, "rise": 13}, "edge": {"x": 0, "y": EDGE, "slope": 0},
           "body": {"reach": 150, "down": [26, 9, 8.5], "aside": [15, 6, 6.5], "breath": 1.3, "stretch": 14, "sink": 9},
           "face": {"at": [292, 227], "gaze": [5, 3.5], "near": 250}, "head": [270, 80], "places": places},
          open(assets / "motion.json", "w"), indent=1)
