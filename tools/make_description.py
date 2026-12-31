"""Writes dist/nexus/description.bbcode, the Nexus page's text: the "More mods" bar and the Contents links come from the lists
below, the changelog from dist/nexus/changelog-<version>.txt (newest first, the last 10). Usage: python tools/make_description.py"""
import pathlib, re
from urllib.parse import quote
root = pathlib.Path(__file__).resolve().parent.parent / 'dist/nexus'
ID, PAGE = 564, 'https://www.nexusmods.com/enshrouded/mods/%d'
IMG = 'https://staticdelivery.nexusmods.com/mods/5811/images/564/564-%s.jpg'
MODS = [(220, 'The Worst Map Mod', 'every map marker, chest and ore deposit on the world map, a minimap and dungeon maps.'),
        (515, 'HD Map add-on', 'the World Map and minimap as a photo of Embervale from straight above.'),
        (200, 'Find', 'press Shift+F in your base, type an item, and the chests that hold it light up.'),
        (195, 'Quick Deposit', 'press G twice and your backpack sorts itself into the right chests in your base.'),
        (255, 'Town Portals', 'press T to open a portal home to your Flame Altar, see the other side live, and come back.'),
        (219, 'Embervale Teleport', 'hold Shift and the left mouse button on the world map to teleport there.'),
        (272, 'Hollow Halls Progression', 'saves every Return Beacon you reach in the Hollow Halls so you can travel back to it.'),
        (384, 'Radiance', 'your character gives off light, like a Wax Torch you never have to hold.'),
        (518, 'Deshrouded', 'less Shroud: thin its fog, stop the Shroud timer and fast travel out of it.'),
        (540, 'Air Time', 'unlimited gliding and double jumps.'),
        (197, 'Continue', 'a CONTINUE entry above PLAY that takes you back into your last game in one click.'),
        (588, 'Undying Flameborn', 'character invulnerability. Choose what can kill you, and what only tries.')]


def pic(name): return '[center][img]%s[/img][/center]' % (IMG % name)
def items(*lines): return '[list]\n' + ''.join('[*]%s[/*]\n' % l for l in lines) + '[/list]'


SECTIONS = [
('What it does', """Walk past it, and it's in your bag. Greeneye's Autoloot picks up the loot around you, and you decide what "loot" means.
""" + items(
"[b]Loose loot and corpses[/b] within your radius, from 1 to 50 meters. Corpses are searched the way pressing E does it, so special items come along.",
"[b]Plants and crops, if you want.[/b] Wild plants, and your own crops once they are fully grown. Young ones stay in the ground.",
"[b]Harvest one, get the whole bed.[/b] In your base it can wait until you harvest a plant by hand, and then harvest all the ripe ones of that kind around you.",
"[b]World chests, if you want.[/b] It takes what your list allows and leaves the rest inside.",
"[b]Quest finds stay yours.[/b] Quest objects, collectibles and one-of-a-kind finds are left for you, unless you say otherwise.",
"[b]Barrels, crates and furniture, if you want.[/b] It smashes them and picks up what falls out. Never in or right next to a base.",
"[b]Your own item list.[/b] Skip what you don't need, or pick up only what you list. Mark an item right in your backpack with U. One item at a time or a whole category, such as armor, weapons, bait or food.",
"[b]Limits.[/b] It stops at 1000 of an item, counting your backpack and the storage in [b]all[/b] your bases. Set another number for everything or for one item. Runes and other currency have no limit.",
"[b]Salvage as you loot.[/b] Old gear turns into runes, up to a rarity and level you pick, and the other gear in your backpack too if you like. A message shows each piece.",
"[b]Everyone has their own settings.[/b] On a server, each player sets it up the way they like. Nobody has to be an admin.",
"[b]Looks like the game.[/b] The settings window is built from the game's own pieces, in all 15 languages, with mouse or controller.") + "\n" + pic('1798165621-1252679860')),

('Installation', """Download the ZIP: there is only one. Whatever runs the world does the looting, so the mod has to be there. Each player should install it in their own game too, to set it up their way.
""" + items(
"[b]You play alone, or friends join your world:[/b] install it in your game. Friends install it in theirs too, for the settings window.",
"[b]You join a friend's world:[/b] your friend needs it for the looting. Install it in your game too, for the settings window.",
"[b]You play on a dedicated server:[/b] the server needs it for the looting. Install it in your game too, for the settings window.") + """
In your own game it adds the Shift+L window, the radius ring and marking items with U, and it makes Auto Loot wait while you have a window open. Without it you still get the loot, and the chat command [i]/loot[/i] changes your settings.

[size=3][b]In your game[/b][/size]
Pick [b]one[/b] of these ways.

[b]By hand (Windows)[/b]
1. Close Enshrouded.
2. In Steam, right-click Enshrouded > Manage > Browse local files.
3. Copy [b]dbgcore.dll[/b] and the [b]greeneye[/b] folder from the ZIP into that folder, next to [i]enshrouded.exe[/i].
4. Start the game, load your world and press [b]Shift+L[/b].

[b]With Kiln[/b]
1. Close Enshrouded. In Kiln, choose your profile, then [b]Add Mod[/b], and pick the ZIP without extracting it.
2. Leave the Greeneye entry on: it runs the mod. The entry [b]Greeneye's Autoloot[/b] adds a settings page in Kiln; turn off only that one if you don't want the page.
3. Start the game with Kiln.
Coming from the normal install? Leave the [i]greeneye[/i] folder where it is, so your settings stay.

[b]Linux (Steam Deck, Proton, Wine)[/b]
1. Copy the files as in "By hand", then rename [i]dbgcore.dll[/i] to [i]dinput8.dll[/i].
2. In Steam, open Enshrouded > Properties > Launch Options and enter:
[code]WINEDLLOVERRIDES="dinput8=n,b" %command%[/code]
[i]LINUX.txt[/i] in the ZIP has the full guide, also for when another mod already uses dinput8.dll. I haven't tested this mod on Linux myself.

[size=3][b]On a dedicated server[/b][/size]
1. Stop the server.
2. Copy [b]dbgcore.dll[/b] and the [b]greeneye[/b] folder next to [i]enshrouded_server.exe[/i]. The [i]kiln[/i] folder isn't needed there.
3. Start the server.
4. Each player installs it in their own game too, as above, for the settings window.

[size=3][b]Good to know[/b][/size]
[b]Is it running?[/b] Press Shift+L, or type [i]/loot[/i] in the chat. An answer means the world has it.

[b]Uninstall:[/b] delete [i]greeneye\\auto-loot[/i]; if no other Greeneye mod is left, also [i]dbgcore.dll[/i] and the [i]greeneye[/i] folder."""),

('Settings', """Shift+L opens them (controller: hold LB and press B). Point at a setting, and the right side says what it does. Alt+L (controller: LB + right stick click) turns Auto Loot on or off without the window. All keys can be changed.
""" + items(
"[b]Radius[/b]: 1 to 50 m. While you change it, the window clears away and a ring on the ground shows how far it reaches. Loose loot needs a clear line of sight. Corpses, plants and chests do not, so a large radius reaches into rooms you haven't been in. For chests you can change that, see Chests.",
"[b]Auto Loot[/b]: On, Off, or While Taming Too. With On, it rests while you tame an animal: from taking bait in hand until the animal is tamed or you walk away. On a server this needs version 1.5.2 there.",
"[b]Loose Loot[/b], [b]Corpses[/b], [b]Bosses and Elites[/b]: on at first.",
"[b]World Chests[/b], [b]Smash Objects[/b] and [b]Harvestables[/b]: off at first.",
"[b]Quest Finds[/b]: off at first. Quest objects, collectibles and one-of-a-kind finds are left for you, also in chests. Some quests are only offered while you haven't found their object yet, so taking it early can cost you the quest.",
"[b]Inside Bases[/b]: Off leaves everything inside building zones alone. Harvest Similar does too, until you harvest a plant there by hand: then all ripe ones of the same kind within your radius follow, even with Harvestables off. The same goes for milk, eggs and wool from tame animals. Your list and limits count. On a server this needs version 1.5.1 there.",
"[b]Salvage Gear[/b], [b]Highest Rarity[/b], [b]Highest Level[/b]: see Salvaging.",
"[b]Items and Limits[/b]: your list, see below.") + "\n" + pic('1798104674-54220713')),

('Items and Limits', """Stop picking up what you have enough of. "What to pick up" has two choices, [b]Everything except your list[/b] and [b]Only your list[/b], and each keeps its own list.
""" + items(
"[b]Simple[/b]: type a name and click Add. Below your list you see what is at its limit, with a button to lift it.",
"[b]Advanced[/b]: every item by category, how many you have, and a limit for each. Simple and Advanced are two views of the same rules.",
"[b]Lowest gear level[/b]: lower armor, shields, rings and weapons are left, unless your salvage settings turn them into runes.",
"[b]Straight from your backpack[/b]: point at an item and press U (controller: hold LT and press Y). Auto Loot leaves it from then on, and a small sign marks it. Press U again to undo. It is the same list.",
"[b]A message tells you[/b] when loot stays because of a limit. Press E and you get it anyway. Choose how often: Every 10 Minutes, Once per Session (the default), Only Once or Never. With the two in the middle, an item is announced again once you are a tenth below its limit. On a server this needs version 1.5.2 there.",
"[b]Why was it left?[/b] Open a corpse or a chest, point at an item, and its details say why Auto Loot left it: your limit, your list, a setting that is off. On a server this needs version 1.5.0 there.") + "\n" + '[center][img]%s[/img]\n\n[img]%s[/img][/center]' % (IMG % '1798104681-1524688792', IMG % '1798104688-841453730')),

('Chests', """World Chests opens the chests within your radius and takes what your list, your gear level and your limits allow. If nothing in a chest is for you, it stays as it is.
""" + items(
"[b]Trapped chests are opened too[/b], and that sets off the trap, also when you are still some steps away.",
"[b]A chest that needs a lockpick[/b] is opened if you carry the right one, and that uses it up, just as by hand.",
"[b]Only what you can see:[/b] choose In Sight, and chests behind a wall or on another floor stay shut. It doesn't matter which way you look. On a server this needs version 1.5.2 there.",
"[b]Hollow Halls:[/b] choose Not in Halls, and the chests in there are left for you.",
"[b]Quest objects and one-of-a-kind finds:[/b] a chest that holds one stays shut, unless Quest Finds is on. A message tells you so when you stand at it.",
"[b]On a server[/b] both of these need version 1.4.0 there, and so does keeping one-of-a-kind finds out of Salvage.",
"[b]Never opened:[/b] your own storage, chests that need a key, and the sarcophagi in the Hollow Halls that ask for ectoplasm.") + "\n" + pic('1798165613-1002930614')),

('Smashing', """Smash Objects breaks barrels, crates, jars, sacks, vases and furniture within your radius and picks up what falls out: some of what they are made of, and in many of them a little loot. Your list and your limits count here too, so a plain table stays whole when you don't want its wood.
""" + items(
"[b]Never smashed:[/b] anything in a base or within 2 meters of one, whoever owns it, also when it was abandoned.",
"[b]Also left alone:[/b] whatever a chest, a note or another thing you can use stands on, lights, crafting stations, doors, and barrels that explode.",
"[b]Quiet and free:[/b] enemies don't hear it and your weapon doesn't wear. When your backpack is too full for the pieces, it stops smashing.",
"[b]On a server[/b] this needs version 1.3.0 there.") + "\n" + pic('1798118594-1266921079')),

('Salvaging', """Off at first. Salvaged gear becomes runes, the way the game's own Salvage does it, and is gone for good. A piece only goes if it isn't above your highest rarity [b]and[/b] your highest level. It starts at Uncommon and level 10.
""" + items(
"[b]On[/b]: only gear that Auto Loot has just picked up. What you already have, craft or pick up yourself stays.",
"[b]Backpack Too[/b]: the other gear in your backpack as well, also what you crafted, picked up yourself or just took off. On a server this needs version 1.5.0 there.",
"[b]What always stays[/b]: what you wear, both rows of your action bar, tools, one-of-a-kind finds, and what you marked with U, or with K in [url=https://www.nexusmods.com/enshrouded/mods/195]Quick Deposit[/url].") + """
While you have a window open, gear waits and is salvaged once you close it. To keep a piece, put it on, store it or mark it before you close the window."""),

('Languages', """The window follows the language set in the game: English, French, Italian, German, Spanish, Japanese, Korean, Polish, Portuguese (Brazil), Russian, Simplified Chinese, Traditional Chinese, Turkish, Ukrainian and Thai. The translations were made with AI. If a word reads oddly in your language, please post a better one in the comments."""),

('Compatibility', items(
"[b]Made to survive game updates.[/b] The mod finds its place in the game's code when it starts. If an update moves something it can't find again, it switches off only that part and says so in its log.",
"[b]Use one auto loot mod at a time.[/b] Two of them would grab the same loot.",
"[b]What I tested:[/b] single player and worlds I host. Several players at once and dedicated servers are newer ground, so please tell me how it goes.",
"[b]Players who may not change a world[/b] (a server role without that right) get no loot from it.",
"[b]It waits while you have a screen open[/b] or are in the middle of an action, and catches up after. On a server or in a friend's world this needs the mod in your game too.",
"[b]Runs next to other mods.[/b] It uses the Greeneye Loader ([i]dbgcore.dll[/i]), which all my mods share.")),

('FAQ', """[b]My server has the mod. What happens to players who don't have it?[/b]
They can join as usual, and they get auto loot too, because the server does the looting. They start with the server's defaults. If the server has text chat on, they can change their own settings with [i]/loot[/i] in the chat ([i]/loot help[/i] lists the commands). I still recommend the mod for everyone: without it there's no settings window, and Auto Loot doesn't pause while they have a window open, which can interrupt them at a crafting station.

[b]I have the mod, but the server doesn't. Does anything break?[/b]
No. There's just no auto loot on that server. You loot as in the normal game, and Shift+L tells you there's no answer from the server.

[b]Do my settings come with me to another server?[/b]
No. Each server keeps them, separately for each player. On a new server you start with its defaults, set it up once, and it remembers you. A friend's world works the same way.

[b]What are the server's defaults, and can I change them?[/b]
A 5 m radius with loose loot, corpses, bosses and elites on. World chests, plants, smashing and salvaging are off, and it stops at 1000 of an item. To change the radius or what is picked up, stop the server, edit [i]greeneye\\auto-loot\\autoloot.ini[/i] there and start it again. What a player has set for themselves stays."""),

('Troubleshooting', """If something doesn't work, please post these with your report:
""" + items(
"[i]greeneye\\auto-loot\\autoloot.log[/i], from the game or the server that runs the world: what it picked up, and what it left and why.",
"[i]greeneye\\loader.log[/i], if the window doesn't open at all.") + """
Something stays on the ground? Look at Items and Limits first: it may be at its limit, or on your list."""),

('Credits', items(
"[b]Lomack[/b], for helping test. Thank you!",
"[b]FWSWBN[/b] and [b]hynotes[/b], for the idea to smash barrels and furniture.",
"[b]hynotes[/b], for the ideas to salvage what is already in the backpack and to rest while taming.",
"[b]JoteRuso[/b], for the idea to harvest the rest of a crop after the first one by hand, and to do the same with animals.",
"[b]AM1908[/b], for the quest that auto looting could break, and the ideas for chests.",
"[b]hshemaleh[/b], for reporting that the language set in the game was ignored.",
"[b]sneh0nja[/b], for reporting loot that stayed behind on corpses, and the idea to open only chests in sight.",
"[b]ZZIIIPP[/b], for asking for a way to turn off the messages about limits.",
"[b]cw[/b], for the plant list of [url=https://www.nexusmods.com/enshrouded/mods/170]Auto Loot Plus[/url] (MIT License), which tells wild plants from planted ones.")),
]

changes = []
for f in sorted(root.glob('changelog-*.txt'), key=lambda f: [int(x) for x in re.findall(r'\d+', f.name)], reverse=True)[:10]:
    changes.append('[b]%s[/b]\n%s' % (f.stem.split('-')[1], items(*[l for l in f.read_text(encoding='utf-8').splitlines() if l.strip()])))
SECTIONS += [('More mods by GreeneyeDS', 'They all run on the Greeneye Loader, so they install side by side.\n' +
              items(*['[url=%s][b]%s[/b][/url]: %s' % (PAGE % i, n, t) for i, n, t in MODS])),
             ('Changelog', 'The last 10 versions, newest first.\n\n' + ''.join(changes))]


def plain(s): return re.sub(r'\[/?[a-zA-Z*][^\]]*\]', '', re.sub(r'\[img\].*?\[/img\]', '', s))
def link(title, body):
    words = ' '.join(plain(body).split()[:2])  # the heading, followed by the section's first words
    q = lambda s: quote(s, safe='').replace('-', '%2D')
    return '[url=%s#:~:text=%s,-%s]%s[/url]' % (PAGE % ID, q(title), q(words), 'More mods' if title.startswith('More') else title)


order = sorted(SECTIONS, key=lambda s: s[0] != 'Installation')
index = ' | '.join(('[b]%s[/b]' if t == 'Installation' else '%s') % link(t, b) for t, b in order)
text = """[center][size=6][b]GREENEYE'S AUTOLOOT[/b][/size]
[size=4][color=#e8c882]It only takes what you want[/color][/size]

[size=3]Loot, corpses, crops and chests, straight into your bag. With your own list, limits and salvaging.[/size]

[b]Where it goes:[/b] on whatever runs the world (your game or the dedicated server), and in each player's own game for the settings window.[/center]

[center][b]More mods by GreeneyeDS:[/b] """ + ' · '.join('[url=%s]%s[/url]' % (PAGE % i, n) for i, n, _ in MODS) + """[/center]

[center][size=3][b]Contents[/b][/size]
""" + index + '[/center]\n\n[line]\n\n' + '\n\n[line]\n\n'.join('[size=4][b]%s[/b][/size]\n\n%s' % s for s in SECTIONS) + """

[line]

[size=2]Open source (MIT): [url=https://github.com/Greeneye0/greeneyes-autoloot-enshrouded]github.com/Greeneye0/greeneyes-autoloot-enshrouded[/url] · Releases: [url=https://github.com/Greeneye0/greeneyes-autoloot-enshrouded/releases]github.com/Greeneye0/greeneyes-autoloot-enshrouded/releases[/url]. Made with the help of AI (Claude by Anthropic); the banner and card art is AI-generated too. The screenshots are in-game; Enshrouded and its assets belong to Keen Games.[/size]
"""
(root / 'description.bbcode').write_text(text, encoding='utf-8', newline='\n')
print(len(text), 'characters')
