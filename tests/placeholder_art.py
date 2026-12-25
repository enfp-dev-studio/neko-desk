#!/usr/bin/env python3
"""Stand-ins for the pictures of the scene, so the app builds and runs before the real ones are in the repository."""
import json, runpy
from pathlib import Path
from PIL import Image, ImageDraw

assets = Path(__file__).resolve().parent.parent / "assets"
SIDE = 627                                             # of the square every piece is cut from
FUR = {"cheese": "#ffb154", "russian": "#8c8c91", "ragdoll": "#fff6e6"}
KEYS = [("#f7d070", 200, 380), ("#f4a7b5", 300, 400), ("#94cdf7", 400, 420)]  # colour, middle, where paws rest
EYES = {"sit": (300, 120), "lie": (300, 225)}
GROUND, PRESS = 350, 14                                # what the body stands on, how far a key goes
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


def eyes(d, pose, kind):
    for x in (EYES[pose][0] - 50, EYES[pose][0] + 50):
        y = EYES[pose][1]
        if kind == "open":
            blob(d, x, y, 26, 28, "black")
        elif kind == "joy":
            d.arc((x - 16, y - 12, x + 16, y + 16), 180, 360, fill="black", width=8)
        else:
            d.line((x - 16, y, x + 16, y), fill="black", width=8)


def mouth(d, pose, joy=False):
    x, y = EYES[pose]
    blob(d, x, y + 34, 36, 36, "#ff8c9b") if joy else d.arc((x - 18, y + 10, x + 18, y + 36), 0, 180, fill="black", width=8)


def body(d, pose, fur):
    x, y = EYES[pose]
    blob(d, 460, GROUND - 60, 90, 120, fur)
    slab(d, x - 110, x + (110 if pose == "sit" else 160), y + 20, GROUND, fur)


def arm(d, fill, more=0):                              # upright, from the ankle to the shoulder
    d.rounded_rectangle((SIDE / 2 - 18 - more, 340 - more, SIDE / 2 + 18 + more, 460), 18, fill=fill)


def paw(d, fill, more=0):
    d.ellipse((SIDE / 2 - 28 - more, 415 - more, SIDE / 2 + 28 + more, 455 + more), fill=fill)


for name, fur in FUR.items():
    for piece, draw in ("arm", arm), ("paw", paw):
        picture(f"scene/{name}/{piece}_line", lambda d: draw(d, "black", 7))
        picture(f"scene/{name}/{piece}", lambda d: draw(d, "white"))
    for pose in "sit", "lie":
        at, (x, y) = f"scene/{name}/{pose}", EYES[pose]
        picture(f"{at}/body", lambda d: body(d, pose, fur))
        picture(f"{at}/head", lambda d: blob(d, x, y + 5, 300, 220, fur))
        for kind in "open", "blink", "joy":
            picture(f"{at}/eyes_{kind}", lambda d: eyes(d, pose, kind))
        picture(f"{at}/mouth", lambda d: mouth(d, pose))
        picture(f"{at}/mouth_joy", lambda d: mouth(d, pose, True))
for name in FUR:
    picture(f"scene/{name}/sit/chin", lambda d: d.arc((EYES["sit"][0] - 60, EYES["sit"][1] + 40, EYES["sit"][0] + 60, EYES["sit"][1] + 116), 20, 160, fill="black", width=7))
picture("scene/keyboard/shadow", lambda d: d.ellipse((110, 470, 520, 540), fill=(0, 0, 0, 34)))
picture("scene/keyboard/base", lambda d: slab(d, 140, 460, 350, 490, "#f2e2d6"))
picture("scene/keyboard/front", lambda d: slab(d, 140, 460, 470, 510, "#f2e2d6"))
for k, (colour, x, y) in enumerate(KEYS):
    picture(f"scene/keyboard/key{k + 1}", lambda d: slab(d, x - 46, x + 46, y - 18, 485, colour))
picture("scene/keyboard/letter", lambda d: (d.rounded_rectangle((7, 7, 68, 72), 17, fill="#080808"), d.rounded_rectangle((12, 12, 63, 67), 11, fill="#d6cbe2"),
                                  d.rounded_rectangle((12, 12, 63, 60), 11, fill="#fffcf6")), place=False)

for name, side in [("app-1024", 1024), ("app-16", 16), ("app-32", 32), ("tray-template", 18), ("tray-template@2x", 36),
                   *((f"tray-{n}", n) for n in (16, 20, 24, 32, 48))]:
    icon = Image.new("RGBA", (side, side))
    ImageDraw.Draw(icon).ellipse((side * 0.1, side * 0.1, side * 0.9, side * 0.9), fill="black")
    (assets / "icon").mkdir(exist_ok=True)
    icon.save(assets / f"icon/{name}.png")
runpy.run_path(str(assets.parent / "tools/make_ico.py"))

def shoulder(x, y, follows, second=(0, 0)):            # goes with the body, and with the paw to the second key
    return {"at": [x, y], "follows": follows, "pull": [[0, 0], second, [0, 0]]}


limbs = {side: [f"{side}_{piece}" for piece in ("arm_line", "paw_line", "arm", "paw")] for side in ("left", "right")}
order = ["base", "key1", "key2", "key3", "front", *limbs["left"], "body", *limbs["right"], "head", "eyes", "mouth"]
json.dump({"scene": {"w": 1650, "h": 720, "middle": [511, 130], "step": [500, 0], "from_left": ["russian", "cheese", "ragdoll"]}, "pt_per_px": 0.34,
           "keys": [{"up_to": up_to, "paw": paw, "press": [0, PRESS], "lean": [-8 if k == 1 else 0, 0], "letter": [x - 60, 480 + y / 10]}
                    for k, (up_to, paw, (_, x, y)) in enumerate(zip((4.0, 6.6, 99), "LRR", KEYS))],
           "letter": {"rise": 11.5, "tilt": 0},
           "poses": {"sit": {"lift": [-5, -13], "order": [*order[:-2], "chin", *order[-2:]]}, "lie": {"lift": [-3, -9], "order": order}},
           "cats": {name: {"sit": {"eyes": EYES["sit"], "arms": [shoulder(230, 250, [0.5, 1]), shoulder(370, 270, [0, 1], [-15, 0])], "sparks": [[150, 30], [440, -30]]},
                           "lie": {"eyes": EYES["lie"], "arms": [{"from_ankle": [30, -80]}, shoulder(415, 310, [0, 0], [-60, 15])], "sparks": [[130, 125], [440, 75]]},
                           "meet": [300, 195], "feet": [(x + (6 if k == 0 and name == "russian" else 0), y) for k, (_, x, y) in enumerate(KEYS)]} for name in FUR},
           "leg": {"sole": [SIDE / 2, 450], "ankle": [0, -22], "shoulder": [SIDE / 2, 350]},
           "stands": [300, GROUND], "neck": 230, "dip": 1.7, "nod": [0, 12], "swerve": [-3, 6],
           "breath": 0.75, "stretch": 14, "bob": [26, 9, 5.7], "gaze": {"far": [4.7, 3.3], "near": 250},
           "places": places},
          open(assets / "motion.json", "w"), indent=1)
