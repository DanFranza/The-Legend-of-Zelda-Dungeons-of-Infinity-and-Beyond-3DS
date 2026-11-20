#!/usr/bin/env python3
"""Pack the game's dungeon layout templates (assets/data/data_d) into romfs/dungeons.bin.

data_d is a JSON document (NUL terminated) holding seven template classes. Each template is a
list of rooms on an 8x8 grid of 256x256 cells, with doors that link rooms together. The game
mirrors and rotates templates at load time; source/dungeon.c repeats that on the console, so
only the untransformed data is stored here.

Format (little endian), read by source/dungeon.c:
  "DOID" u16 version(5) u8 classCount
  per class:    u16 templateCount
  per template: u8 roomCount
  per room:     u8 gx gy gw gh special doorCount i8 warp(destination room of the warp pad, or -1) u8 section u8 sectionWallType u8 sectionColor i8 warpDestinationCell
  per door:     u8 location(0 top, 1 right, 2 bottom, 3 left) u8 status u8 lower i8 connected u16 x u16 y u8 sourcePosition (1..24)
"""
import argparse
import json
import struct
import sys
from pathlib import Path

LOCATIONS = {'Top': 0, 'Right': 1, 'Bottom': 2, 'Left': 3}
MAX_ROOMS, MAX_DOORS = 64, 16


def load_templates(path):
    return json.loads(Path(path).read_bytes().rstrip(b'\0').decode('utf-8'))


def pack(classes):
    out = bytearray(b'DOID' + struct.pack('<HB', 5, len(classes)))
    for templates in classes:
        out += struct.pack('<H', len(templates))
        for template in templates:
            rooms = template['Rooms']
            if not 0 < len(rooms) <= MAX_ROOMS:
                raise ValueError(f'template has {len(rooms)} rooms')
            out += struct.pack('<B', len(rooms))
            for room in rooms:
                doors = room['Doors']
                if len(doors) > MAX_DOORS:
                    raise ValueError(f'room has {len(doors)} doors')
                gx, gy, gw, gh = room['GridX'], room['GridY'], room['GridW'], room['GridH']
                if gx < 0 or gy < 0 or gw not in (1, 2) or gh not in (1, 2) or gx + gw > 8 or gy + gh > 8:
                    raise ValueError(f'room outside the 8x8 grid: {gx},{gy} {gw}x{gh}')
                warp = room['Warp_DestRoomIndex']
                if not -1 <= warp < len(rooms):
                    raise ValueError(f'warp to unknown room {warp}')
                warp_cell = room.get('Warp_DestGridPosition', -1) if warp >= 0 else -1
                if warp_cell != -1:
                    target = rooms[warp]
                    x, y = warp_cell % 8, warp_cell // 8
                    if not (target['GridX'] <= x < target['GridX'] + target['GridW'] and
                            target['GridY'] <= y < target['GridY'] + target['GridH']):
                        raise ValueError(f'warp landing {warp_cell} outside room {warp}')
                out += struct.pack('<6BbBBBb', gx, gy, gw, gh, room['SpecialObj'], len(doors), warp, room.get('Section_ID', 0), room.get('Section_WallType', 0), room.get('Section_Color', 0), warp_cell)
                for door in doors:
                    # A link past the last room is the stair to the neighbouring floor.
                    link = door['ConnectedRoomIndex']
                    if not 0 <= link < len(rooms):
                        link = -1
                    out += struct.pack('<BBBbHHB', LOCATIONS[door['Location']], door['Status'],
                                       1 if door['Level'] == 'Lower' else 0, link, door['x'], door['y'], door['Position'])
    return bytes(out)


def main():
    root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('data_d', type=Path, help='assets/data/data_d from the original game')
    parser.add_argument('--out', type=Path, default=root / 'romfs' / 'dungeons.bin')
    args = parser.parse_args()
    classes = load_templates(args.data_d)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(pack(classes))
    print(f'{sum(len(c) for c in classes)} templates, {args.out.stat().st_size} bytes -> {args.out}')


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError) as error:
        sys.exit(f'error: {error}')
