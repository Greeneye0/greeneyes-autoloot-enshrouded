# Writes src/growth_data.h from the installed game's own data: for every template that can be gathered by hand, which
# growth stage of a plant it is (early / last) and which items it gives. The mod reads a plant's stage live; this table
# is for a plant whose live stage can't be read, and the only place the yields come from.
# Usage: python tools/gen_growth_data.py src/growth_data.h tests/crops_data.h   (reads the game's resource files through kfclib)
import struct, sys
sys.path.insert(0, r'C:/mods/enshrouded/UnlockMapMarkers/tools/resources')
from kfclib import *

def fnv(s):
    h = 0x811c9dc5
    for c in s.encode():
        h = ((h ^ c) * 0x1000193) & 0xffffffff
    return h

UPGRADE, GROWTH, OFFER, DEFAULT, REFILL, TOGGLE, SPAWN, IMPACT = (fnv('keen::ecs::' + n) for n in ('Upgrade', 'Growth', 'InteractionOfferRuntime', 'DefaultInventory', 'InteractionLootRefill', 'InteractionToggle', 'SpawnEntityOnDestroy', 'Impact'))
PICKUP = 0x334f689a # the item of a loose piece
HARVEST, PICK, COLLECT, TEAR_OUT, REPOT = 0x5e09f8d2, 0x02e92eeb, 0x9095e8bd, 0x2cbee107, 0x85f7005e # prompts (arealoot.cpp)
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
R = {}
for i in range(resource_keys_cnt):
    k = kfc[resource_keys_off + i * 32:resource_keys_off + i * 32 + 32]
    R.setdefault(k[:16], []).append(i)

def guid_id(g):  # items and texts go by the FNV-1a hash of their GUID
    h = 0x811c9dc5
    for c in g:
        h = ((h ^ c) * 0x1000193) & 0xffffffff
    return h

def refill(g):  # a planted fruit tree: (its prompt once it carries fruit, the fruit)
    name, c, b = T[g]
    rel, n = struct.unpack_from('<iI', b, c[REFILL] + 40)
    at = c[REFILL] + 40 + rel
    return guid_id(b[c[REFILL] + 8:c[REFILL] + 24]), [guid_id(b[at + i * 24:at + i * 24 + 16]) for i in range(n)]

def prompt(g):
    name, c, b = T[g]
    default, override = struct.unpack_from('<II', b, c[OFFER] + 16)
    return override or default

plants = {}  # name -> its stages in the game's order
stage = {}  # template -> 2 last stage somewhere, 1 only ever an early one
for g, (name, c, b) in T.items():
    if UPGRADE not in c or GROWTH not in c:
        continue
    o = c[UPGRADE]
    rel, n = struct.unpack_from('<iI', b, o)
    levels = [(struct.unpack_from('<i', b, o + rel + i * 0x68 + 16)[0], b[o + rel + i * 0x68:o + rel + i * 0x68 + 16]) for i in range(n)]
    if not levels:
        continue
    last = max(l for l, _ in levels)
    plants[name] = levels
    for l, e in levels:
        stage[e] = max(stage.get(e, 0), 2 if l == last else 1)

def dropped(g): # what falls out of something that is broken open (a wasp nest): the loose pieces its drop program names
    c, b = T[g][1:]
    helper = b[c[SPAWN]:c[SPAWN] + 16]
    if helper not in T or IMPACT not in T[helper][1]:
        return []
    c, b = T[helper][1:]
    out = []
    for i in R.get(b[c[IMPACT]:c[IMPACT] + 16], []):
        program = bytes(get_res_guid_and_blob(i)[1])
        for piece, (name, parts, blob) in T.items():
            if PICKUP in parts and piece in program:
                item = struct.unpack_from('<I', blob, parts[PICKUP])[0]
                if item not in out:
                    out.append(item)
    return out

def broken(g): # harvested by breaking it open: a switch with nothing in it
    c = T[g][1]
    return TOGGLE in c and SPAWN in c and DEFAULT not in c and prompt(g) in (HARVEST, PICK, COLLECT)

def yields(g):
    name, c, b = T[g]
    out = []
    def group(blob, at, depth=0):
        rel, n = struct.unpack_from('<iI', blob, at + 4)
        for k in range(n):
            item, _, most = struct.unpack_from('<III', blob, at + 4 + rel + k * 0x28 + 16)
            if item and most and item not in out:
                out.append(item)
        rel, n = struct.unpack_from('<iI', blob, at + 12)
        for k in range(n):
            if depth < 3:
                group(blob, at + 12 + rel + k * 0x24, depth + 1)
    if DEFAULT in c:
        for i in R.get(b[c[DEFAULT]:c[DEFAULT] + 16], []):
            try:
                group(bytes(get_res_guid_and_blob(i)[1]), 0)
            except (struct.error, IndexError):
                pass
    if REFILL in c:
        out += [i for i in refill(g)[1] if i not in out]
    if broken(g):
        out += dropped(g)
    return out

rows = []
for g, (name, c, b) in T.items():
    if OFFER not in c or (g not in stage and DEFAULT not in c and REFILL not in c and not broken(g)):
        continue
    y = yields(g)
    if g in stage or y:
        rows.append((g, stage.get(g, 0), y, name))
rows.sort()
pool, first = [], {}
for _, _, y, _ in rows:
    key = tuple(y)
    if key not in first:
        first[key] = len(pool)
        pool.extend(y)
with open(sys.argv[1], 'w', encoding='utf-8', newline='\n') as out:
    out.write('#pragma once\n// Generated by tools/gen_growth_data.py from the game\'s data. Do not edit.\n')
    out.write('// Template GUIDs as they sit in memory, sorted. stage: 0 not a plant\'s growth stage, 1 an early one, 2 the last (ripe) one.\n')
    out.write('#include <cstdint>\n\nstruct GatherTemplate {\n    uint8_t guid[16];\n    uint8_t stage, yields;\n    uint16_t first; // into kGatherYields\n};\n\n')
    out.write('inline constexpr uint32_t kGatherYields[] = {\n')
    for i in range(0, len(pool), 10):
        out.write('    ' + ' '.join('%du,' % v for v in pool[i:i + 10]) + '\n')
    out.write('};\n\ninline constexpr GatherTemplate kGatherTemplates[] = {\n')
    for g, s, y, name in rows:
        out.write('    {{%s}, %d, %d, %d}, // %s\n' % (', '.join('0x%02x' % b for b in g), s, len(y), first[tuple(y)], name))
    out.write('};\n')
print('broken open:', [(name, y) for g, _, y, name in rows if broken(g)])
print(len(rows), 'templates,', len(pool), 'yields;', sum(1 for r in rows if r[1] == 1), 'early stages,', sum(1 for r in rows if r[1] == 2), 'last stages')

# What the ripe rule in arealoot.cpp takes for granted, checked against every plant there is. After a game update, a line
# with "CHECK" here is something to look at.
gathered = {HARVEST, PICK, COLLECT, TEAR_OUT}
byAxe = []
for name, levels in sorted(plants.items()):
    order = [l for l, _ in levels]
    if order != sorted(set(order)):
        print('CHECK', name, 'lists its stages out of order', order)
    ripe = levels[-1][1]
    if any(stage.get(e) == 2 for _, e in levels[:-1]):
        print('CHECK', name, 'has an early stage that is the ripe one of another plant')
    if ripe not in T or OFFER not in T[ripe][1]:
        byAxe.append(name)
    elif (refill(ripe)[0] if REFILL in T[ripe][1] else prompt(ripe)) not in gathered:
        print('CHECK', name, 'is ripe with a prompt the mod does not take: %08x' % prompt(ripe))
    elif not yields(ripe):
        print('CHECK', name, 'gives something unknown')
for g, (name, c, b) in sorted(T.items(), key=lambda t: t[1][0]):
    if OFFER in c and prompt(g) == TEAR_OUT and (stage.get(g) or not yields(g)):
        print('CHECK', name, 'offers Tear out but is a growth stage or gives nothing known')
print(len(plants), 'plants;', len(plants) - len(byAxe), 'ripe ones gathered by hand;', len(byAxe), 'without a prompt when full grown:', ', '.join(byAxe))

# Every plant with its stages, for tests/crops_test.cpp.
if len(sys.argv) > 2:
    with open(sys.argv[2], 'w', encoding='utf-8', newline='\n') as out:
        out.write('#pragma once\n// Generated by tools/gen_growth_data.py from the game\'s data. Do not edit.\n#include <cstdint>\n\n')
        out.write('struct PlantStageRow {\n    const char* plant;\n    int level;\n    uint8_t guid[16];\n    bool prompt; // offers something to press E for\n    const char* name;\n};\n\ninline constexpr PlantStageRow kPlantStages[] = {\n')
        for name, levels in sorted(plants.items()):
            for level, e in levels:
                there = e in T
                out.write('    {"%s", %d, {%s}, %s, "%s"},\n' % (name, level, ', '.join('0x%02x' % b for b in e), 'true' if there and OFFER in T[e][1] else 'false', T[e][0] if there else ''))
        out.write('};\n')
