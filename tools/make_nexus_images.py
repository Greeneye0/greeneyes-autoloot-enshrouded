"""Listing images for Greeneye's Autoloot, in the look of the other mods' (Georgia, gold boxes, dashed arrows).
Raw shots (2560 x 1600, taken in the game): _release/auto-loot-<version>/images/raw. Usage: python tools/make_nexus_images.py"""
import os
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

MAP = "C:/mods/enshrouded/UnlockMapMarkers/tools/make_nexus_images.py"
src = open(MAP, encoding="utf-8").read()
exec(src[: src.index("# 00 header banner")].replace('"bottom": (x + w / 2, y + h)}', '"bottom": (x + w / 2, y + h), "top": (x + w / 2, y)}'))  # GOLD, HOT, TXT, font, callout, ring
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../_release/auto-loot-1.3.0/images/").replace("\\", "/")
RAW = OUT + "raw/"
ITEMS = (256, 132, 2304, 1468)    # the item window with its corners
SETTINGS = (48, 72, 1712, 1530)   # the settings and the explanation beside them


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
im, p = stage("settings-smash", SETTINGS, (2400, 1660), (740, 215), 1600)
heading(im, "GREENEYE'S AUTOLOOT", "Walk past it, and it's in your bag")
W = 640
callout(im, 40, 380, "Set your radius", "a ring on the ground shows it", target=p(125, 343), size=42, width=W)
callout(im, 40, 590, "Choose what it takes", "loot, corpses, chests, plants", target=p(125, 528), size=42, width=W)
callout(im, 40, 800, "Smash barrels and crates", "never in or near a base", target=p(125, 712), size=42, width=W)
callout(im, 40, 1160, "Salvage gear as you loot", "up to the rarity and level you set", target=p(125, 1098), size=42, width=W)
callout(im, 40, 1440, "Your own item list", "what to skip, how many to keep", target=p(100, 1410), size=42, width=W)
x, y = p(1072, 850)
callout(im, x, y, "Every setting is explained", "with what it is set to at first", size=38, width=560, target=(x + 280, p(0, 650)[1]), anchor_side="top")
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

# 06 what is off at first, in the mod's own words ---------------------------------------------------
im = ImageEnhance.Brightness(raw("settings-chests").resize((2400, 2020)).filter(ImageFilter.GaussianBlur(38))).enhance(0.38).convert("RGBA")
heading(im, "Barrels, chests, plants and old gear", "All four are off until you switch them on")
for i, shot in enumerate(("settings-smash", "settings-chests", "settings-harvestables", "settings-salvage")):
    low = i > 1
    pane = raw(shot).crop((1046, 140, 1668, 560 if low else 670))
    w = 1120
    pane = pane.resize((w, round(pane.height * w / pane.width)), Image.LANCZOS)
    x, y = 60 + i % 2 * (w + 40), 1198 if low else 200
    im.paste(pane, (x, y))
    ring(im, (x - 4, y - 4, x + w + 4, y + 4 + pane.height))
finish(im, "06-chests-plants-salvage.jpg")

# 07 Kiln -----------------------------------------------------------------------------------------
im, p = stage("kiln-settings", (90, 200, 2466, 1440), (2400, 1480), (60, 195), 2280)
heading(im, "Works with Kiln, and without it", "The same settings in Kiln's menu, with a picture for each")
finish(im, "07-kiln.jpg")

# 08 the preview card of 1.3.0 --------------------------------------------------------------------
# art/smash-icons.png: barrel, crate, string, spike and logs side by side, the game's own item pictures
im = ImageEnhance.Brightness(raw("settings-smash").resize((2400, 1500)).filter(ImageFilter.GaussianBlur(38))).enhance(0.38).convert("RGBA")
heading(im, "GREENEYE'S AUTOLOOT 1.3.0", "New: Smash Objects breaks barrels, crates, jars and furniture, and picks up what falls out")
strip = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../art/smash-icons.png")).convert("RGBA")
icons = [strip.crop((i * strip.height, 0, (i + 1) * strip.height, strip.height)) for i in range(5)]


def put(icon, cx, cy, size):
    icon = icon.crop(icon.getbbox())
    k = size / max(icon.size)
    icon = icon.resize((round(icon.width * k), round(icon.height * k)), Image.LANCZOS)
    at = (round(cx - icon.width / 2), round(cy - icon.height / 2))
    shade = Image.new("RGBA", im.size, (0, 0, 0, 0))
    shade.paste((0, 0, 0, 170), (at[0] + 10, at[1] + 14), icon.getchannel("A"))
    im.alpha_composite(shade.filter(ImageFilter.GaussianBlur(12)))
    im.alpha_composite(icon, at)


put(icons[1], 480, 600, 420); put(icons[0], 270, 510, 420)
d = ImageDraw.Draw(im)
d.line((740, 550, 890, 550), fill=GOLD + (255,), width=20)
d.polygon(((880, 500), (880, 600), (960, 550)), fill=GOLD + (255,))
put(icons[4], 1150, 520, 330); put(icons[2], 1410, 600, 230)
for i, (title, text) in enumerate((("Your base is safe", "nothing in or right next to a base breaks, not even an abandoned one"),
                                   ("Only what you want", "your item list and your limits decide what is worth smashing"),
                                   ("Off at first", "Shift+L > Smash Objects, or /loot smash on"))):
    callout(im, 90, 900 + i * 180, title, text, size=54, width=1470)
cut = raw("settings-smash").crop((990, 72, 1716, 1530))
w = 620
cut = cut.resize((w, round(cut.height * w / cut.width)), Image.LANCZOS)
im.paste(cut, (2400 - w - 130, 215))
finish(im, "00-new-in-1.3.0.jpg")

# 09 the preview card of 1.4.0 --------------------------------------------------------------------
RAW = OUT.replace("1.3.0", "1.4.0") + "raw/"
OUT = OUT.replace("1.3.0", "1.4.0")
im = ImageEnhance.Brightness(raw("backpack-mark").resize((2400, 1510)).filter(ImageFilter.GaussianBlur(38))).enhance(0.38).convert("RGBA")
heading(im, "GREENEYE'S AUTOLOOT 1.4.0", "New: mark items right in your backpack, and quest finds are left for you")


def piece(name, box, at, width, above=0):
    """A part of a shot in a gold line, with so much of its own plain background above. Returns a function from a place in
    the shot to the canvas."""
    cut = raw(name).crop(box)
    if above:
        more = Image.new("RGB", (cut.width, cut.height + above))
        more.paste(cut.crop((0, cut.height - above, cut.width, cut.height)), (0, 0))
        more.paste(cut, (0, above))
        cut = more
    k = width / cut.width
    cut = cut.resize((width, round(cut.height * k)), Image.LANCZOS)
    im.paste(cut, at)
    ring(im, (at[0] - 4, at[1] - 4, at[0] + cut.width + 4, at[1] + cut.height + 4))
    return lambda x, y: (round(at[0] + (x - box[0]) * k), round(at[1] + (y - box[1]) * k))


p = piece("backpack-mark", (264, 143, 1003, 392), (60, 210), 1380)
for x, y in ((520, 279), (760, 279)):
    ring(im, (*p(x - 5, y - 5), *p(x + 32, y + 32)))
p = piece("backpack-mark", (1400, 1336, 2284, 1466), (60, 755), 1380)
ring(im, (*p(1808, 1408), *p(2096, 1456)))
callout(im, 60, 1010, "Point at it, press U", "auto loot leaves that item from now on; press U again to undo", size=50, width=1380)
callout(im, 60, 1175, "On a controller: LT + Y", "or set your own key and button in autoloot.ini", size=50, width=1380)
callout(im, 60, 1340, "Marked items carry a sign", "the same list as Items and Limits in the settings", size=50, width=1380)

piece("settings-quest", (1049, 134, 1650, 418), (1520, 210), 820, above=14)
piece("chest-message", (1653, 730, 2508, 848), (1520, 645), 820)
callout(im, 1520, 785, "Quest finds are yours", "a message tells you why a chest stays shut", size=50, width=820)
callout(im, 1520, 925, "Uniques are never salvaged", "whatever rarity and level you set", size=50, width=820)
piece("settings-chests", (1049, 372, 1650, 560), (1520, 1070), 820)
callout(im, 1520, 1346, "Hollow Halls chests", "World Chests can now leave them to you", size=50, width=820)
finish(im, "00-new-in-1.4.0.jpg")

# 02 again: the settings with the row of 1.4.0 ----------------------------------------------------
im, p = stage("settings-quest", (48, 56, 1712, 1552), (2400, 1700), (740, 215), 1600)
heading(im, "GREENEYE'S AUTOLOOT", "Walk past it, and it's in your bag")
for y, target, title, text in ((350, (125, 318), "Set your radius", "a ring on the ground shows it"),
                               (545, (125, 497), "Choose what it takes", "loot, corpses, chests, plants"),
                               (740, (125, 676), "Smash barrels and crates", "never in or near a base"),
                               (935, (125, 854), "Quest finds stay yours", "unless you switch this on"),
                               (1200, (125, 1137), "Salvage gear as you loot", "up to the rarity and level you set"),
                               (1475, (100, 1436), "Your own item list", "what to skip, how many to keep")):
    callout(im, 40, y, title, text, target=p(*target), size=42, width=W)
x, y = p(1072, 850)
callout(im, x, y, "Every choice is explained", "the one you picked is marked", size=38, width=560, target=(x + 280, p(0, 765)[1]), anchor_side="top")
finish(im, "02-settings.jpg")

# 06 again: each choice on its own ------------------------------------------------------------------
im = ImageEnhance.Brightness(raw("settings-chests").resize((2400, 1150)).filter(ImageFilter.GaussianBlur(38))).enhance(0.38).convert("RGBA")
heading(im, "Barrels, chests, plants and old gear", "All four are off until you switch them on")
for i, shot in enumerate(("settings-smash", "settings-chests", "settings-harvestables", "settings-salvage")):
    piece(shot, (1056, 134, 1654, 1070), (41 + i * 586, 205), 560, above=16)
finish(im, "06-chests-plants-salvage.jpg")

# 10 the preview card of 1.5.0 --------------------------------------------------------------------
# the pictures at the top are the ones of Kiln's page (kiln/previews)
RAW = OUT.replace("1.4.0", "1.5.0") + "raw/"
OUT = OUT.replace("1.4.0", "1.5.0")
im = ImageEnhance.Brightness(raw("settings-bases").resize((2400, 1700)).filter(ImageFilter.GaussianBlur(38))).enhance(0.38).convert("RGBA")
heading(im, "GREENEYE'S AUTOLOOT 1.5.0", "New: harvest one plant and the rest of the bed follows, and salvage the old gear in your backpack")
for x, art, shot, box, title, text in (
        (60, "harvest-similar", "settings-bases", (1056, 372, 1654, 745), "Inside Bases: Harvest Similar", "everything else in your base stays as it is"),
        (1230, "salvage-backpack", "settings-salvage", (1056, 527, 1654, 900), "Salvage Gear: Backpack Too", "up to the rarity and level you set")):
    top = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../kiln/previews", art + ".png")).convert("RGB")
    top = top.resize((1110, round(top.height * 1110 / top.width)), Image.LANCZOS)
    im.paste(top, (x, 210))
    ring(im, (x - 4, 206, x + 1114, 214 + top.height))
    y = 210 + top.height + 36
    callout(im, x, y, title, text, size=50, width=1110)
    piece(shot, box, (x, y + 160), 1110)
callout(im, 60, 1545, "Loot says why it stayed", "open a corpse or a chest and look at the item", size=50, width=1110)
callout(im, 1230, 1545, "Speaks the game's language", "the one you picked in the game's settings", size=50, width=1110)
finish(im, "00-new-in-1.5.0.jpg")

# 11 the preview card of 1.5.2 --------------------------------------------------------------------
RAW = OUT.replace("1.5.0", "1.5.2") + "raw/"
OUT = OUT.replace("1.5.0", "1.5.2")
im = ImageEnhance.Brightness(raw("world-chests-in-sight").resize((2400, 1690)).filter(ImageFilter.GaussianBlur(38))).enhance(0.38).convert("RGBA")
heading(im, "GREENEYE'S AUTOLOOT 1.5.2", "New: it rests while you tame, can keep to the chests you see, and says less about limits")


def drawn(art, x, y):
    """One of the pictures of Kiln's page (kiln/previews). Returns where it ends."""
    top = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../kiln/previews", art + ".png")).convert("RGB")
    top = top.resize((1110, round(top.height * 1110 / top.width)), Image.LANCZOS)
    im.paste(top, (x, y))
    ring(im, (x - 4, y - 4, x + 1114, y + 4 + top.height))
    return y + top.height


for x, art, shot, box, title, text in (
        (60, "taming", "auto-loot-while-taming", (1056, 726, 1654, 915), "Rests while you tame", "or choose Auto Loot: While Taming Too, and it goes on"),
        (1230, "sight", "world-chests-in-sight", (1056, 370, 1654, 559), "World Chests: In Sight", "no more chests looted through a wall")):
    y = drawn(art, x, 210) + 36
    callout(im, x, y, title, text, size=50, width=1110)
    piece(shot, box, (x, y + 160), 1110)
drawn("limit-messages", 60, 1226)
callout(im, 1230, 1226, "Message when a limit is reached", "Every 10 Minutes, Once per Session, Only Once or Never", size=50, width=1110)
piece("items-and-limits-message", (1290, 408, 2256, 462), (1230, 1392), 1110)
callout(im, 1230, 1496, "Again once you have used some", "from a tenth below its limit, an item is announced again", size=50, width=1110)
finish(im, "00-new-in-1.5.2.jpg")
