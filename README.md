# Greeneye's Autoloot for Enshrouded

It only takes what you want.

![Greeneye's Autoloot](dist/nexus/images/header.jpg)

Picks up the loot around you: loose drops, corpses and, if you want, wild plants, ripe crops, world chests and what's inside barrels and crates. You choose which items it takes and how many of each.

- **Your own list.** Skip what is on it, or pick up only what is on it. Single items or whole categories, and a lowest gear level.
- **Limits.** Stops at 1000 of an item, counting your backpack and the storage in all your bases. Change it for everything or for one item, and choose how often a message tells you about it.
- **Salvage as you loot.** Old gear turns into runes, up to a rarity and level you pick. If you like, the other gear in your backpack too.
- **Smashes barrels, crates and furniture**, if you want. Never in or right next to a base.
- **Crops only when ripe**, read from their growing stage.
- **Everyone has their own settings**, on servers too. No admin needed.
- **Shift+L** opens the settings (controller: hold LB and press B). **Alt+L** turns it on or off.
- **U** on an item in your backpack (controller: hold LT and press Y) tells it to leave that item from now on, or to take it again.
- **Leaves quest objects and unique finds to you**, unless you say otherwise. World chests: all of them, only those your character can see, or only those outside the Hollow Halls.

[Nexus Mods page](https://www.nexusmods.com/enshrouded/mods/564) · [Download](https://github.com/Greeneye0/greeneyes-autoloot-enshrouded/releases/latest) · [Full guide](dist/README.txt)

## Install

One ZIP for everything. Whatever runs the world does the looting, so the mod has to be there. Each player should install it in their own game too: it adds the settings window (Shift+L), the radius ring and marking items with U, and makes Auto Loot wait while a window is open. Without it, the chat command `/loot` changes your settings.

| How you play | Where it has to be | Also in your own game? |
| --- | --- | --- |
| Alone, or friends join you | your game | it is there already |
| You join a friend's world | your friend's game | yes, for the settings window |
| You play on a dedicated server | the server | yes, for the settings window |

**By hand (Windows)**: close the game and copy `dbgcore.dll` and the `greeneye` folder next to `enshrouded.exe`.

**With Kiln**: close the game, choose **Add Mod** in your Kiln profile and pick the ZIP without extracting it. Leave the Greeneye entry on, since it runs the mod.

**Dedicated server**: stop it and copy `dbgcore.dll` and the `greeneye` folder next to `enshrouded_server.exe`.

**Linux (Steam Deck, Proton, Wine)**: see `LINUX.txt` in the ZIP. Not tested with this mod yet.

## Building

Needs the Visual Studio 2022 Build Tools (x64). Python 3 is only for the tools.

```
build.bat              -> bin\loader\auto-loot.dll and mod.json
build-dev.bat          -> bin-dev\loader\...: test commands included, never ship it
tests\run.bat          -> the offline tests (crops, lists, limits, salvage rules, window layout, language)
kiln\build.ps1         -> the optional Kiln settings page (needs the .NET SDK and Kiln)
```

`tools\package.py` packs the release ZIP with tools shared by all my mods, which are not in this repo.

The mod runs in the [Greeneye Loader](https://github.com/Greeneye0/greeneye-loader-enshrouded): `greeneye\auto-loot\auto-loot.dll` with its `mod.json`.

## How it works

- `arealoot.cpp`: the looting, on whatever runs the world. It works inside the game's own pickup system and goes through the game's own actions, so loot, plants and chests behave as if the player had pressed E.
- `lists.cpp`, `filters.h`: each player's settings, item list and limits (`autoloot-items.txt`). `stock.cpp` counts the storage in all bases. `left_rule.h`: who has been told about which limit, and when to say it again (`autoloot-told.txt`, so that "only once" holds after a restart).
- Chests in sight: `InSight` in `arealoot.cpp` asks the game's own ray, the one its loot system casts to every loose item, from the character's eyes to the chest.
- `break_rule.h`, `breakables.h`: which objects may be smashed, and what they give.
- `crop_rule.h`, `growth_data.h`: when a plant is ripe, and what it gives. `similar_rule.h`: harvesting what is like a plant the player harvested by hand in a base. `salvage.cpp`, `salvage_rule.h`: gear into runes.
- `taming_rule.h`: what counts as taming bait, and how long a taming lasts: from bait in the hand until no thrown bait and no animal petted halfway is around. Auto loot rests meanwhile, and leaves thrown bait for the animals.
- `window.cpp`, `panel.cpp`, `picker.cpp`: the settings window and the item page, drawn with the game's own interface. `nativeflame.h`: the ring on the ground.
- `keep_marks.h`: what the player marked with K in Quick Deposit, read by their own game and told to the host, which never salvages it.
- `marks.cpp`: the sign on items in the backpack, its key and the key's hint. `finds.h`: the chests and pickups with something found nowhere else.
- `why.cpp`, `why_rule.h`: in the loot window, why an item was left. The player's game asks, whatever runs the world answers.
- `lang.cpp`: the words, in 15 languages: the one the game shows its own text in (`game_language.h`), or `language=` under `[window]` in `autoloot.ini`. `kiln_items.cpp` and `kiln/Companion.cs`: the Kiln page.
- `layout_table.cpp`, `layout_core.h`: where things are in the game. Almost all of it is found in the game's code at start instead of being a fixed number. What can't be found switches off only the part that needs it, and `autoloot.log` says so.

## Thanks

- **Lomack**, for helping test.
- **FWSWBN** and **hynotes**, for the idea to smash barrels and furniture.
- **cw**, for the plant list of [Auto Loot Plus](https://www.nexusmods.com/enshrouded/mods/170) (MIT License, see [third_party/auto-loot-plus](third_party/auto-loot-plus)).

## License

MIT, see [LICENSE](LICENSE). Made with the help of AI (Claude by Anthropic); the banner art is AI-generated. Enshrouded and its assets belong to Keen Games.
