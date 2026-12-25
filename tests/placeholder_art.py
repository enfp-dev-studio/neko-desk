#!/usr/bin/env python3
"""Stand-ins for the pictures of the scene, so the app builds and runs before the real ones are in the repository."""
import json, runpy
from pathlib import Path
from PIL import Image, ImageDraw

assets = Path(__file__).resolve().parent.parent / "assets"
SIDE = 627                                             # of the square every piece is cut from
FUR = {"cheese": "#ffb154", "russian": "#8c8c91", "ragdoll": "#fff6e6"}
KEYS = [("#f7d070", 146), ("#f4a7b5", 270), ("#94cdf7", 394)]  # colour, middle
EYES = {"sit": (290, 136, 100), "down1": (270, 191, 105), "down2": (268, 197, 102), "lie": (270, 232, 107), "asleep": (270, 309, 107)}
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
    d.rounded_rectangle((left, top, right, bottom), 20, fill=fill, outline="black", width=width)


def blob(d, x, y, w, h, fill, width=8):
    d.ellipse((x - w / 2, y - h / 2, x + w / 2, y + h / 2), fill=fill, outline="black", width=width)


def eyes(d, look, kind):
    x, y, apart = EYES[look]
    for x in (x - apart / 2, x + apart / 2):
        if kind == "open":
            blob(d, x, y, 26, 28, "black")
        elif kind == "joy":
            d.arc((x - 16, y - 12, x + 16, y + 16), 180, 360, fill="black", width=8)
        else:
            d.line((x - 16, y, x + 16, y), fill="black", width=8)


def mouth(d, look, joy=False):
    x, y, _ = EYES[look]
    blob(d, x, y + 34, 36, 36, "#ff8c9b") if joy else d.arc((x - 18, y + 10, x + 18, y + 36), 0, 180, fill="black", width=8)


def cat(d, look, fur):
    """A tail, a trunk and a head around the eyes; the trunk ends where the keyboard begins."""
    x, y, _ = EYES[look]
    blob(d, 440, y + 90, 90, 150, fur)
    slab(d, x - 100, x + 140, y + 20, 335, fur)
    blob(d, x, y + 5, 300, 220, fur)


def leg(d, x, foot, top, fur):
    slab(d, x - 26, x + 26, top, foot, fur)
    blob(d, x, foot, 72, 46, "white")


for name, fur in FUR.items():
    for pose, top in ("sit", 235), ("lie", 300):
        at = f"scene/{name}/{pose}"
        picture(f"{at}/body", lambda d: cat(d, pose, fur))
        for kind in ("open", "blink", "joy"):
            picture(f"{at}/eyes_{kind}", lambda d: eyes(d, pose, kind))
        picture(f"{at}/mouth", lambda d: mouth(d, pose))
        picture(f"{at}/mouth_joy", lambda d: mouth(d, pose, True))
        for paw, home, keys in ("left", KEYS[0][1], (0,)), ("right", KEYS[1][1] - 20, (1, 2)):
            picture(f"{at}/{paw}_rest", lambda d: leg(d, home, 345, top, fur))
            for k in keys:
                picture(f"{at}/{paw}_up{k + 1}", lambda d: leg(d, KEYS[k][1], 325, top, fur))
                picture(f"{at}/{paw}_down{k + 1}", lambda d: leg(d, KEYS[k][1], 385, top, fur))
    for look in "down1", "down2", "asleep":
        picture(f"scene/{name}/{look}", lambda d: (cat(d, look, fur), eyes(d, look, "sleep" if look == "asleep" else "open"), mouth(d, look),
                                                   leg(d, KEYS[0][1], 345, 300, fur), leg(d, KEYS[1][1] - 20, 345, 300, fur)))
picture("scene/keyboard/shadow", lambda d: d.ellipse((60, 480, 560, 540), fill=(0, 0, 0, 34)))
picture("scene/keyboard/base", lambda d: slab(d, 76, 532, 318, 500, "#f2e2d6"))
for k, (colour, x) in enumerate(KEYS):
    picture(f"scene/keyboard/key{k + 1}_up", lambda d: slab(d, x - 58, x + 58, 336, 440, colour))
    picture(f"scene/keyboard/key{k + 1}_down", lambda d: slab(d, x - 58, x + 58, 372, 442, colour))
picture("scene/keyboard/letter", lambda d: (d.rounded_rectangle((7, 7, 68, 72), 17, fill="#080808"), d.rounded_rectangle((12, 12, 63, 67), 11, fill="#d6cbe2"),
                                  d.rounded_rectangle((12, 12, 63, 60), 11, fill="#fffcf6")), place=False)

for name, side in [("app-1024", 1024), ("app-16", 16), ("app-32", 32), ("tray-template", 18), ("tray-template@2x", 36),
                   *((f"tray-{n}", n) for n in (16, 20, 24, 32, 48))]:
    icon = Image.new("RGBA", (side, side))
    ImageDraw.Draw(icon).ellipse((side * 0.1, side * 0.1, side * 0.9, side * 0.9), fill="black")
    (assets / "icon").mkdir(exist_ok=True)
    icon.save(assets / f"icon/{name}.png")
runpy.run_path(str(assets.parent / "tools/make_ico.py"))

json.dump({"scene": {"w": 1650, "h": 720}, "pt_per_px": 0.34, "square": {"side": SIDE, "gap": 500, "y": 140},
           "keys": [{"up_to": up_to, "letter": [x, 512]} for up_to, (_, x) in zip((4.0, 6.6, 99), KEYS)],
           "paws": "LRR", "letter": {"rise": 11.5, "tilt": 0},
           "body": {"whole": 202.5, "still": {"still": 320, "dozing": 350, "asleep": 377}, "down": [26, 9, 5.7], "aside": [15, 6, 4.5], "land": [17, 6, 12.3],
                    "breath": 1.23, "stretch": 14},
           "gaze": {"far": [4.7, 3.3], "near": 250}, "eyes": {name: EYES for name in FUR},
           "sparks": {name: {"sit": [[150, 40], [430, -20]], "lie": [[130, 130], [410, 70]], "asleep": [[120, 200], [410, 130]]} for name in FUR},
            "places": places},
          open(assets / "motion.json", "w"), indent=1)
