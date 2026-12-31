GREENEYE'S AUTOLOOT  -  Enshrouded mod, version 1.5.2
================================================================================

Picks up loot around you on its own: loose drops, the loot on enemy corpses and, if you want,
wild plants and ripe crops. You choose which items it takes and how many of each.
Shift+L opens the settings. On a controller, hold LB and press B.


INSTALL: FIND YOUR CASE
-----------------------
There is one ZIP for everything. What differs is where it goes. Whatever runs the world does the
looting, so the mod has to be there. Each player should install it in their own game too, to set
it up their way.

    How you play                     Where it has to be      Also in your own game?
    A. Alone, or friends join you    your game               (it is there already)
    B. You join a friend's world     your friend's game      yes, for the settings window
    C. You play on a server          the server              yes, for the settings window
In your own game it adds the Shift+L window, the radius ring and marking items with U, and it
makes Auto Loot wait while you have a window open. Without it you still get the loot, and the
chat command /loot changes your settings.


A. YOUR OWN GAME (you play alone, or friends join your world)
   1. Close Enshrouded.
   2. Open the game folder: in Steam, right-click Enshrouded > Manage > Browse local files.
   3. Copy dbgcore.dll and the greeneye folder from the ZIP into it, next to enshrouded.exe.
   4. Start the game, load your world and press Shift+L.

   With Kiln, do not copy anything:
   1. Close Enshrouded. In Kiln, choose your profile, then Add Mod, and pick the ZIP as it is.
   2. Leave the Greeneye entry on, since it runs the mod. The entry "Greeneye's Autoloot" adds
      the settings page in Kiln; turn off only that one if you do not want the page.
   3. Start the game with Kiln.
   Coming from the normal install? Leave the greeneye folder where it is, so your settings stay.

B. YOU JOIN A FRIEND'S WORLD
   1. Your friend, who hosts the world, installs it as in A.
   2. Install it in your game as in A too, for the settings window.
   Only in your own game, it does nothing in your friend's world.

C. A DEDICATED SERVER
   On the server:
   1. Stop the server.
   2. Copy dbgcore.dll and the greeneye folder next to enshrouded_server.exe. The kiln folder is
      not needed there.
   3. Start the server.
   Each player: install it in your own game as in A too, for the settings window.

LINUX (Steam Deck, Proton, Wine; not tested with this mod yet)
   1. Copy the files as in A or C.
   2. Rename dbgcore.dll to dinput8.dll. Wine never loads the name dbgcore.dll.
   3. In Steam, right-click Enshrouded > Properties > Launch Options and enter
          WINEDLLOVERRIDES="dinput8=n,b" %command%
   LINUX.txt in the ZIP has the full guide: Lutris, plain Wine, dedicated servers, and what to
   do when another mod already uses dinput8.dll.

IS IT RUNNING?
   Press Shift+L in the game, or type /loot in the chat. An answer means the world has it.


SETTINGS (Shift+L)
------------------
All of them are your own. Other players on the server have theirs, and nobody needs to be an
admin. Point at a setting and the right side says what it does, how it is set and its default.
- Auto Loot: Off, On or While Taming Too. Alt+L (controller: LB + right stick click) switches it
  without opening the window. With On, it rests while you tame an animal: from taking taming bait
  in hand until the animal is tamed or you walk away. It leaves the bait you threw, and picks up
  nothing else meanwhile either. While Taming Too goes on looting.
- Radius: 1 to 50 m. While you change it the window gets out of the way, so you can see the
  ring around you. Loose loot needs a clear line of sight. Corpses, plants and chests do not: a
  large radius reaches through walls, into rooms you have not been in.
- Loose Loot: items lying on the ground.
- Corpses: searches defeated enemies as pressing E does, special items included.
- World Chests: opens chests in the world: all, or only those in sight, or only those outside the
  Hollow Halls. Off at first. See CHESTS below.
- Smash Objects: breaks barrels, crates, jars and furniture. Off at first. See SMASHING below.
- Harvestables: wild plants and crops. Off at first. A crop is only taken at its last growing
  stage; young ones stay in the ground. Planted fruit trees (hazelnut, coffee, date, coconut,
  banana) are picked again whenever they carry fruit. Dried-up plants are torn out for plant
  fiber. What needs a tool, such as trees, aloe or cabbage, is left standing.
  A wasp nest is broken open if you want its honey or its wax, and what you want of it goes
  into your bag. No clear line of sight needed.
- Quest Finds: off at first. Objects a quest asks for, collectibles, and chests with
  something you find nowhere else are left for you to take by hand. Some quests are only offered
  while you have not found their object yet, such as the merchant's three Lunar New Year plants.
  Stand at a chest that stays shut for this reason, and a message tells you so.
  Turn it on and Harvestables and World Chests take those too.
- Bosses and Elites: turn it off to open their loot by hand.
- Inside Bases: three choices. Off leaves everything inside building zones alone, also when you
  stand outside and your radius reaches in. Harvest Similar leaves it alone too, until you
  harvest a plant there by hand: then all ripe ones of the same kind within your radius are
  harvested as well. Pick one corn, and the corn around you comes along, but not the flax beside
  it. This works with Harvestables off, and your item list and limits apply. Young plants stay
  in the ground. The same goes for tame animals: collect milk from one goat, and the other goats
  within your radius that have milk to give follow. It works for eggs, wool, feathers, bristles
  and scales too. The game lets you collect from an animal only within 32 meters, so with a larger
  radius the ones farther away stay as they are. On works as everywhere else.
- Salvage Gear, Highest Rarity, Highest Level: see SALVAGING below.
- Items and Limits: see below.


ITEMS AND LIMITS
----------------
Shift+L > Items and Limits opens your list. What stands at the top is always in force, whichever
tab is open: what your list means, the lowest gear level, and your limit for every item. Simple
and Advanced below it are two views of the same rules, so what you change on one counts on the
other. Back to Settings leaves both.
What to pick up has two choices:
- Everything except your list: Auto Loot never picks up what is on it. This is the default.
- Only your list: Auto Loot picks up nothing else.
These are two lists. Changing over keeps the other one, so you can go back to it any time.
Lowest gear level: armor, shields, rings and weapons below it are left where they are. Gear that
your salvage settings would turn into runes is picked up all the same, and salvaged. So with a
lowest gear level of 25 and salvaging up to level 20, a level 10 sword becomes runes, a level 22
sword stays there and a level 30 sword is yours.
Your limit for every item: Auto Loot stops picking an item up once you have that many, counting
your backpack and the storage in ALL bases. It is 1000 at first. Runes and other currency have no
limit unless you give one of them its own.

Simple: find an item on the right, by scrolling or typing, and click it to add it. Click it on
the left to remove it. Typing the name of a category, such as bait, offers all of it. Below your
list you see what is at its limit, such as Metal Scraps 1295 / 1000: it is not autolooted until you
have less, or until you click No limit. Items with a limit of their own come last.

Advanced:
- Your list, on the right, shows only the items you have set something for. Type to search
  every item in the game, and set the ones you want.
- Categories, on the left: Add puts a whole category on the list, such as armor, shields,
  rings, weapons, bait, food or seedlings. Click its name to see its usual loot.
- At the limit, above the categories, shows everything you have enough of.
- Pick up or Skip: click to change it, for one item or everything shown. An item's own setting
  counts before its category's. At the limit means: wanted, but you have enough of it.
- Limit: another limit for a single item.
When you stand at loot that stays because of a limit, a message at the right of the screen says so:
"You have 1544 · Limit 1000". Message when a limit is reached, on the same page, says how often:
- Every 10 Minutes: each item once in ten minutes.
- Once per Session: each item once, until you leave the world. This is how it is at first.
- Only Once: each item once, and not again the next time you play.
- Never: no such messages.
With Once per Session and Only Once, an item is announced again once you are a tenth below its
limit, so at a limit of 1000 once you have 900 or less. A changed limit counts as new too.
Another message tells you when "Only your list" is on while your list is empty, since nothing is
picked up then.
What Auto Loot does not pick up stays where it is. Press E and you get it as usual.
When you open a corpse or a chest by hand, the item details on the right say why Auto Loot left the
item you point at: your limit and how many you have, your list, its category, your lowest gear
level, a setting that is off, or that it is outside your radius.
On a controller: up and down go through a page, left and right change the column or a value,
A adds or removes, LB and RB go through the categories, and Y changes the tab.

From your backpack: point at an item in your backpack or in an open chest and press U
(controller: hold LT and press Y). Auto Loot leaves that item from then on, and a small "no" sign
marks it. Press U again and it is picked up again. This is the same list as above. With "Only your
list" on, U puts the item on that list, and a check mark shows what is on it. The key is shown
on the item's card, and among the others at the bottom of the backpack if there is room.


CHESTS
------
With World Chests on, Auto Loot opens the chests in the world within your radius, and takes what
your list, your gear level and your limits allow. The rest stays inside. If nothing in it is for
you, it stays as it is. With Only your list and nothing on that list, no chest is opened.
Trapped chests are opened too, and that sets off the trap: spikes, enemies or a closing door, also
when you are still some steps away.
A chest that needs a lockpick is opened if you carry the right one, and that uses it up, as opening
it by hand does. Without one it stays shut, until you have one. Lockpicks in storage do not count.
World Chests has two choices between Off and On:
- In Sight: only chests your character can see are opened, those in the Hollow Halls too. A chest
  behind a wall or on another floor stays shut until nothing is in between. Which way you look
  makes no difference.
- Not in Halls: chests in the world are opened, and those in the Hollow Halls are left for you.
Chests with a quest object or a unique find stay shut too, unless
Quest Finds is on. A message at the right of the screen tells you when you stand at such a chest.
Never opened: your own storage, chests that need a key, and the sarcophagi in the Hollow Halls that
ask for ectoplasm.
Once you have opened a chest yourself, Auto Loot takes what you want out of it like any other
loot. A chest somebody else opened by hand is left to them.


SMASHING
--------
With Smash Objects on, Auto Loot breaks barrels, crates, jars, sacks, vases and furniture in the
world within your radius, and picks up what falls out: some of the material they are made of, and
in many of them a little loot. Your list and your limits count here too. Something whose material
you don't want, and that holds no loot, stays whole.
Never smashed: anything inside a building zone or within 2 m of one, whoever owns that base, also
when it was abandoned. Nor what a chest, a note or another thing you can use stands on, lights,
crafting stations, doors, or barrels that explode.
Enemies do not hear it, and your weapon does not wear. While your backpack is too full for what
fell out, nothing more is smashed.


SALVAGING
---------
Off at first. Salvaged gear is gone for good.
- On: gear that Auto Loot has just picked up is turned into runes, as the game's own Salvage
  does, if it is not above your Highest Rarity and your Highest Level. Both must fit. It starts
  at Uncommon and level 10. What you already have, craft or pick up yourself stays.
- Backpack Too: the same goes for all other gear in your backpack, a few seconds after it got
  there. That includes what you crafted, picked up, took out of a chest or just took off. What
  stays: what you wear, both rows of your action bar, tools such as pickaxes and axes, what
  your item list skips (mark it with U), and what you marked with K in Quick Deposit. If only
  one of two rings of a kind is marked, the other can go. When it isn't clear which one is
  meant, such as after an upgrade, both stay. It starts ten seconds after you turn it on.
A message at the right of the screen shows each piece that was salvaged, with its rarity and
level. Anything the game does not let you salvage stays.
One-of-a-kind finds are never salvaged, whatever their rarity and level: gear that lies in one
chest only, or that the game's journal tells of, such as the Golden War Hero Axe.
While you have a window open, gear waits and is salvaged once you close it. To keep a piece,
put it on, store it or mark it with U (or K in Quick Deposit) before you close the window.


CHAT COMMANDS
-------------
    /loot                          shows the settings
    /loot help                     lists the commands
    /loot on|off                   Auto Loot on or off
    /loot 10                       radius 10 m
    /loot items on|off             loose loot
    /loot corpses on|off
    /loot chests on|off            chests in the world
    /loot halls on|off             of those, the ones in the Hollow Halls too
    /loot sight on|off             on: of those, only the ones your character can see
    /loot quest on|off             quest objects and unique finds
    /loot smash on|off             barrels, crates, jars and furniture
    /loot harvestables on|off
    /loot bosses on|off
    /loot bases on|off|similar     similar: only what is like a plant you harvest by hand there
    /loot taming on|off            on: rest while you tame an animal
    /loot limit 1000               your limit for every item but currency, or none
    /loot messages always|session|once|never   how often a limit is announced
    /loot gear 20                  lowest gear level to pick up, or any
    /loot salvage on|off
    /loot salvage uncommon 10      highest rarity and level (or: any)
    /loot salvage backpack on|off  all other gear in your backpack too
All of them change your own settings only.


FILES
-----
In greeneye\auto-loot, made by the mod:
- autoloot.ini: what players who have not changed anything start with, and your keys under
  [window]: hotkey, quick_toggle, mark_item and the window's controller buttons.
  enabled = false turns Auto Loot off for everyone.
- autoloot-items.txt: every player's settings, item list, limits and salvage settings (on
  whatever runs the world).
- autoloot-told.txt: which limits have been announced to whom, for Only Once (on whatever runs the
  world).
- autoloot.log: what Auto Loot did, handy for bug reports.


KILN
----
Kiln is optional, and the ZIP is the same with and without it. With Kiln, Auto Loot's settings
and its three keys also show up in Kiln's own settings pages. Your item list, its categories and the
limits of single items are at the end of that page, under Items and Limits. Everything works the
same without it.


GOOD TO KNOW
------------
- Players who may not change the world (a server role without that right) are not given loot by
  Auto Loot.
- Loot is taken within the radius, through walls as well. For chests, In Sight changes that.
- Gathering waits while you are in an action (a grappling-hook swing, for example), so it
  never cuts one short, and catches up the moment it ends.
- Auto Loot also waits while you have a screen open (a crafting station, a chest, the
  inventory, the map or a menu), and catches up once you are back in the world. On a
  server or in a friend's world this needs Auto Loot in your game too.
- dbgcore.dll is the Greeneye Loader: it loads the mods in the greeneye folder. It forwards
  everything else to Windows' own dbgcore.dll.
- Which plants count as wild comes from the template list of Auto Loot Plus by cw (MIT License,
  see THIRD-PARTY-LICENSES.txt).


UNINSTALL
---------
Delete dbgcore.dll and the greeneye folder (or just greeneye\auto-loot if other Greeneye
mods are installed).


THANKS
------
- Lomack, for helping test.
- cw, for the wild plant list of Auto Loot Plus.
- FWSWBN and hynotes, for the idea to smash barrels and furniture.
- hynotes, for the ideas to salvage what is already in the backpack and to rest while taming.
- ZZIIIPP, for asking for a way to turn off the messages about limits.
- JoteRuso, for the idea to harvest the rest of a crop after the first one by hand, and to do the
  same with animals.
- sneh0nja, for reporting loot that stayed behind on corpses, and the idea to open only chests in
  sight.
- AM1908, for the quest that auto looting could break, and the ideas for chests.
- hshemaleh, for reporting that the language set in the game was ignored.
- The players who wrote what they would like an auto loot mod to do.


CHANGES
-------
1.5.2
- New: Auto Loot picks up nothing while you tame an animal: from taking taming bait in hand until
  the animal is tamed or you walk away. Before, it even took the bait from under the animal. To
  keep looting while you tame, set Auto Loot to While Taming Too. Suggested by hynotes.
- New: World Chests has the choice In Sight. It opens only chests your character can see, none
  behind a wall or on another floor. Suggested by AM1908 and sneh0nja.
- New: choose how often you are told that an item is at its limit: Every 10 Minutes, Once per
  Session, Only Once or Never. It is in Items and Limits. It starts as Once per Session; before,
  it was every 10 minutes. Asked for by ZZIIIPP.
- Kiln: the launcher tells you when a new version is out.
- Fixed: in Thai, one line of the settings text ran past its box.
- On a server, the three new settings need 1.5.2 there.

1.5.1
- New: Harvest Similar works with tame animals too. Collect milk, eggs or wool from one in your
  base by hand, and the others that give the same follow. Suggested by JoteRuso.
- Fixed: loot could stay behind on corpses. When the first items on one were at their limit or on
  your list, the rest was never looked at. Reported by sneh0nja.
- Fixed: with plants that stay and grow back after the harvest, Harvest Similar took only the one
  you harvested yourself. Now the other ripe ones of its kind follow there too. In the normal
  game, planted hazelnut, coffee, date, coconut and banana are such plants. Reported by JoteRuso.
- On a server, all of this needs 1.5.1 there.

1.5.0
- New: Inside Bases has a third choice, Harvest Similar. Harvest one plant in your base by hand,
  and all ripe ones of the same kind within your radius are harvested too. Everything else in
  your base stays as it is. Suggested by JoteRuso.
- New: Salvage Gear has a third choice, Backpack Too. It also salvages the other gear in your
  backpack that fits your salvage limits. What you wear, what is on your action bars, and what
  you marked with U, or with K in Quick Deposit, stays. Suggested by hynotes.
- New: open a corpse or a chest, and the item details say why Auto Loot left an item, such as
  your limit, your list or a setting that is off.
- Fixed: the window now follows the language set in the game. Before, it could show the language
  set in Steam. Thanks to a report by hshemaleh.
- Fixed: with Kiln, a setting you change in the Kiln launcher while the game is closed now
  reaches the mod. Before, it went back to the old one. Reported by JoteRuso.
- Fixed: a possible crash after opening the menus of several of my mods.
- On a server, Harvest Similar, Backpack Too and the reasons need 1.5.0 there.

1.4.2
- Fixed: with the game's own "Auto-collect loose loot" option on, loose items close to you were
  picked up even if your list leaves them or their limit was reached. Your list and your limits
  now hold for that option too, also while a window is open. Reported by Felup.
- With Loose Loot off, that option still picks up everything next to you, as in the game.
- Holding E still picks up all loose loot next to you, and now also works when nothing but items
  your list leaves is around.
- Kiln: the Enable/Disable button is gone from the pause menu. The switch is on the mod's page in
  Kiln's settings.
- On a server this needs 1.4.2 there.

1.4.1
- Fixed: looted gear could be left out of salvaging for good when you opened a window, such as
  your backpack or the map, soon after picking it up. It now waits, and is salvaged once you
  close the window. Reported by hynotes.
- While gear waits you can still keep a piece: put it on, store it, or mark it with U.
- Fixed: gear from smashed barrels and crates was not salvaged with Loose Loot off.
- The log now says why a new piece of gear was not salvaged.
- On a server this needs 1.4.1 there.

1.4.0
- New: mark items in your backpack. Point at one and press U (controller: hold LT and press Y),
  and Auto Loot leaves that item from then on. Marked items show a small sign; press U again to
  undo. It works in open chests too, and you can set your own key and button.
- New: Quest Finds. Objects a quest asks for, collectibles and one-of-a-kind finds are now left
  for you, also in chests: taking a quest's object too early can cost you the quest. Switch it on
  if you want them picked up as before. Reported by AM1908.
- When a chest stays shut because of Quest Finds, a message tells you so as you stand at it.
- One-of-a-kind finds are never salvaged, whatever your salvage settings. Suggested by AM1908.
- New: World Chests has a third choice, Not in Halls, which leaves the chests in the Hollow Halls
  to you. Suggested by AM1908.
- The settings window now says what each choice does, Off, On or Not in Halls, and marks the one
  you picked.
- On a server, Quest Finds, Not in Halls and the protection from salvaging need 1.4.0 there.

1.3.0
- New: Smash Objects breaks barrels, crates, jars, sacks and furniture within your radius and
  picks up what falls out, if your list and your limits want it. Nothing in or right next to a
  base is ever touched, abandoned bases included. Off at first. Suggested by FWSWBN and
  hynotes.
- Kiln: drag the limit slider all the way to the left for no limit. Reported by FWSWBN.
- The messages in the settings window now appear on the right, beside the settings.

1.2.0, the first public release (1.1 and earlier were test versions)
- New name: Greeneye's Autoloot (it was Auto Loot). Your settings stay as they are.
- New: every setting is each player's own. Admins do not have to allow or set anything; what
  the server's autoloot.ini says is what new players start with.
- New: Items and Limits. Add the items you do not want to a list, or have Auto Loot pick up
  only what is on it. Whole categories can be added too, such as armor, weapons or bait.
- New: a lowest gear level. Lower gear is left, or picked up and salvaged if your salvage
  settings allow it.
- New: World Chests opens chests within your radius and takes only what you want from them. Off
  at first.
- New: limits. Auto Loot stops at 1000 of an item, counting your backpack and the storage in
  all bases. Change it for everything or for single items. Runes and other currency have no
  limit.
- New: a message tells you when loot stays because you are at its limit, or because "Only your
  list" is on and your list is empty.
- New: Salvage Gear turns looted gear into runes, up to a rarity and a level you choose, and
  shows you each piece it salvaged.
- New: switches for bosses and elites, and for looting inside bases.
- New: Alt+L (controller: LB + right stick click) turns Auto Loot on or off for you.
- New: a settings window in the game's own style, in all 15 languages of the game. It explains
  each setting beside it, and makes room for the ring while you change the radius.
- New: one ZIP works by itself, with Kiln and on dedicated servers. Kiln gets a settings page with
  your item list on it.
- Made to survive game updates: the mod finds its place in the game's code by itself, and switches
  off only what it can no longer find.
- The ring around you follows the ground again.
- Crops are only gathered when fully grown, read from their growing stage.
- The item list and the limits count for the fruit of planted trees too.
- All dried-up plants are gathered for plant fiber, not just corn.
- An item you skip no longer keeps the rest of a corpse from being taken.
- With a full backpack, Auto Loot stops retrying the same item over and over.

1.1.3
- Using a crafting station near farm animals, crops or a corpse could close its screen and
  leave the HUD hidden until you pressed Esc: Auto Loot gathered something for you in the
  middle of it. It now waits until you close the screen. Update the server and your game.

1.1.2
- A loose item left lying within reach with its Loot prompt showing, such as a drop under a
  bench, is now taken after a second. Up to 3.5 m, so items in other rooms stay put.
- Corpse looting no longer misses the items a corpse only gets when it is searched, such
  as the Almanac of Plants and Seedlings on the Scavenger Matron and Eternal Ice Bolt I on
  a skeleton mage. Auto Loot used to loot the corpse, which removes it, before they
  appeared. It now searches first, as pressing E does, so a corpse takes about a second
  to empty. A missed item is not used up: the next kill can still give it.
- The settings window now gets an answer from dedicated servers with text chat turned off.
- autoloot.log now lists the corpses and plants Auto Loot goes for and the loose items in
  range, with where they are and, where it can read them, the item ids they hold.
- Updated for the 3 November 2026 game patch (game build 1285601).

1.1.1
- Works alongside the XHL mods: with Auto Loot installed, their F10 settings menu was
  missing. The settings window now hooks only its own calls to the game's text field
  function, never the function itself.
