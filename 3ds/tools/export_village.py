#!/usr/bin/env python3
"""Extract the original level 6 house doors and destination room-template indices."""
import json
import sys
from export_village_furniture import SPECS
from pathlib import Path

classes = json.loads(Path(sys.argv[1]).read_bytes().rstrip(b'\0'))
rooms = classes[4]
interiors = {int(t['id']): (i, {p['name']: int(p['value']) for p in t.get('properties', []) if p['name'] in ('House_MapGridX', 'House_MapGridY')}) for i, t in enumerate(rooms[1])}
entries = []
for t in rooms[0]:
    area = int(t['name'])
    for o in t.get('Objs', []):
        if int(o.get('gid', -1)) not in (94, 214):
            continue
        props = {p['name']: p['value'] for p in o.get('properties', [])}
        i, dest = interiors[int(props['House'])]
        if int(o['gid']) == 214:
            x = round(o['x'] + 32)
            y = round(o['y'] + o['height'] - 24)
        else:
            x = round(o['x'] + (int(o['width']) // 16) * 8 - 8)
            y = round(o['y'] + o['height'] - 24)
        entries.append((area, x, y, dest['House_MapGridX'], dest['House_MapGridY'], 6 + i))
entries.sort()
objects = []
for index, template in enumerate(rooms[1]):
    for obj in template.get('Objs', []):
        gid = int(obj.get('gid', -1))
        if gid not in SPECS:
            continue
        style = int(obj.get('type') or 0) if SPECS[gid][4] else 0
        objects.append((6 + index, round(obj['x']), round(obj['y']), gid, style))
variants = sorted({(gid, style) for _, _, _, gid, style in objects})
out = Path(__file__).resolve().parent.parent / 'source' / 'village_data.h'
out.write_text('/* Generated from data_r by tools/export_village.py. Coordinates are template pixels. */\n#ifndef VILLAGE_DATA_H\n#define VILLAGE_DATA_H\ntypedef struct { int area, x, y, dest_x, dest_y, template_index; } VillageDoor;\nstatic const VillageDoor VILLAGE_DOORS[] = {\n' + ''.join('\t{ %d, %d, %d, %d, %d, %d },\n' % row for row in entries) + '};\n#define VILLAGE_DOOR_COUNT (sizeof VILLAGE_DOORS / sizeof VILLAGE_DOORS[0])\n' + 'typedef struct { short template_index, x, y, sprite; } VillageFurniture;\nstatic const VillageFurniture VILLAGE_FURNITURE[] = {\n' + ''.join('\t{ %d, %d, %d, %d },\n' % (idx, x, y, variants.index((gid, style))) for idx, x, y, gid, style in objects) + '};\n#define VILLAGE_FURNITURE_COUNT (sizeof VILLAGE_FURNITURE / sizeof VILLAGE_FURNITURE[0])\n#endif\n')
print(f'{len(entries)} village doors -> {out}')
