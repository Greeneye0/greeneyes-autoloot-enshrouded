# Writes src/breakables.h from the installed game's own data: the barrels, crates, pots and furniture that give something
# when they are broken, and what. Only what is on this list is ever broken, so whatever a game update adds is left alone.
# What an object gives is the game's rule (its system "destructible", FUN_1403b8a20): 1, 2 or 3 pieces of its material by the
# box around its collider (over 0.5, 1 and 4 cubic meters), and random loot if it has RandomLootOnDestroy.
# Usage: python tools/gen_breakables.py src/breakables.h   (reads the game's resource files through kfclib)
import collections, re, struct, sys
sys.path.insert(0, r'C:/mods/enshrouded/UnlockMapMarkers/tools/resources')
from kfclib import *

def fnv(s):
    h = 0x811c9dc5
    for c in s.encode():
        h = ((h ^ c) * 0x1000193) & 0xffffffff
    return h

def part(n): return fnv('keen::ecs::' + n)
DESTRUCTIBLE, OFFER, MATERIAL, COLLIDER, ON_DESTROY = (part(n) for n in ('Destructible', 'InteractionOfferRuntime', 'CollisionFeedbackMaterialComponent', 'ColliderResourceComponent', 'OnDestroy'))
RANDOM = part('RandomLootOnDestroy'), part('RandomLootContainer'), part('RandomLoot')
# Never: it fights, explodes, is wired to something, holds something, or is a tree or a rock.
NEVER = {part(n): n for n in ('Actor', 'Faction', 'Level', 'Health', 'SpawnEntityOnDestroy', 'SpawnFuelOnDestroy', 'LogicGraphNodeComponent', 'InteractionToggle',
                              'ToggleOnHit', 'DefaultInventory', 'MiningNode', 'DamageSusceptibility', 'DisableDestructible', 'KnowledgeTrigger',
                              'ServerToggleState', 'TriggerShape', 'FuelSetup', 'InventorySetup', 'UsedItem')}
W, E = r'(?<![a-z])', r'(?![a-z])' # a whole word: Pot, not Potato
YES = re.compile('|'.join(['barrel', 'crate', 'vase', W + 'vat' + E, W + 'urns?' + E, W + 'jar' + E, W + 'jug', 'basket', W + 'sack', W + 'bag' + E, W + 'box' + E, 'fishbox',
                           W + 'pot' + E, 'pottery', 'bundle', 'bucket', 'bottle', 'furniture', 'table', 'chair', 'bench', 'stool', 'shelf', 'shelves', 'sideboard',
                           'cupboard', W + 'bed' + E, 'desk', 'marketstand', 'wardrobe', 'cabinet', W + 'rack' + E, 'dresser', 'sofa']), re.I)
# Part of a building, a way to get somewhere, a light, something with a purpose of its own, or the game's own leftovers.
NO = re.compile('door|gate|ladder|stair|bridge|platform|boardwalk|scaffold|crane|rail|lantern|light|brazier|torch|candle|chandelier|lamp|beacon|hearth|fire|oven|altar|trophy|'
                'collect|placement|trigger|sign|logic|secret|statue|hook|ballista|balista|catapult|bomb|explosive|fog_barrel|flowerpot|teleport|workbench|station|anvil|instrument|'
                'carpet|painting|tarpaulin|_npc_|astronomy|spawn|deprecated|donot|dummy|test|^_', re.I)
# A collider's shape: 80 bytes of ColliderData, then a box's half sizes, a ball's radius, or a radius and a height.
BOX, BALL, CAPSULE, CYLINDER = (part(n + 'ColliderData') for n in ('Box', 'Sphere', 'Capsule', 'Cylinder'))

T = {}
for r in bundles.get(0x39768775, []):
    g, blob = get_res_guid_and_blob(r)
    b = bytes(blob)
    rel, n = struct.unpack_from('<iI', b, 0)
    name = b[rel:rel + n].decode('utf-8', 'replace') if n else ''
    comps = {}
    rel, n = struct.unpack_from('<iI', b, 0x10)
    for i in range(n):
        o = 0x10 + rel + i * 12
        th, a, sz = struct.unpack_from('<IIi', b, o)
        comps[th] = o + 4 + a
    T[bytes(g)] = (name, comps, b)

def measure(c, b): # the box around all its boxes, and what they are made of; None: a shape this doesn't measure
    if COLLIDER not in c: return None
    rel, n = struct.unpack_from('<iI', b, c[COLLIDER])
    lo, hi = [1e9] * 3, [-1e9] * 3
    for i in range(n):
        at = c[COLLIDER] + rel + i * 56
        rel2, k = struct.unpack_from('<iI', b, at)
        for j in range(k):
            e = at + rel2 + j * 12
            shape, off, size = struct.unpack_from('<III', b, e)
            if size != {BOX: 96, BALL: 88, CAPSULE: 92, CYLINDER: 92}.get(shape): return None
            d = e + 4 + off
            ox, oy, oz, qx, qy, qz, qw = struct.unpack_from('<7f', b, d + 8)
            hx, hy, hz = struct.unpack_from('<3f', b, d + 80)
            up = 0
            if shape == BALL: hy = hz = hx
            elif shape != BOX: # its length goes up from the offset (or down); a capsule has half a ball at both ends
                hy, hz, up = abs(hy) / 2 + (hx if shape == CAPSULE else 0), hx, hy / 2
            m = ((1 - 2 * (qy * qy + qz * qz), 2 * (qx * qy - qz * qw), 2 * (qx * qz + qy * qw)),
                 (2 * (qx * qy + qz * qw), 1 - 2 * (qx * qx + qz * qz), 2 * (qy * qz - qx * qw)),
                 (2 * (qx * qz - qy * qw), 2 * (qy * qz + qx * qw), 1 - 2 * (qx * qx + qy * qy)))
            for a, o in enumerate((ox, oy, oz)):
                o += m[a][1] * up
                h = abs(m[a][0]) * hx + abs(m[a][1]) * hy + abs(m[a][2]) * hz
                lo[a], hi[a] = min(lo[a], o - h), max(hi[a], o + h)
    return (lo, hi) if hi[0] > lo[0] else None

rows, why = [], collections.Counter()
for g, (name, c, b) in T.items():
    if DESTRUCTIBLE not in c or OFFER in c or ON_DESTROY not in c or not re.match('Props?_', name) or not YES.search(name): continue
    stop = NO.search(name)
    if stop or any(h in c for h in NEVER):
        why[stop.group().lower() if stop else next(n for h, n in NEVER.items() if h in c)] += 1
        continue
    item = struct.unpack_from('<I', b, c[MATERIAL] + 16)[0] if MATERIAL in c else 0
    size = measure(c, b)
    if not size or MATERIAL not in c:
        why['shape not measured'] += 1
        continue
    v = (size[1][0] - size[0][0]) * (size[1][1] - size[0][1]) * (size[1][2] - size[0][2])
    pieces = 0 if not item or v <= 0.5 else 1 if v <= 1 else 2 if v <= 4 else 3
    luck = all(h in c for h in RANDOM)
    if not pieces and not luck:
        why['gives nothing'] += 1
        continue
    rows.append((g, item if pieces else 0, luck, name, pieces, struct.unpack_from('<I', b, c[MATERIAL] + 40)[0], size))
rows.sort()
assert 200 < len(rows) < 2000, len(rows)
with open(sys.argv[1], 'w', encoding='utf-8', newline='\n') as out:
    out.write('#pragma once\n// Generated by tools/gen_breakables.py from the game\'s own data. Do not edit.\n'
              '// Barrels, crates, pots and furniture that give something when they are broken: the template\'s GUID as it sits in memory,\n'
              '// sorted, for a binary search; the material it falls into (0: too small for any); what it sounds like when it breaks;\n'
              '// whether it can hold random loot; and the box around it, in centimeters from where it stands.\n'
              '#include <cstdint>\n\nstruct Breakable {\n    uint8_t guid[16];\n    uint32_t material, sound;\n    bool luck;\n    int16_t lo[3], hi[3];\n};\n\ninline constexpr Breakable kBreakables[] = {\n')
    for g, item, luck, name, pieces, sound, (lo, hi) in rows:
        box = '{%s}, {%s}' % tuple(', '.join(str(round(x * 100)) for x in e) for e in (lo, hi))
        out.write('    {{%s}, %du, 0x%08xu, %s, %s}, // %s%s\n' % (', '.join('0x%02x' % x for x in g), item, sound, 'true' if luck else 'false', box, name, ' x%d' % pieces if pieces else ''))
    out.write('};\n')
print(len(rows), 'kinds,', sum(r[2] for r in rows), 'with random loot,', sum(bool(r[1]) for r in rows), 'with material; left out:', dict(why.most_common(40)))
