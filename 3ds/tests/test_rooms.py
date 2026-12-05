import json
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'tools'))
import build_assets  # noqa: E402

LOADER = r'''
#include "rooms.h"
#include <stdio.h>
int main(int argc, char **argv) {
	if (!rooms_load(argv[1])) { puts("load failed"); return 1; }
	const RoomData *r = rooms_get(0);
	printf("%d %d %d %d %d %d %d %d\n", rooms_count(), r->nbr[3], r->nbr[0], r->solid[0][0], r->solid[1][1], r->tiles[2][3], r->ninst, r->inst[0].x);
	return 0;
}
'''


def room(name, **extra):
    solid = [[1 if x in (0, 15) or y in (0, 13) else 0 for x in range(16)] for y in range(14)]
    tiles = [[0] * 16 for _ in range(14)]
    tiles[2][3] = 7
    return {'name': name, 'solid': solid, 'tiles': tiles, **extra}


class RoomPackingTest(unittest.TestCase):
    def test_roundtrip_through_c_loader(self):
        rooms = [room('a', neighbors={'right': 'b'}, instances=[{'type': 'enemy', 'x': 40, 'y': 50}]), room('b')]
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            (directory / 'rooms.bin').write_bytes(build_assets.pack_rooms(rooms))
            (directory / 't.c').write_text(LOADER)
            subprocess.run(['cc', '-I', str(HERE.parent / 'source'), str(directory / 't.c'),
                            str(HERE.parent / 'source' / 'rooms.c'), '-o', str(directory / 't')], check=True)
            out = subprocess.run([str(directory / 't'), str(directory / 'rooms.bin')], capture_output=True, text=True)
        self.assertEqual(out.stdout.split(), ['2', '1', '-1', '1', '0', '7', '1', '40'])

    def test_rejects_unknown_neighbor(self):
        with self.assertRaises(ValueError):
            build_assets.pack_rooms([room('a', neighbors={'up': 'missing'})])

    def test_rejects_bad_grid(self):
        bad = room('a')
        bad['solid'] = [[0]]
        with self.assertRaises(ValueError):
            build_assets.pack_rooms([bad])

    def test_loader_rejects_truncated_file(self):
        data = build_assets.pack_rooms([room('a')])[:-10]
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            (directory / 'rooms.bin').write_bytes(data)
            (directory / 't.c').write_text(LOADER)
            subprocess.run(['cc', '-I', str(HERE.parent / 'source'), str(directory / 't.c'),
                            str(HERE.parent / 'source' / 'rooms.c'), '-o', str(directory / 't')], check=True)
            out = subprocess.run([str(directory / 't'), str(directory / 'rooms.bin')], capture_output=True, text=True)
        self.assertEqual(out.returncode, 1)


class SpriteListTest(unittest.TestCase):
    def test_header_matches_sprites_txt(self):
        import re
        header = (HERE.parent / 'source' / 'sprites.h').read_text()
        names = re.findall(r'X\((\w+)\)', header.split('#define SPRITE_ENUM')[0])
        entries = build_assets.parse_sprite_list((HERE.parent / 'sprites.txt').read_text())
        self.assertEqual(names, [alias for alias, _ in entries])


class TitleWaterTest(unittest.TestCase):
    """Effect_Water (heathaze) and Effect_Pixelate act on the Water layer and the sky colour: tools/title_water.py bakes them."""
    @classmethod
    def setUpClass(cls):
        cls.export = HERE.parent.parent / '.build' / 'export'
        if not (cls.export / 'manifest.json').is_file():
            raise unittest.SkipTest('no sprite export')
        sys.path.insert(0, str(HERE.parent / 'tools'))
        import json
        import title_water
        cls.tw = title_water
        cls.manifest = json.loads((cls.export / 'manifest.json').read_text())['sprites']
        cls.baked = title_water.bake(cls.export, cls.manifest)
        cls.front = HERE.parent / 'gfx' / 'generated_front'

    def test_shipped_texture_is_the_bake(self):
        from PIL import Image
        shipped = Image.open(self.front / 'water_0.png').convert('RGBA')
        self.assertEqual(shipped.size, (400, 225))
        self.assertEqual(shipped.tobytes(), self.baked.tobytes())
        self.assertEqual(shipped.getchannel('A').getextrema(), (255, 255))

    def test_grey_twin_is_the_luma(self):
        from PIL import Image
        colour, grey = (Image.open(self.front / f'{n}_0.png').convert('RGBA') for n in ('water', 'water_grey'))
        for x, y in ((0, 0), (200, 100), (30, 175), (399, 224), (120, 190)):
            c, g = colour.getpixel((x, y)), grey.getpixel((x, y))
            self.assertEqual(g[0], g[1])
            self.assertEqual(g[1], g[2])
            self.assertLessEqual(abs(g[0] - (0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2])), 1)

    def test_flat_sky_is_untouched(self):
        # above the Water layer (y < 168) there is only Backgrounds_1: the wobble moves nothing
        for x, y in ((0, 0), (199, 80), (399, 160)):
            self.assertEqual(self.baked.getpixel((x, y))[:3], self.tw.SKY)

    def test_blocks_match_a_direct_evaluation_of_the_glsl(self):
        from PIL import Image
        noise = Image.open(self.export / 'sprites' / '_filter_heathaze_noise_sprite_0.png').convert('RGBA')
        layers = []
        for name, x, y, xs, ys, tiled in self.tw.WATER_LAYER:
            layers.append((Image.open(self.export / 'sprites' / f'{name}_0.png').convert('RGBA'), x, y, xs, ys, tiled))

        def stack(px, py):  # the colour of the Water layer over the sky at surface pixel (px, py)
            colour = self.tw.SKY
            vx, vy = (px + 0.5) / 4, (py + 0.5) / 4
            for img, x, y, xs, ys, tiled in layers:
                u, v = vx - x, vy - y
                if v < 0 or u < 0 or v >= img.height * ys or u >= img.width * xs:
                    continue
                r, g, b, a = img.getpixel((int(u) % img.width if tiled else int(u / xs), int(v / ys)))
                k = a / 255
                colour = tuple(c * k + o * (1 - k) for c, o in zip((r, g, b), colour))
            return colour

        def wobbled(px, py):  # gl_FragColor of _filter_heathaze with Distort2 only
            u = ((px + 0.5) / 64 / 10) % 1.0
            v = (((py + 0.5) / 64 / 8) + 0.028) % 1.0
            r, g = noise.getpixel((int(u * 64), int(v * 64)))[:2]
            dx, dy = (r / 255 - 0.5) * 6, (g / 255 - 0.5) * 6
            return stack(min(max(int(px + 0.5 + dx), 0), 1599), min(max(int(py + 0.5 + dy), 0), 899))

        moved = 0
        for cx, cy in ((3, 171), (40, 178), (41, 190), (77, 201), (150, 183), (212, 186), (240, 174), (399, 180), (5, 205), (90, 168)):
            taps = [wobbled(cx * 4 + i, cy * 4 + j) for j in range(4) for i in range(4)]
            want = [sum(t[c] for t in taps) / 16 for c in range(3)]
            got = self.baked.getpixel((cx if cx < 400 else 399, cy))[:3]
            for c in range(3):
                self.assertLessEqual(abs(got[c] - want[c]), 1, (cx, cy, got, want))
            plain = stack(cx * 4 + 2, cy * 4 + 2)
            moved += any(abs(got[c] - plain[c]) > 8 for c in range(3))
        self.assertGreater(moved, 0, 'the heathaze should move some of the sampled blocks')

    def test_foreground_strips_repeat(self):
        from PIL import Image
        for alias, period in (('fg_sky', 2), ('fg_trees', 16), ('fg_sky_grey', 2), ('fg_trees_grey', 16)):
            img = Image.open(self.front / f'{alias}_0.png').convert('RGBA')
            self.assertEqual(img.width, 400, alias)
            for y in range(img.height):
                for x in (0, 1, 33, 150, 399 - period):
                    self.assertEqual(img.getpixel((x, y)), img.getpixel((x + period, y)), (alias, x, y))


class TitleGreyTest(unittest.TestCase):
    """oCredits' _filter_greyscale: the grey sprites hold YUVval of the colour ones and keep their shape."""
    def test_grey_scenery_is_the_luma_of_the_colour_sprite(self):
        from PIL import Image
        export = HERE.parent.parent / '.build' / 'export' / 'sprites'
        if not export.is_dir():
            self.skipTest('no sprite export')
        names = {'fg_castle': 'sTitle_Foreground_Castle', 'fg_mountain': 'sTitle_Foreground_Mountain'}
        for alias, sprite in names.items():
            colour = Image.open(export / f'{sprite}_0.png').convert('RGBA')
            grey = Image.open(HERE.parent / 'gfx' / 'generated_front' / f'{alias}_grey_0.png').convert('RGBA')
            self.assertEqual(colour.size, grey.size)
            for c, g in zip(colour.get_flattened_data() if hasattr(colour, 'get_flattened_data') else colour.getdata(),
                            grey.get_flattened_data() if hasattr(grey, 'get_flattened_data') else grey.getdata()):
                luma = 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]
                self.assertEqual(g[0], g[1])
                self.assertEqual(g[1], g[2])
                self.assertLessEqual(abs(g[0] - luma), 1)
                self.assertEqual(g[3], c[3])


class TunicPaletteTest(unittest.TestCase):
    def test_swap_recolours_only_the_palette_rows(self):
        from PIL import Image
        palette = Image.new('RGBA', (4, 2))
        for x, (a, b) in enumerate([((57, 148, 107, 255), (66, 222, 115, 255)), ((0, 99, 214, 255), (140, 165, 239, 255)),
                                    ((189, 16, 33, 255), (247, 90, 140, 255)), ((171, 160, 0, 255), (255, 242, 0, 255))]):
            palette.putpixel((x, 0), a)
            palette.putpixel((x, 1), b)
        sheet = Image.new('RGBA', (4, 1))
        sheet.putpixel((0, 0), (57, 148, 107, 255))   # tunic shade
        sheet.putpixel((1, 0), (66, 222, 115, 255))   # tunic highlight
        sheet.putpixel((2, 0), (58, 148, 107, 255))   # one unit off still matches, as in the shader
        sheet.putpixel((3, 0), (200, 10, 10, 255))    # anything else is left alone
        self.assertEqual(list(build_assets.tunic_swap(sheet, palette, 0).getdata()), list(sheet.getdata()))
        blue = build_assets.tunic_swap(sheet, palette, 2)
        self.assertEqual(blue.getpixel((0, 0)), (189, 16, 33, 255))
        self.assertEqual(blue.getpixel((1, 0)), (247, 90, 140, 255))
        self.assertEqual(blue.getpixel((2, 0)), (189, 16, 33, 255))
        self.assertEqual(blue.getpixel((3, 0)), (200, 10, 10, 255))
        self.assertEqual(sheet.getpixel((0, 0)), (57, 148, 107, 255))

    def test_every_character_and_tunic_has_a_sheet(self):
        sheets = {path.stem for path in (HERE.parent / 'gfx').glob('char_*.t3s')}
        self.assertEqual(sheets, {f'char_{c}_{t}' for c in range(9) for t in range(4)} - {'char_0_0'})


DUNGEONS = HERE.parent / 'romfs' / 'dungeons.bin'
TEMPLATES = HERE.parent / 'romfs' / 'roomtpl.bin'
AUDIO = HERE.parent / 'romfs' / 'audio.bin'


def game_sources(source):
    """Every pure-logic source the host tests link; main.c, audio.c and the other libctru files are left out."""
    names = ['durable_file', 'camera', 'prison', 'gem_rewards', 'game', 'keepers', 'rooms', 'save', 'dungeon', 'roomtpl', 'sfx', 'audiopack', 'ui', 'arcade', 'village_quest', 'masks', 'masks_data', 'combat', 'enemy',
             'boss', 'boss_armos', 'boss_lanmola', 'boss_moldorm', 'boss_aghanim', 'outside_data', 'users', 'title', 'front',
             'dialogue', 'credits', 'setup', 'controls', 'wallmaster', 'curse', 'light', 'map']
    return [str(source / (name + '.c')) for name in names]


class GameLogicTest(unittest.TestCase):
    def test_c_game_logic(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'game_test'
            subprocess.run(['cc', '-O2', '-Wall', '-Werror', '-I', str(source), str(HERE / 'game_test.c')] + game_sources(source) + ['-lm', '-o', str(binary)], check=True)
            args = [str(binary)] + ([str(DUNGEONS)] + ([str(TEMPLATES)] + ([str(AUDIO)] if AUDIO.is_file() else []) if TEMPLATES.is_file() else []) if DUNGEONS.is_file() else [])
            result = subprocess.run(args, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)


class CombatTablesTest(unittest.TestCase):
    def test_c_combat_tables(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'combat_test'
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(source), str(HERE / 'combat_test.c'), str(source / 'combat.c'), '-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)


class CurseLogicTest(unittest.TestCase):
    def test_c_curse_rules(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'curse_test'
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(source), str(HERE / 'curse_test.c'), str(source / 'curse.c'), '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)


class LightLogicTest(unittest.TestCase):
    def test_c_light_model(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'light_test'
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(source), str(HERE / 'light_test.c'), str(source / 'light.c'), '-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)


class UiLogicTest(unittest.TestCase):
    def test_c_ui_logic(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'ui_test'
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(source), str(HERE / 'ui_test.c')] + game_sources(source) + ['-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)


class UsersTitleTest(unittest.TestCase):
    def test_c_users_and_title(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'users_title_test'
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(source), str(HERE / 'users_title_test.c'), str(source / 'users.c'), str(source / 'durable_file.c'),
                            str(source / 'title.c'), str(source / 'setup.c'), '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)


if __name__ == '__main__':
    unittest.main()
