"""How the downloaded disk image looks: the app, an arrow, the Applications folder. Read by dmgbuild."""
files = ["build/Neko Desk.app", "LICENSE"]
symlinks = {"Applications": "/Applications"}
icon = "build/Neko Desk.app/Contents/Resources/AppIcon.icns"
background = "builtin-arrow"
window_rect = ((200, 200), (640, 400))
icon_size = 128
text_size = 13
icon_locations = {"Neko Desk.app": (140, 120), "Applications": (500, 120), "LICENSE": (320, 290)}
