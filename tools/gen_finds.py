# Writes src/finds.h from the installed game's own data: the places whose loot exists only there: a piece of gear, a vanity
# item, a building block, an instrument or a collectible that the scene puts into this one chest or behind this one Collect
# prompt (SceneRandomLootResource.specialItems with a single candidate). Quest objects need no list: the game marks them,
# and the mod reads that mark (arealoot.cpp, QuestMarked). And kUnique, the items themselves, for what is never salvaged.
# Usage: python tools/gen_finds.py src/finds.h   (reads the game's resource files through kfclib)
import re, struct, sys
sys.path.insert(0, r'C:/mods/enshrouded/UnlockMapMarkers/tools/resources')
from kfclib import *

def fnv(s):
    h = 0x811c9dc5
    for c in s.encode():
        h = ((h ^ c) * 0x1000193) & 0xffffffff
    return h

# Handed out in many places, or used up: nothing anybody would want to open a chest for with their own hands.
COMMON = re.compile(r'^_?(Consumable_|Food_|Material_|Prop_|Ammo_|Lockpick_|Key_|Tool_Torch|Icon_|Token_)')

names = {} # item -> the game's name for it (keen::ItemInfo)
DEBUG_NAME = 2080 # where it keeps its debugName
for r in bundles.get(fnv('keen::ItemInfo'), []):
    b = bytes(get_res_guid_and_blob(r)[1])
    rel, n = struct.unpack_from('<iI', b, DEBUG_NAME)
    if n: names[struct.unpack_from('<I', b, 0)[0]] = b[DEBUG_NAME + rel:DEBUG_NAME + rel + n].decode('utf-8', 'replace')

OFFER, LOOT, ACTOR = (fnv('keen::ecs::' + n) for n in ('InteractionOfferRuntime', 'RandomLoot', 'Actor'))
templates = {}
for r in bundles.get(0x39768775, []): # keen::ecs::TemplateResource
    g, blob = get_res_guid_and_blob(r)
    b = bytes(blob)
    rel, n = struct.unpack_from('<iI', b, 0)
    name = b[rel:rel + n].decode('utf-8', 'replace') if n else ''
    rel, n = struct.unpack_from('<iI', b, 0x10)
    templates[bytes(g)] = name, {struct.unpack_from('<I', b, 0x10 + rel + i * 12)[0] for i in range(n)}

# The journal (keen::DevJournalRegistryResource) tells of every weapon, piece of armor, ring and shield with a story of its own,
# and of none that is just gear, although the scene puts a few of those into one fixed place too (rags, a plain ring).
JOURNAL = b''.join(bytes(get_res_guid_and_blob(r)[1]) for r in bundles.get(0x3b294073, []))
JOURNAL = set(struct.unpack_from('<%dI' % (len(JOURNAL) // 4), JOURNAL))
GEAR = re.compile(r'^(Weapon|Armor|Ring|Shield)_')
def common(item):
    name = names.get(item, 'Icon_')
    return bool(COMMON.match(name)) or bool(GEAR.match(name)) and item not in JOURNAL

# Every placed thing that has a loot node of its own (SceneLootNodeId), by that node's number.
NODE = fnv('keen::ecs::SceneLootNodeId')
placed = {}
for r in bundles.get(0x6d579599, []): # keen::SceneResource's chunks of entities
    b = bytes(get_res_guid_and_blob(r)[1])
    def array(o):
        rel, n = struct.unpack_from('<iI', b, o)
        return o + rel, n
    (ta, tc), (ea, ec), (na, nn), (ca, cn), (ia, ic) = (array(o) for o in (0, 0x18, 0x34, 0x34 + 8, 0x34 + 80))
    for j in range(min(ec, nn)):
        w = struct.unpack_from('<10H', b, ea + j * 20)
        if w[0] >= tc: continue
        start = struct.unpack_from('<HH', b, na + j * 4)[1]
        if start + 1 >= ic or ia + start >= len(b): continue
        for k in range(b[ia + start]):
            p = ia + start + 1 + 2 * k
            if p + 2 > len(b): break
            f = struct.unpack_from('<H', b, p)[0]
            if f >= cn: break
            o = ca + f * 12
            kind, at, size = struct.unpack_from('<IIi', b, o)
            if kind == NODE and size >= 4 and o + 8 + at <= len(b):
                node = struct.unpack_from('<I', b, o + 4 + at)[0]
                placed.setdefault(node, []).append((b[ta + w[0] * 16:ta + w[0] * 16 + 16], (w[2] + w[1] / 65536, w[4] + w[3] / 65536, w[6] + w[5] / 65536)))

rows, left = {}, 0
unique = {i for i, n in names.items() if GEAR.match(n) and i in JOURNAL}
for r in bundles.get(0x3118478f, []): # keen::SceneRandomLootResource
    b = bytes(get_res_guid_and_blob(r)[1])
    rel, n = struct.unpack_from('<iI', b, 8)
    for i in range(n):
        o = 8 + rel + i * 64
        item = struct.unpack_from('<I', b, o + 4)[0]
        rel2, k = struct.unpack_from('<iI', b, o + 12)
        if k != 1: continue # it turns up in one of several places
        node = struct.unpack_from('<I', b, o + 12 + rel2)[0]
        if not common(item): unique.add(item)
        lo, hi = struct.unpack_from('<3f', b, o + 32), struct.unpack_from('<3f', b, o + 48) # where the scene says it is
        for guid, at in placed.get(node, []):
            if any(at[a] < lo[a] - 1 or at[a] > hi[a] + 1 for a in range(3)): continue
            name, parts = templates.get(guid, ('', set()))
            if OFFER not in parts or LOOT not in parts or ACTOR in parts or name.startswith('QUEST_'): continue # nothing auto loot opens
            if not node or common(item):
                left += 1
                continue
            rows.setdefault(node, (names[item], name, at))
            break
assert 100 < len(rows) < 1000 and 100 < len(unique) < 1000, (len(rows), len(unique))
with open(sys.argv[1], 'w', encoding='utf-8', newline='\n') as out:
    out.write('#pragma once\n// Generated by tools/gen_finds.py from the game\'s own data. Do not edit.\n'
              '// The loot nodes (keen::ecs::SceneLootNodeId) that hold something found nowhere else: gear, vanity items, building blocks,\n'
              '// instruments, collectibles. Sorted, for a binary search.\n'
              '#include <cstdint>\n\ninline constexpr uint32_t kFinds[] = {\n')
    for node, (item, name, at) in sorted(rows.items()):
        out.write('    0x%08xu, // %s in %s at %d %d %d\n' % (node, item, name, *map(round, at)))
    out.write('};\n\n// The items there is only one of: those finds, and all gear the game\'s journal tells of. Sorted too.\ninline constexpr uint32_t kUnique[] = {\n')
    for item in sorted(unique):
        out.write('    %du, // %s\n' % (item, names[item]))
    out.write('};\n')
print(len(rows), 'finds;', left, 'left out as common;', len(unique), 'unique items')
