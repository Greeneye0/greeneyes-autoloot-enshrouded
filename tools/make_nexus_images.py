"""Listing images for Greeneye's Autoloot, in the look of the other mods' (Georgia, gold boxes, dashed arrows).
Raw shots (2560 x 1600, taken in the game): _release/auto-loot-1.2.0/images/raw. Usage: python tools/make_nexus_images.py"""
import os
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

MAP = "C:/mods/enshrouded/UnlockMapMarkers/tools/make_nexus_images.py"
src = open(MAP, encoding="utf-8").read()
exec(src[: src.index("# 00 header banner")].replace('"bottom": (x + w / 2, y + h)}', '"bottom": (x + w / 2, y + h), "top": (x + w / 2, y)}'))  # GOLD, HOT, TXT, font, callout, ring
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../_release/auto-loot-1.2.0/images/").replace("\\", "/")
RAW = OUT + "raw/"
ITEMS = (256, 132, 2304, 1468)    # the item window with its corners
SETTINGS = (48, 96, 1712, 1500)   # the settings and the explanation beside them


def raw(name):
    im = Image.open(RAW + name + ".png").convert("RGB")
    return ImageEnhance.Contrast(im).enhance(1.04)


def window_mask(size):
    """The item window without the world (and the map mod's minimap) around it: its frame and the rings on its corners."""
    m = Image.new("L", size, 0)
    d = ImageDraw.Draw(m)
    d.rectangle((288, 165, 2275, 1435), fill=255)
    for x, y, r in ((290, 170, 34), (288, 250, 17), (2266, 170, 27), (2267, 1350, 18), (2266, 1430, 34), (288, 1428, 26)):
        d.ellipse((x - r, y - r, x + r, y + r), fill=255)
    return m


def stage(name, box, size, at, width, mask=None):
    """The window cut out of its shot, on a dark blurred copy of the same place. Returns the canvas and a function from a
    place in the shot to the canvas."""
    im = raw(name)
    back = im.resize(size, Image.LANCZOS).filter(ImageFilter.GaussianBlur(38))
    back = ImageEnhance.Brightness(back).enhance(0.38).convert("RGBA")
    k = width / (box[2] - box[0])
    small = (width, round((box[3] - box[1]) * k))
    cut = im.crop(box).resize(small, Image.LANCZOS)
    back.paste(cut, at, mask(im.size).crop(box).resize(small, Image.LANCZOS) if mask else None)
    return back, lambda x, y: (round(at[0] + (x - box[0]) * k), round(at[1] + (y - box[1]) * k))


def heading(im, title, sub, y=34):
    d = ImageDraw.Draw(im)
    ft, fs = font(True, 74), font(False, 38)
    x = im.width / 2
    d.text((x + 3, y + 4), title, font=ft, fill=(0, 0, 0, 255), anchor="ma")
    d.text((x, y), title, font=ft, fill=HOT + (255,), anchor="ma")
    d.text((x, y + 94), sub, font=fs, fill=TXT + (255,), anchor="ma")


def finish(im, name):
    im = im.convert("RGB")
    im.save(OUT + name, quality=91)
    print(name, im.size)


# 01 the ring -------------------------------------------------------------------------------------
im = raw("ring-15").crop((0, 60, 1990, 1300)).convert("RGBA")
callout(im, 700, 60, "See how far it reaches", "The ring follows the ground while you move the slider", size=50, target=(960, 562), anchor_side="bottom")
callout(im, 60, 1080, "GREENEYE'S AUTOLOOT", "Any radius from 1 to 50 meters", size=54)
finish(im, "01-radius-ring.jpg")

# 02 the settings ---------------------------------------------------------------------------------
im, p = stage("settings-harvestables", SETTINGS, (2400, 1660), (720, 215), 1640)
heading(im, "GREENEYE'S AUTOLOOT", "Walk past it, and it's in your bag")
W = 640
callout(im, 40, 400, "Set your radius", "a ring on the ground shows it", target=p(125, 366), size=42, width=W)
callout(im, 40, 680, "Choose what it takes", "loot, corpses, chests, plants", target=p(125, 645), size=42, width=W)
callout(im, 40, 1130, "Salvage gear as you loot", "up to the rarity and level you set", target=p(112, 1125), size=42, width=W)
callout(im, 40, 1390, "Your own item list", "what to skip, how many to keep", target=p(108, 1342), size=42, width=W)
x, y = p(1072, 800)
callout(im, x, y, "Every setting is explained", "with what it is set to at first", size=38, width=560, target=(x + 280, p(0, 620)[1]), anchor_side="top")
finish(im, "02-settings.jpg")

# 03 items and limits, simple ---------------------------------------------------------------------
im, p = stage("items-search", ITEMS, (2400, 1760), (170, 200), 2060, window_mask)
heading(im, "Items and Limits", "Stop picking up what you have enough of")
ring(im, (*p(308, 690), *p(1222, 1292)))
ring(im, (*p(1302, 558), *p(2254, 1296)))
callout(im, 60, 1600, "Limits count your storage too", "your backpack and the chests in all your bases", target=p(308, 990), size=42, width=960, anchor_side="top", via=((112, 1560), (112, p(0, 990)[1])))
callout(im, 1380, 1600, "Skip any item with one click", "search by name, then Add", target=p(2254, 930), size=42, width=960, anchor_side="top", via=((2298, 1560), (2298, p(0, 930)[1])))
finish(im, "03-items-simple.jpg")

# 04 items and limits, advanced -------------------------------------------------------------------
im, p = stage("items-advanced-food", ITEMS, (2400, 1760), (170, 200), 2060, window_mask)
heading(im, "Every item, sorted by category", "The Advanced tab: see what you have, and set a limit for each item")
ring(im, (*p(308, 684), *p(842, 1218)))
ring(im, (*p(1928, 610), *p(2216, 1218)))
callout(im, 60, 1600, "Add a whole category", "armor, weapons, food and more", target=p(308, 960), size=42, width=960, anchor_side="top", via=((112, 1560), (112, p(0, 960)[1])))
callout(im, 1380, 1600, "A limit for each item", "or one limit for everything, 1000 at first", target=p(2216, 930), size=42, width=960, anchor_side="top", via=((2298, 1560), (2298, p(0, 930)[1])))
finish(im, "04-items-advanced.jpg")

# 05 at the limit ---------------------------------------------------------------------------------
im, p = stage("items-advanced-limit", ITEMS, (2400, 1620), (170, 200), 2060, window_mask)
heading(im, "At the limit? It stays on the ground", "One list shows everything you already have enough of")
finish(im, "05-at-the-limit.jpg")

# 06 chests, plants and salvage in the mod's own words --------------------------------------------
im = ImageEnhance.Brightness(raw("settings-chests").resize((2400, 1180)).filter(ImageFilter.GaussianBlur(38))).enhance(0.38).convert("RGBA")
heading(im, "Chests, plants and old gear", "All three are off until you switch them on")
for i, shot in enumerate(("settings-chests", "settings-harvestables", "settings-salvage")):
    pane = raw(shot).crop((1046, 160, 1668, 780))
    w = 736
    pane = pane.resize((w, round(pane.height * w / pane.width)), Image.LANCZOS)
    x = 60 + i * (w + 36)
    im.paste(pane, (x, 330))
    ring(im, (x - 4, 326, x + w + 4, 334 + pane.height))
finish(im, "06-chests-plants-salvage.jpg")

# 07 Kiln -----------------------------------------------------------------------------------------
im, p = stage("kiln-settings", (90, 200, 2466, 1440), (2400, 1480), (60, 195), 2280)
heading(im, "Works with Kiln, and without it", "The same settings in Kiln's menu, with a picture for each")
finish(im, "07-kiln.jpg")
