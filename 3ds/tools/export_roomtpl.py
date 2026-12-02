#!/usr/bin/env python3
"""Pack the interior obstacles and enemy zones of the dungeon room templates (assets/data/data_r)
into romfs/roomtpl.bin.

data_r is a 47 MB Tiled-style JSON (NUL terminated): ten template classes, each a list of sub
classes holding templates. All ten classes are exported, flattened, including obstacle, special and fixed templates. Their
Water/Pit/Holes/Spikes rectangles retain their type, and the
rectangles of every section's Enemies layer as spawn zones, and the 16-pixel props (pots,
torches, treasure chests) of the sections. The lower floor, interior stairs and rails use
8-pixel shapes. Upper and lower outline rectangles retain their source wall orientation.

Format (little endian), read by source/roomtpl.c:
  "DOIT" u16 version(5) u8 classCount (10; reader also accepts 4 and 7)
  per class:    u16 templateCount
  per template: u8 widthCells u8 heightCells u8 allowedTransformMask(bit n = transform n)
                u16 blockCount u16 zoneCount u16 propCount, then eight u32 door masks,
                u8 sourceSubclass, u8 flags (bit 0: NoBossAdjacent)
  per block:     u16 x y w h, u8 kind (1 water, 2 pit, 3 hole, 4 spikes, 5 carpet, 6 monument, 29 interior wall, 30..60 section barriers, 61..91 section crystals, 94 horizontal bridge, 95 vertical bridge, 98 lower floor, 99..102 stairs by low side, 104 rail, 105 push switch, 106..129 oriented upper/lower wall pieces, 130 altar candidate, 131 gem-room pickup, 144..150 shop counters, 151..155 forced chests, 156..158 mine shops exterior, 159 miner shopkeeper, 160..163 empty/forced/wide jail variants), u8 section/orientation for jails, reserved otherwise
  per zone:      u16 x y w h   (template pixels, top-left origin)
  per prop:       u16 x y u8 kind(0 pot, 1 torch, 2 chest) u8 0 u16 0   (top-left of a 16 x 16 tile)
"""
import argparse
import json
import struct
import sys
from pathlib import Path

CLASSES = 10
SOLID_LAYERS = ('Water', 'Pit', 'Holes', 'Spikes', 'CarpetsFull')
PROP_LAYERS = (('Pots', 0), ('Torches', 1), ('Treasures', 2))
MAX_COUNT = 0xFFFF
SHOP_TYPES = ('Various', 'Weapons', 'Foods', 'Potions', 'Treasures', 'Magic', 'Bombs')
CHEST_TYPES = ('', 'oItem_Bombs', 'oItem_Gem', 'oItem_Rupee')


def rect(o):
    vals = [round(o[k]) for k in ('x', 'y', 'width', 'height')]
    if vals[0] < 0 or vals[1] < 0 or vals[2] <= 0 or vals[3] <= 0 or max(vals) > MAX_COUNT:
        return None
    return struct.pack('<4H', *vals)


def prop(o, kind):
    x, y = round(o['x']), round(o['y'])
    if x < 0 or y < 0 or max(x, y) > MAX_COUNT:
        return None
    return struct.pack('<2HBBH', x, y, kind, 0, 0)


def pack(classes):
    out = bytearray(b'DOIT' + struct.pack('<HB', 5, CLASSES))
    kept = 0
    mine_destinations = {
        t['id']: next(p['value'] for p in t['properties'] if p['name'] == 'House_MapGridX')
        for t in classes[5][1]
    } if len(classes) > 5 and len(classes[5]) > 1 else {}
    for ci in range(CLASSES):
        templates = [(si, t) for si, sub in enumerate(classes[ci] if ci < len(classes) else []) for t in sub]
        out += struct.pack('<H', len(templates))
        for subclass, t in templates:
            w, h = round(t['width'] / 256), round(t['height'] / 256)
            if not (1 <= w <= 4 and 1 <= h <= 4):
                raise ValueError(f'unexpected template size {t["width"]}x{t["height"]}')
            allowed = t.get('RoomTransformationsAllowed') or [True] * 8
            mask = sum(1 << i for i, ok in enumerate(allowed[:8]) if ok)
            sections = t.get('Sections', [])
            if ci == 7:
                # Class 7's built-in geometry comes from section zero, then
                # the original copies and transforms it into the target section.
                sections = sections[:1]
            blocks = [r + bytes((kind, 0)) for kind, layer in enumerate(SOLID_LAYERS, 1) for o in t.get(layer, []) if (r := rect(o))]
            # Inside corners, outside corners, and straight faces (clockwise from top).
            for layer, gids, start in (
                ('WallsUpper', (11, 12, 10, 9, 15, 16, 14, 13, 32, 31, 29, 30), 106),
                ('WallsLower', (19, 20, 18, 17, 23, 24, 22, 21, 28, 27, 25, 26), 118),
            ):
                for o in t.get(layer, []):
                    gid = int(o.get('gid', -1))
                    if gid in gids and (r := rect(o)):
                        blocks.append(r + bytes((start + gids.index(gid), 0)))
            # Retain section identity: 30..60 are barrier segments and
            # 61..91 are crystal candidate rectangles. Expand the original
            # SB shift before transformation, as SpawnSwitchBlocks does.
            for si, sec in enumerate(sections):
                for o in sec.get('SectionWalls', []):
                    shift = next((p.get('value', '') for p in o.get('properties', []) if p.get('name') == 'SB'), None)
                    if shift is None:
                        continue
                    x, y, sw, sh = (round(o[k]) for k in ('x', 'y', 'width', 'height'))
                    x0, y0 = max(0, x - (8 if 'L' in shift else 0)), max(0, y - (8 if 'U' in shift else 0))
                    x1, y1 = x + sw + (8 if 'R' in shift else 0), y + sh + (8 if 'D' in shift else 0)
                    if x1 > x0 and y1 > y0:
                        blocks.append(struct.pack('<4HBB', x0, y0, x1 - x0, y1 - y0, 30 + si, 0))
                for o in sec.get('Crystals', []):
                    if r := rect(o):
                        blocks.append(r + bytes((61 + si, 0)))
            blocks += [r + bytes((6, 0)) for sec in sections for o in sec.get('Monuments', []) if (r := rect(o))]
            blocks += [r + bytes((130, 0)) for sec in sections for o in sec.get('Altars', [])
                       if not o.get('rotation') and (r := rect(o))]
            blocks += [r + bytes(({49: 7, 50: 8, 51: 9, 48: 10}[int(o['gid'])], 0)) for o in t.get('FloorObjs', []) if int(o.get('gid', -1)) in (48, 49, 50, 51) and (r := rect(o))]
            blocks += [r + bytes((98, 0)) for o in t.get('LowerFloor', []) if (r := rect(o))]
            # GID 5 has its low end at the top; GID 8 has its low end at the bottom.
            blocks += [r + bytes((99 if int(o['gid']) == 5 else 101, 0))
                       for o in t.get('Stairs', []) if int(o.get('gid', 0)) in (5, 8) and (r := rect(o))]
            blocks += [r + bytes((11, 0)) for o in t.get('Objs', []) if int(o.get('gid', -1)) == 97 and (r := rect(o))]
            blocks += [r + bytes((96, 0)) for o in t.get('Objs', []) if int(o.get('gid', -1)) == 83 and any(p.get('name') == 'RodCharger' for p in o.get('properties', [])) and (r := rect(o))]
            if ci == 4:
                blocks += [struct.pack('<4HBB', round(o['x']), round(o['y']), 1, 1, 143, 0)
                           for o in t.get('Objs', []) if o.get('gid') == 221]
            if sections:
                blocks += [r + bytes((97, 0)) for o in sections[0].get('Kinstones', []) if (r := rect(o))]
                blocks += [r + bytes((103, 0)) for o in sections[0].get('Crystals', []) if (r := rect(o))]
            blocks += [r + bytes(({300: 94, 301: 95}[int(o['gid'])], 0)) for o in t.get('Objs', []) if int(o.get('gid', -1)) in (300, 301) and (r := rect(o))]
            blocks += [r + bytes(({219: 12, 218: 13}[int(o['gid'])], 0)) for sec in sections for o in sec.get('RollingSpikes', []) if int(o.get('gid', -1)) in (218, 219) and (r := rect(o))]
            # The second byte is the one-based source section for spike tracks.
            blocks += [r + bytes((140, si + 1)) for si, sec in enumerate(sections)
                       for o in sec.get('MovingSpikeBlocks', []) if (r := rect(o))]
            for si, sec in enumerate(sections):
                for o in sec.get('Jails', []):
                    if not (r := rect(o)):
                        continue
                    empty = any(p.get('name') == 'NoPrisoner' for p in o.get('properties', []))
                    rotation = round(o.get('rotation', 0) / 90) % 4
                    wide = any(p.get('name') == 'DoorCheckWide' for p in o.get('properties', []))
                    kind = (163 if empty else 162) if wide else (160 if empty else 142)
                    blocks.append(r + bytes((kind, (si + 1) | (rotation << 5))))
            # Forced jail objects use the same builder as optional jail sites.
            blocks += [r + bytes((161, 129)) for o in t.get('Objs', [])
                       if int(o.get('gid', -1)) == 84 and not o.get('rotation') and (r := rect(o))]
            # The source spawns Guru only in section zero. Store the pivot
            # (including Create's +8 offset) before mirroring and projection.
            for o in (sections[0].get('GuruBars', []) if sections else []):
                x, y, bw, bh = (round(o[k]) for k in ('x', 'y', 'width', 'height'))
                x += 64 if bh == 16 else 8
                y += 8 if bh == 16 else 64
                if 0 <= x < 65535 and 0 <= y < 65535 and bw > 0 and bh > 0:
                    blocks.append(struct.pack('<4HBB', x, y, 1, 1, 141, 0))
            # WallsCommon contains real inner collisions, rails and block groups.
            # A switch-marked block is movable, and gid 44 is conditional spikes;
            # neither can safely be treated as an ordinary solid wall.
            if ci != 4:
                for o in t.get('WallsCommon', []):
                    gid = int(o['gid']) if 'gid' in o else None
                    explicit = next((p.get('value') for p in o.get('properties', []) if p.get('name') == 'FloorLevel'), None)
                    # WallsCommon is placed on the original anchor's floor,
                    # unless its FloorLevel property overrides that choice.
                    floor = explicit if explicit is not None else (0 if any(
                        o['x'] >= q['x'] and o['x'] < q['x']+q['width'] and
                        o['y'] >= q['y'] and o['y'] < q['y']+q['height']
                        for q in t.get('LowerFloor', [])) else 1)
                    floor_kind = {1: 0, 0: 1, 2: 2}.get(floor, 2)
                    is_switch = any(p.get('name') == 'Switch' for p in o.get('properties', []))
                    if gid == 43 and is_switch:
                        # The source uses the last block of a marked group for the switch.
                        x, y, bw, bh = (round(o[k]) for k in ('x', 'y', 'width', 'height'))
                        if bw >= 16 and bh >= 16:
                            for dy in range(0, bh - 15, 16):
                                for dx in range(0, bw - 15, 16):
                                    kind = 105 if dx + 32 > bw and dy + 32 > bh else 29
                                    blocks.append(struct.pack('<4HBB', x + dx, y + dy, 16, 16, kind, 0))
                    elif gid in (None, 33, 43) and (r := rect(o)):
                        blocks.append(r + bytes(((167 if gid == 33 else 164) + floor_kind if gid in (None, 33) else 29, 0)))
            if ci == 8:
                blocks += [r + bytes((131, 0)) for o in t.get('Objs', []) if o.get('gid') == 266 and (r := rect(o))]
                blocks += [r + bytes((132 + int(o['gid']) - 86, 0)) for o in t.get('Objs', [])
                           if o.get('gid') in (86, 87, 88) and (r := rect(o))]
                for o in t.get('Objs', []):
                    if o.get('gid') != 83 or not (r := rect(o)):
                        continue
                    color = next((p.get('value') for p in o.get('properties', []) if p.get('name') == 'Color'), None)
                    if color in ('G', 'B', 'R', 'Y', 'Random'):
                        blocks.append(r + bytes((135 + ('G', 'B', 'R', 'Y', 'Random').index(color), 0)))
            # Forced objects use the template positions rather than the section's
            # optional spawn candidates. The shop's type is the object type.
            for o in t.get('Objs', []):
                if not (r := rect(o)):
                    continue
                gid = o.get('gid')
                if gid == 85:
                    kind = o.get('type') or 'Various'
                    blocks.append(r + bytes((144 + SHOP_TYPES.index(kind), 0)))
                elif gid == 35 and ci in (4, 5, 9):
                    item = next((p['value'] for p in o.get('properties', []) if p['name'] == 'Item'), '')
                    blocks.append(r + bytes((151 + CHEST_TYPES.index(item), 0)))
                elif gid == 89 and ci == 5:
                    blocks.append(r + bytes((155, 0)))
                elif gid == 94 and ci == 5:
                    house = next((p['value'] for p in o.get('properties', []) if p['name'] == 'House'), None)
                    if house in mine_destinations:
                        blocks.append(r + bytes((156 + int(mine_destinations[house]), 0)))
                elif gid == 209 and ci == 5 and o.get('name') == 'Miner_ShopKeeper':
                    blocks.append(r + bytes((159, 0)))
            if ci in (8, 9):
                # Forced monument and carpet rectangles from special templates.
                blocks += [r + bytes((6, 0)) for o in t.get('Objs', []) if int(o.get('gid', -1)) == 41 and (r := rect(o))]
                blocks += [r + bytes((5, 0)) for o in t.get('Objs', []) if int(o.get('gid', -1)) == 42 and (r := rect(o))]
            if ci == 4 and t in classes[4][0]:
                blocks += [r + bytes((14, 0)) for layer in ('WallsUpper', 'WallsCommon') for o in t.get(layer, []) if (r := rect(o))]
                blocks += [r + bytes((15, 0)) for o in t.get('Objs', []) if int(o.get('gid', -1)) == 94 and (r := rect(o))]
            if ci == 4 and t in classes[4][1]:
                blocks += [r + bytes((16 + int(o['gid']) - 158, 0)) for o in t.get('Objs', []) if 158 <= int(o.get('gid', -1)) <= 170 and (r := rect(o))]
            zones = [r for sec in sections for o in sec.get('Enemies', []) if (r := rect(o))]
            props = [r for sec in sections for layer, kind in PROP_LAYERS
                     for o in sec.get(layer, []) if (r := prop(o, kind))]
            if max(len(blocks), len(zones), len(props)) > MAX_COUNT:
                raise ValueError('too many shapes')
            out += struct.pack('<3B3H', w, h, mask, len(blocks), len(zones), len(props))
            out += struct.pack('<8I', *(int(x) for x in (t.get('DoorCode') or [0] * 8)))
            flags = int(any(p.get('name') == 'NoBossAdjacent' for p in t.get('properties', [])))
            out += struct.pack('<2B', subclass, flags)
            out += b''.join(blocks) + b''.join(zones) + b''.join(props)
            kept += 1
    return bytes(out), kept


def write_special_metadata(classes, path):
    """Keep original special-room subclasses and door codes alongside the packed shapes."""
    groups = classes[8]
    offsets = [0]
    for group in groups:
        offsets.append(offsets[-1] + len(group))
    lines = ['#ifndef SPECIAL_ROOM_DATA_H', '#define SPECIAL_ROOM_DATA_H',
             '/* Generated from class 8 of data_r by export_roomtpl.py. */',
             'static const unsigned short SPECIAL_ROOM_OFFSETS[] = { ' + ', '.join(map(str, offsets)) + ' };',
             'static const uint32_t SPECIAL_ROOM_DOORS[][8] = {']
    for group in groups:
        for item in group:
            codes = item.get('DoorCode', [0] * 8)
            if len(codes) != 8:
                raise ValueError('special template must have eight door codes')
            lines.append('    { ' + ', '.join(str(int(x)) for x in codes) + ' },')
    lines += ['};', '#endif', '']
    path.write_text('\n'.join(lines))


def main():
    root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('data_r', type=Path)
    parser.add_argument('--out', type=Path, default=root / 'romfs' / 'roomtpl.bin')
    args = parser.parse_args()
    raw = args.data_r.read_bytes().decode('utf-8')
    classes, _ = json.JSONDecoder().raw_decode(raw.lstrip())
    data, kept = pack(classes)
    write_special_metadata(classes, root / "source" / "special_room_data.h")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(data)
    print(f'{kept} templates, {len(data)} bytes -> {args.out}')


if __name__ == '__main__':
    sys.exit(main())
