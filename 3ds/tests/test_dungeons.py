import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'tools'))
import export_dungeons  # noqa: E402

ROOT = HERE.parent.parent
DATA_D = Path(os.environ.get('DOI_DATA_D', ROOT / '.build' / 'port' / 'apk' / 'assets' / 'data' / 'data_d'))


def room(gx, gy, doors, gw=1, gh=1, warp=-1):
    return {'GridX': gx, 'GridY': gy, 'GridW': gw, 'GridH': gh, 'SpecialObj': 0, 'Warp_DestRoomIndex': warp, 'Doors': doors}


def door(location, status, link, x=16, y=112, level='Upper'):
    return {'Location': location, 'Status': status, 'ConnectedRoomIndex': link, 'x': x, 'y': y, 'Level': level,
            'Position': {'Top': 12, 'Right': 3, 'Bottom': 6, 'Left': 9}[location] + (12 if level == 'Lower' else 0)}


class PackTest(unittest.TestCase):
    def test_layout_of_a_tiny_dungeon(self):
        template = {'Rooms': [room(0, 0, [door('Right', 0, 1)]), room(1, 0, [door('Left', 3, 7, level='Lower')], warp=0)]}
        data = export_dungeons.pack([[template]])
        self.assertEqual(data[:7], b'DOID' + struct.pack('<HB', 5, 1))
        self.assertEqual(struct.unpack_from('<H', data, 7)[0], 1)
        self.assertEqual(data[9], 2)
        # a link past the last room becomes -1 and the lower flag is kept
        door_bytes = data[-9:]
        self.assertEqual(door_bytes[:4], bytes([3, 3, 1, 0xFF]))
        self.assertEqual(door_bytes[-1], 21)
        self.assertEqual(len(data), 7 + 2 + 1 + 2 * (11 + 9))

    def test_section_metadata_transform_and_legacy_file(self):
        single = room(0, 0, [door('Bottom', 3, -1, x=56, y=216)])
        single['Doors'][0]['Position'] = 7
        single.update(Section_ID=1, Section_WallType=1, Section_Color=1)
        modern = export_dungeons.pack([[{'Rooms': [single]}]])
        legacy = modern[:4] + bytes([1, 0]) + modern[6:17] + modern[21:-1]
        previous = modern[:4] + bytes([2, 0]) + modern[6:19] + modern[21:-1]
        runner = r'''
#include "dungeon.h"
int main(int argc, char **argv) {
    Dungeon d;
    if (argc != 4 || !dungeon_load(argv[1])) return 1;
    if (!dungeon_build(&d, 1, 0, 0, 0) || d.rooms[0].section != 1 || d.rooms[0].section_wall != 1 || d.rooms[0].section_color != 1) return 2;
    DunSide edges[4];
    dungeon_openings(&d, 0, 0, edges);
    if (d.rooms[0].doors[0].position != 7 || edges[SIDE_BOTTOM].n != 1 || edges[SIDE_BOTTOM].pos[0] != 72) return 6;
    if (!dungeon_build(&d, 1, 0, 0, 1) || d.rooms[0].section != 3 || d.rooms[0].section_wall != 1) return 3;
    dungeon_openings(&d, 7, 0, edges);
    if (d.rooms[0].doors[0].position != 5 || edges[SIDE_BOTTOM].n != 1 || edges[SIDE_BOTTOM].pos[0] != 184) return 7;
    if (!dungeon_load(argv[2]) || !dungeon_build(&d, 1, 0, 0, 0) || d.rooms[0].section != 0) return 4;
    if (!dungeon_load(argv[3]) || !dungeon_build(&d, 1, 0, 0, 0) || d.rooms[0].section != 1 || d.rooms[0].section_color != 0) return 5;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            (tmp / 'modern').write_bytes(modern)
            (tmp / 'legacy').write_bytes(legacy)
            (tmp / 'previous').write_bytes(previous)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/dungeon.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(tmp / 'modern'), str(tmp / 'legacy'), str(tmp / 'previous')], check=True)

    def test_rejects_rooms_outside_the_grid(self):
        with self.assertRaises(ValueError):
            export_dungeons.pack([[{'Rooms': [room(7, 0, [], gw=2)]}]])
        with self.assertRaises(ValueError):
            export_dungeons.pack([[{'Rooms': [room(0, 0, [], warp=3)]}]])
        with self.assertRaises(ValueError):
            export_dungeons.pack([[{'Rooms': []}]])


@unittest.skipUnless(DATA_D.is_file(), 'original data_d not downloaded (see README)')
class RealDataTest(unittest.TestCase):
    def test_every_template_and_transformation(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            packed = Path(directory) / 'dungeons.bin'
            packed.write_bytes(export_dungeons.pack(export_dungeons.load_templates(DATA_D)))
            binary = Path(directory) / 'dungeon_test'
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(source), str(HERE / 'dungeon_test.c'),
                            str(source / 'dungeon.c'), '-o', str(binary)], check=True)
            result = subprocess.run([str(binary), str(packed)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)


if __name__ == '__main__':
    unittest.main()
