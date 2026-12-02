import struct
import subprocess
import tempfile
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'tools'))
import export_roomtpl  # noqa: E402


def template(w, h, blocks=(), zones=(), pots=()):
    obj = lambda x, y, ww, hh: {'x': x, 'y': y, 'width': ww, 'height': hh}
    return {'width': w, 'height': h, 'RoomTransformationsAllowed': [True, False] + [True] * 6,
            'Water': [obj(*b) for b in blocks], 'WallsUpper': [obj(0, 0, 24, 24)],
            'Sections': [{'Enemies': [obj(*z) for z in zones], 'Pots': [obj(*q) for q in pots]}]}


class PackTest(unittest.TestCase):
    def test_source_subclass_and_boss_adjacent_restrictions(self):
        forbidden = template(256, 256)
        forbidden['properties'] = [dict(name='NoBossAdjacent', value=True)]
        hole = template(256, 256)
        hole['Holes'] = [dict(x=64, y=64, width=32, height=32)]
        good = template(256, 256)
        other_family = template(256, 256)
        data, _ = export_roomtpl.pack([[[forbidden, hole, good], [other_family]]])
        runner = r'''
#include "roomtpl.h"
int main(int argc, char **argv) {
    if(argc!=2 || !roomtpl_load(argv[1]))return 1;
    RtChoice c;
    for(unsigned seed=1;seed<=64;seed++) {
        if(!roomtpl_plan_restricted(0,1,1,seed,-1,0,0,true,0,&c))return 2;
        if(c.index!=2 || c.transform || roomtpl_subclass(c)!=0 || roomtpl_no_boss_adjacent(c))return 3;
        if(!roomtpl_plan_restricted(0,1,1,seed,-1,0,1,false,0,&c) || c.index!=3)return 4;
        if(roomtpl_plan_restricted(0,1,1,seed,-1,0,2,false,0,&c))return 5;
    }
    if(!roomtpl_plan_fixed(0,0,1,1,&c) || !roomtpl_no_boss_adjacent(c))return 6;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'data').write_bytes(data)
            (tmp / 'test.c').write_text(runner)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(tmp / 'data')], check=True)

    def test_pack_layout(self):
        classes = [[[template(256, 256, [(48, 48, 32, 40)], [(64, 64, 128, 64)], [(88, 96, 16, 16)])]], [], [], []]
        data, kept = export_roomtpl.pack(classes)
        self.assertEqual(kept, 1)
        self.assertEqual(data[:4], b'DOIT')
        w, h, mask, nb, nz, npr = struct.unpack_from('<3B3H', data, 9)
        self.assertEqual((w, h, mask, nb, nz, npr), (1, 1, 0b11111101, 1, 1, 1))
        self.assertEqual(data[4:6], b'\x05\x00')
        self.assertEqual(struct.unpack_from('<4HBB', data, 18 + 34), (48, 48, 32, 40, 1, 0))
        self.assertEqual(struct.unpack_from('<2HBBH', data, 18 + 34 + 18), (88, 96, 0, 0, 0))

    def test_typed_terrain_and_legacy_reader(self):
        obj = lambda x: {'x': x, 'y': 48, 'width': 16, 'height': 16}
        item = template(256, 256)
        item.update({'Water': [obj(32)], 'Pit': [obj(64)], 'Holes': [obj(96)], 'Spikes': [obj(128)], 'CarpetsFull': [obj(160)],
                     'RoomTransformationsAllowed': [True] + [False] * 7})
        item['Sections'][0]['Monuments'] = [obj(192)]
        item['FloorObjs'] = [dict(obj(224), gid=49)]
        v5, _ = export_roomtpl.pack([[[item]]])
        # A v4 header predates the source subclass and property flag bytes.
        v4 = bytearray(v5[:50] + v5[52:])
        v4[4] = 4
        header = struct.pack('<4sHBH3B3H', b'DOIT', 2, 4, 1, 1, 1, 1, 1, 0, 0)
        v2 = header + struct.pack('<4H', 32, 48, 16, 16) + struct.pack('<3H', 0, 0, 0)
        runner = r'''
#include "roomtpl.h"
#include <stdio.h>
int main(int argc, char **argv) {
    RoomShapes s;
    if (argc != 2 || !roomtpl_load(argv[1]) || !roomtpl_pick(0, 1, 1, 3, 0, 0, &s)) return 1;
    for (int i = 0; i < s.nblocks; i++) printf("%d:%d:%d ", s.blocks[i].kind, s.blocks[i].x, s.blocks[i].y);
    roomtpl_unload(); return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            for name, data, expected in [('v5', v5, '1:32:48 2:64:48 3:96:48 4:128:48 5:160:48 6:192:48 7:224:48 '),
                                         ('v4', v4, '1:32:48 2:64:48 3:96:48 4:128:48 5:160:48 6:192:48 7:224:48 '),
                                         ('v2', v2, '0:32:48 ')]:
                (tmp / name).write_bytes(data)
                self.assertEqual(subprocess.check_output([str(tmp / 'test'), str(tmp / name)], text=True), expected)
            # A leftward belt rotates and mirrors along with its template.
            for transform, direction in enumerate((7, 8, 7, 8, 9, 9, 10, 10)):
                item['RoomTransformationsAllowed'] = [i == transform for i in range(8)]
                rotated, _ = export_roomtpl.pack([[[item]]])
                (tmp / 'rotated').write_bytes(rotated)
                result = subprocess.check_output([str(tmp / 'test'), str(tmp / 'rotated')], text=True)
                self.assertEqual(int(result.split()[-1].split(':')[0]), direction)

    def test_source_wall_faces_rotate_with_geometry(self):
        item = template(256, 256)
        item['WallsUpper'] = [{'x': 40, 'y': 16, 'width': 176, 'height': 24, 'gid': 32},
                              {'x': 16, 'y': 16, 'width': 24, 'height': 24, 'gid': 11}]
        item['WallsLower'] = [{'x': 72, 'y': 64, 'width': 24, 'height': 24, 'gid': 24}]
        runner = r'''
#include "roomtpl.h"
#include <stdio.h>
int main(int argc, char **argv) {
    RoomShapes s;
    if (argc != 2 || !roomtpl_load(argv[1]) || !roomtpl_pick(0, 1, 1, 17, 0, 0, &s) || s.nblocks != 3) return 1;
    for (int i = 0; i < 3; i++) {
        RtRect b = s.blocks[i];
        printf("%d %d %d %d %d\n", b.x, b.y, b.w, b.h, b.kind);
    }
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            for transform, expected in (
                (0, [(40, 8, 176, 24, 114), (16, 8, 24, 24, 106), (72, 56, 24, 24, 123)]),
                (1, [(40, 8, 176, 24, 114), (216, 8, 24, 24, 107), (160, 56, 24, 24, 122)]),
                (4, [(16, 32, 24, 176, 117), (16, 8, 24, 24, 106), (64, 64, 24, 24, 125)]),
            ):
                item['RoomTransformationsAllowed'] = [i == transform for i in range(8)]
                data, _ = export_roomtpl.pack([[[item]]])
                (tmp / 'data').write_bytes(data)
                out = subprocess.check_output([str(tmp / 'test'), str(tmp / 'data')], text=True)
                # Geometry is retained in source coordinates; camera cropping
                # no longer subtracts eight pixels from every cell's shapes.
                expected = [(x, y + 8, w, h, kind) for x, y, w, h, kind in expected]
                self.assertEqual([tuple(map(int, line.split())) for line in out.splitlines()], expected)

    def test_all_ten_classes_and_inner_wall_kinds(self):
        item = template(256, 256)
        obj = lambda x, gid=None, **kw: dict({'x': x, 'y': 48, 'width': 16, 'height': 16}, **({'gid': gid} if gid is not None else {}), **kw)
        item['WallsCommon'] = [obj(32), obj(48, 33), obj(64, 43), obj(80, 44),
                               obj(96, 43, properties=[{'name': 'Switch'}])]
        data, count = export_roomtpl.pack([[] for _ in range(9)] + [[[item]]])
        self.assertEqual((count, data[6]), (1, 10))
        header = 7 + 9 * 2 + 2
        self.assertEqual(struct.unpack_from('<3B3H', data, header)[3], 4)
        self.assertEqual([data[header + 9 + 34 + i * 10 + 8] for i in range(4)], [164, 167, 29, 105])
        runner = r'''
#include "roomtpl.h"
int main(int argc, char **argv) {
    RoomShapes s;
    return argc != 2 || !roomtpl_load(argv[1]) || roomtpl_count(9) != 1 ||
           !roomtpl_pick_index(9, 0, 1, 1, 0, 0, &s) || s.nblocks != 4 ||
           s.blocks[0].kind != RT_COLLISION_UP || s.blocks[3].kind != RT_PUSH_SWITCH;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            (tmp / 'data').write_bytes(data)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(tmp / 'data')], check=True)

    def test_special_selection_uses_kind_and_door_orientation(self):
        runner = r'''
#include "roomtpl.h"
#include <string.h>
int main(int argc, char **argv) {
    RoomShapes a, b;
    if (argc != 2 || !roomtpl_load(argv[1])) return 1;
    const int subclasses[] = {0, 1, 2, 3};
    const int doors[] = {2048, 256, 32, 4};
    for (int i = 0; i < 4; i++) for (int d = 0; d < 4; d++) {
        if (!roomtpl_pick_special(subclasses[i], doors[d], 123, &a) ||
            !roomtpl_pick_special(subclasses[i], doors[d], 123, &b) ||
            memcmp(&a, &b, sizeof a)) return 2;
        if (subclasses[i] == 0) {
            int water = 0;
            for (int n = 0; n < a.nblocks; n++) if (a.blocks[n].kind == RT_WATER) water++;
            if (!water) return 3;
        }
    }
    if (roomtpl_pick_special(99, 32, 123, &a) || roomtpl_pick_special(0, 0, 123, &a)) return 4;
    roomtpl_unload();
    if (roomtpl_pick_special(0, 32, 123, &a)) return 5;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(HERE.parent / 'romfs/roomtpl.bin')], check=True)

    def test_common_walls_keep_source_floor_overrides(self):
        item = template(256, 256)
        item['LowerFloor'] = [dict(x=32, y=32, width=96, height=96)]
        wall = lambda x, **extra: dict(x=x, y=64, width=8, height=8, **extra)
        prop = lambda value: [dict(name='FloorLevel', value=value)]
        item['WallsCommon'] = [wall(40), wall(160), wall(48, properties=prop(1)),
                               wall(168, properties=prop(0)), wall(176, properties=prop(2)),
                               wall(56, gid=33), wall(184, gid=33, properties=prop(2))]
        data, _ = export_roomtpl.pack([[[item]]])
        header = 9
        count = struct.unpack_from('<3B3H', data, header)[3]
        kinds = [data[header+9+34+i*10+8] for i in range(count)]
        self.assertEqual(kinds, [98, 165, 164, 164, 165, 166, 168, 169])

    def test_section_models_are_selected_for_original_section_families(self):
        runner = r'''
#include "roomtpl.h"
int main(int argc, char **argv) {
    RoomShapes s;
    if (argc != 2 || !roomtpl_load(argv[1])) return 1;
    for (int section = 1; section <= 30; section++) {
        int found = 0;
        for (int bit = 0; bit < 24; bit++)
            if (roomtpl_pick_section(section, false, 1u << bit, 100, &s)) { found = 1; break; }
        if (!found) return 2;
    }
    if (!roomtpl_pick_section(21, true, 32, 1, &s)) return 3;
    if (roomtpl_pick_section(1, true, 32, 1, &s)) return 4;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(HERE.parent / 'romfs/roomtpl.bin')], check=True)

    def test_section_segments_and_crystals_keep_their_section_and_shift(self):
        item = template(256, 256)
        item['RoomTransformationsAllowed'] = [True] + [False] * 7
        obj = lambda x, shift: {'x': x, 'y': 48, 'width': 8, 'height': 32,
                                'properties': [{'name': 'SB', 'value': shift}]}
        crystal = lambda x: {'x': x, 'y': 80, 'width': 16, 'height': 16}
        item['Sections'] = [{}, {'SectionWalls': [obj(32, 'R')], 'Crystals': [crystal(64)]},
                           {'SectionWalls': [obj(128, 'L')], 'Crystals': [crystal(160)]}]
        data, _ = export_roomtpl.pack([[[item]]])
        runner = r'''
#include "roomtpl.h"
int main(int argc, char **argv) {
    RoomShapes s;
    if (argc != 2 || !roomtpl_load(argv[1])) return 1;
    if (!roomtpl_pick_for_section(0, 1, 1, 1, 0, 0, 1, &s) || s.nblocks != 2) return 2;
    if (s.blocks[0].kind != RT_SECTION_WALL || s.blocks[0].x != 32 || s.blocks[0].w != 16 ||
        s.blocks[1].kind != RT_SECTION_CRYSTAL || s.blocks[1].x != 64) return 3;
    if (!roomtpl_pick_for_section(0, 1, 1, 1, 0, 0, 2, &s) || s.nblocks != 2 ||
        s.blocks[0].x != 120 || s.blocks[0].w != 16 || s.blocks[1].x != 160) return 4;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            (tmp / 'data').write_bytes(data)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(tmp / 'data')], check=True)

    def test_bridges_rotate_and_continue_across_screen_boundaries(self):
        item = template(512, 512)
        item['RoomTransformationsAllowed'] = [True] + [False] * 7
        item['Objs'] = [{'x': 152, 'y': 240, 'width': 288, 'height': 32, 'gid': 300},
                        {'x': 112, 'y': 72, 'width': 32, 'height': 160, 'gid': 301}]
        data, _ = export_roomtpl.pack([[[item]]])
        item['RoomTransformationsAllowed'] = [False] * 4 + [True] + [False] * 3
        rotated, _ = export_roomtpl.pack([[[item]]])
        runner = r'''
#include "roomtpl.h"
int main(int argc, char **argv) {
    RoomShapes s;
    if (argc != 3 || !roomtpl_load(argv[1])) return 1;
    for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) {
        if (!roomtpl_pick_index(0, 0, 2, 2, x, y, &s)) return 2;
        int horizontal = 0, vertical = 0;
        for (int i = 0; i < s.nblocks; i++) {
            if (s.blocks[i].kind == RT_BRIDGE_H) {
                horizontal++;
                if (y == 0 && (s.blocks[i].y != 240 || s.blocks[i].h != 32)) return 3;
                if (y == 1 && (s.blocks[i].y != -16 || s.blocks[i].h != 32)) return 4;
            }
            if (s.blocks[i].kind == RT_BRIDGE_V) vertical++;
        }
        if (horizontal != 1 || vertical != (x == 0 && y == 0)) return 5;
    }
    if (!roomtpl_load(argv[2])) return 6;
    int rotated_vertical = 0, rotated_horizontal = 0;
    for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) {
        if (!roomtpl_pick(0, 2, 2, 7, x, y, &s)) return 7;
        for (int i = 0; i < s.nblocks; i++) {
            if (s.blocks[i].kind == RT_BRIDGE_V) rotated_vertical++;
            if (s.blocks[i].kind == RT_BRIDGE_H) rotated_horizontal++;
        }
    }
    if (!rotated_vertical || !rotated_horizontal) return 8;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            (tmp / 'data').write_bytes(data)
            (tmp / 'rotated').write_bytes(rotated)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(tmp / 'data'), str(tmp / 'rotated')], check=True)

    def test_rolling_spikes_rotate_with_room(self):
        item = template(256, 256)
        item['Sections'][0]['RollingSpikes'] = [{'x': 32, 'y': 48, 'width': 16, 'height': 48, 'gid': 219}]
        runner = r'''
#include "roomtpl.h"
#include <stdio.h>
int main(int argc, char **argv) {
    RoomShapes s;
    if (argc != 2 || !roomtpl_load(argv[1]) || !roomtpl_pick(0, 1, 1, 3, 0, 0, &s)) return 1;
    printf("%d:%d:%d", s.blocks[0].kind, s.blocks[0].w, s.blocks[0].h);
    roomtpl_unload(); return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'), str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            for transform in range(8):
                item['RoomTransformationsAllowed'] = [i == transform for i in range(8)]
                data, _ = export_roomtpl.pack([[[item]]])
                (tmp / 'data').write_bytes(data)
                out = subprocess.check_output([str(tmp / 'test'), str(tmp / 'data')], text=True)
                self.assertEqual(out, '12:16:48' if transform < 4 else '13:48:16')

    def test_rotated_jail_is_selected_after_room_transform(self):
        item = template(256, 256)
        item['Sections'][0]['Jails'] = [
            dict(x=48, y=48, width=112, height=40, rotation=180)]
        runner = r"""
#include "roomtpl.h"
int main(int argc, char **argv) {
    RoomShapes s;
    if(argc!=2 || !roomtpl_load(argv[1])) return 1;
    if(!roomtpl_pick(0,1,1,3,0,0,&s)) return 2;
    int count=0;
    for(int i=0;i<s.nblocks;i++) count += s.blocks[i].kind==RT_PRISONER_JAIL;
    return count!=1;
}
"""
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            subprocess.run(['cc', '-I', str(HERE.parent / 'source'), str(tmp / 'test.c'),
                            str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            item['RoomTransformationsAllowed'] = [False, False, True] + [False] * 5
            data, _ = export_roomtpl.pack([[[item]]])
            (tmp / 'data').write_bytes(data)
            subprocess.run([str(tmp / 'test'), str(tmp / 'data')], check=True)

    def test_fixed_template_selection(self):
        a = template(256, 256, [(32, 48, 16, 16)])
        b = template(256, 256, [(96, 48, 16, 16)])
        a['RoomTransformationsAllowed'] = b['RoomTransformationsAllowed'] = [True] + [False] * 7
        a['DoorCode'] = [1] + [0] * 7
        b['DoorCode'] = [4] + [0] * 7
        data, _ = export_roomtpl.pack([[[a, b]]])
        runner = r'''
#include "roomtpl.h"
int main(int argc, char **argv) {
    RoomShapes s;
    if (argc != 2 || !roomtpl_load(argv[1])) return 1;
    if (!roomtpl_pick_index(0, 1, 1, 1, 0, 0, &s) || s.nblocks != 1 || s.blocks[0].x != 96) return 2;
    if (roomtpl_pick_index(0, 2, 1, 1, 0, 0, &s)) return 3;
    if (!roomtpl_pick_with_doors(0, 1, 1, 5, 0, 0, 4, &s) || s.nblocks != 1 || s.blocks[0].x != 96) return 4;
    if (roomtpl_pick_with_doors(0, 1, 1, 5, 0, 0, 5, &s)) return 5;
    roomtpl_unload(); return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'data').write_bytes(data)
            (tmp / 'test.c').write_text(runner)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'), str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(tmp / 'data')], check=True)

    def test_lower_floor_and_stairs_follow_room_rotation(self):
        item = template(256, 256)
        item['LowerFloor'] = [{'x': 40, 'y': 48, 'width': 80, 'height': 72}]
        item['Stairs'] = [{'x': 48, 'y': 104, 'width': 32, 'height': 24, 'gid': 5}]
        item['RoomTransformationsAllowed'] = [False] * 4 + [True] + [False] * 3
        data, _ = export_roomtpl.pack([[[item]]])
        runner = r'''
#include "roomtpl.h"
int main(int argc, char **argv) {
    RoomShapes s;
    if (argc != 2 || !roomtpl_load(argv[1]) || !roomtpl_pick(0, 1, 1, 3, 0, 0, &s) || s.nblocks != 2) return 1;
    RtRect a = s.blocks[0], b = s.blocks[1];
    return !(a.kind == RT_LOWER_FLOOR && a.x == 48 && a.y == 40 && a.w == 72 && a.h == 80 &&
             b.kind == RT_STAIR_LOW_LEFT && b.x == 104 && b.y == 48 && b.w == 24 && b.h == 32);
}
'''
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / 'test.c').write_text(runner)
            (tmp / 'data').write_bytes(data)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent / 'source'),
                            str(tmp / 'test.c'), str(HERE.parent / 'source/roomtpl.c'), '-o', str(tmp / 'test')], check=True)
            subprocess.run([str(tmp / 'test'), str(tmp / 'data')], check=True)

    def test_rejects_bad_size(self):
        with self.assertRaises(ValueError):
            export_roomtpl.pack([[[template(256 * 9, 256)]], [], [], []])


if __name__ == '__main__':
    unittest.main()
