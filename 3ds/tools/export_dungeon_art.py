#!/usr/bin/env python3
"""Compose the original 8px wall and doorway pieces into one 3DS sprite sheet."""
import argparse
from pathlib import Path

from PIL import Image

from build_assets import ID_STRIDE, TILESET_COLUMNS, TILE_STEP

ROOT = Path(__file__).resolve().parent.parent
# Keep this ordering in sync with draw_room_edges in main.c.
WALLS = ('top', 'right', 'bottom', 'left', 'tl', 'tr', 'br', 'bl')
STATES = ('open', 'locked', 'switch', 'stairs', 'entrance', 'secret', 'crack')


def export(source, gfx):
    atlas = Image.open(source).convert('RGBA')
    images = gfx / 'generated_dungeon'
    images.mkdir(parents=True, exist_ok=True)
    files = []

    def block(out, dx, dy, sx, sy, w, h):
        for j in range(h):
            for i in range(w):
                index = (sy + j) * ID_STRIDE + sx + i
                x = index % TILESET_COLUMNS * TILE_STEP + 2
                y = index // TILESET_COLUMNS * TILE_STEP + 2
                assert x + 8 <= atlas.width and y + 8 <= atlas.height
                out.alpha_composite(atlas.crop((x, y, x + 8, y + 8)), (dx + i * 8, dy + j * 8))

    def save(out, name):
        dest = images / f'{name}.png'
        out.save(dest)
        files.append(dest.relative_to(gfx))

    for level in range(1, 14):
        y = 4 + (level - 1) * 6 if level < 13 else 70
        wx, wy = (118, 88) if level == 13 else (0, y)
        for side in range(4):
            out = Image.new('RGBA', (16, 16))
            for i in range(2):
                if side == 0:
                    block(out, 8 * i, 0, wx + 7 - i, wy + 1, 1, 2)
                elif side == 2:
                    block(out, 8 * i, 0, wx + 10 - i, wy + 2, 1, 2)
                elif side == 3:
                    block(out, 0, 8 * i, wx + 7, wy + 4 - i, 2, 1)
                else:
                    block(out, 0, 8 * i, wx + 8, wy + 1 - i, 2, 1)
            save(out, f'wall_{level}_{WALLS[side]}')
        corner = Image.new('RGBA', (24, 24))
        block(corner, 0, 0, wx, wy, 3, 3)
        for i, (degrees, x, row) in enumerate(((0, 8, 8), (270, 0, 8), (180, 0, 0), (90, 8, 0))):
            save(corner.rotate(degrees).crop((x, row, x + 16, row + 16)), f'wall_{level}_{WALLS[4 + i]}')
        for side in range(4):
            for state in STATES:
                out = Image.new('RGBA', (32, 24) if side % 2 == 0 else (24, 32))
                if state == 'crack':
                    # Secret type 0 is visible as a crack; other types keep the wall intact.
                    sx, sy = ((94, y + 4), (100, y + 4), (96, y + 4), (98, y + 4))[side]
                    dx, dy = ((8, 8), (0, 8), (8, 0), (8, 8))[side]
                    block(out, dx, dy, sx, sy, 2, 2)
                    save(out, f'door_{level}_{side}_{state}')
                    continue
                stairs = state == 'stairs' or (state == 'entrance' and not (level == 1 and side == 2))
                secret = state == 'secret'
                if state == 'entrance' and level == 1 and side == 2:
                    block(out, 8, 0, 63, 1, 2, 2)
                    block(out, 0, 0, 62, 1, 1, 2)
                    block(out, 24, 0, 65, 1, 1, 2)
                    block(out, 8, 16, 9, 8, 2, 1)
                elif side == 0:
                    block(out, 0, 0, 58 if stairs else 62 if secret else 50, y + (4 if secret else 0), 4, 1)
                    block(out, 0, 8, 98 if secret else 70, y, 1, 2)
                    block(out, 24, 8, 99 if secret else 71, y, 1, 2)
                    sx, sy = (60, y + 2) if stairs else (72, 2)
                    block(out, 8, 8, sx, sy, 2, 2)
                    if state in ('locked', 'switch'):
                        block(out, 0, 8, 86 if state == 'locked' else 70, y + (0 if state == 'locked' else 4), 4, 2)
                elif side == 2:
                    block(out, 0, 16, 58 if stairs else 62 if secret else 50, y + (0 if stairs else 5 if secret else 1), 4, 1)
                    block(out, 0, 0, 100 if secret else 72, y + 2, 1, 2)
                    block(out, 24, 0, 101 if secret else 73, y + 2, 1, 2)
                    sx, sy = (58, y + 4) if stairs else (70, 0)
                    block(out, 8, 0, sx, sy, 2, 2)
                    if state in ('locked', 'switch'):
                        block(out, 0, 0, 86 if state == 'locked' else 78, y + 4, 4, 2)
                elif side == 3:
                    block(out, 0, 0, 66 if secret else 62, y, 1, 4)
                    block(out, 8, 0, 98 if secret else 70, y + 2, 2, 1)
                    block(out, 8, 24, 98 if secret else 70, y + 3, 2, 1)
                    block(out, 8, 8, 72, 0, 2, 2)
                    if state in ('locked', 'switch'):
                        block(out, 8, 0, 90 if state == 'locked' else 78, y, 2, 4)
                else:
                    block(out, 16, 0, 67 if secret else 63, y, 1, 4)
                    block(out, 0, 0, 100 if secret else 72, y, 2, 1)
                    block(out, 0, 24, 100 if secret else 72, y + 1, 2, 1)
                    block(out, 0, 8, 70, 2, 2, 2)
                    if state in ('locked', 'switch'):
                        block(out, 0, 0, 94 if state == 'locked' else 82, y, 2, 4)
                save(out, f'door_{level}_{side}_{state}')

    # Appended after the wall/door atlas so its existing indices stay stable.
    for level in range(1, 14):
        y = 4 + (level - 1) * 6
        floor = Image.new('RGBA', (16, 16))
        block(floor, 0, 0, 44, y, 2, 2)
        save(floor, f'lower_floor_{level}')
        for q in range(4):
            dx, dy = q % 2 * 8, q // 2 * 8
            save(floor.crop((dx, dy, dx + 8, dy + 8)), f'lower_floor_{level}_{q}')
        for side in range(4):
            for short in (False, True):
                h = 24 if short else 32
                steps = Image.new('RGBA', (32, h))
                if side == 2:  # GID 8, upper end at the top
                    block(steps, 8, 0, 54, y + 2, 2, 1)
                    block(steps, 8, 8, 54, y + (4 if short else 3), 2, h // 8 - 1)
                    for dx, sx in ((0, 50), (24, 51)):
                        block(steps, dx, 0, sx, y + 2, 1, h // 8)
                else:  # GID 5, upper end at the bottom
                    block(steps, 8, 0, 56, y + 2, 2, h // 8 - 1)
                    block(steps, 8, h - 8, 56, y + 5, 2, 1)
                    for dx, sx in ((0, 52), (24, 53)):
                        block(steps, dx, 0, sx, y + 2, 1, h // 8 - 1)
                        block(steps, dx, h - 8, sx, y + 5, 1, 1)
                    if side == 1:
                        steps = steps.rotate(270, expand=True)
                    elif side == 3:
                        steps = steps.rotate(90, expand=True)
                save(steps, f'interior_stairs_{level}_{side}_{h}')

    landing = Image.new('RGBA', (16, 16))
    block(landing, 0, 0, 9, 0, 2, 2)
    save(landing, 'warp_landing')
    for frame in range(3):
        warp = source.parent.parent / 'sprites' / f'sWarp_{frame}.png'
        save(Image.open(warp).convert('RGBA'), f'warp_source_{frame}')

    for name in ('sFinalBossGate_Pole_0', 'sFinalBossGate_Pole_1', 'sFinalBossGate_Beam_0',
                 'sFinalBossGate_Beam_1', 'sFinalBossGate_Bat_0', 'sFinalBossGate_Bat_1',
                 'sItem_Crystal_0', 'sTriforce_0', 'sTreasureLarge_0', 'sItem_Key_Master_0'):
        save(Image.open(source.parent.parent / 'sprites' / f'{name}.png').convert('RGBA'), name)

    for level in range(1, 14):
        y = 4 + (level - 1) * 6
        for kind, row in enumerate((y, y + 2, y + 1)):
            rail = Image.new('RGBA', (8, 8))
            block(rail, 0, 0, 113, row, 1, 1)
            save(rail, f'rail_{level}_{kind}')

    for name in ('sPushBlock_0', 'sPushBlock_1', 'sArrowSwitch_0'):
        save(Image.open(source.parent.parent / 'sprites' / f'{name}.png').convert('RGBA'), name)

    for name, (x, y, w, h) in (('bridge_h_strip', (134, 94, 1, 4)), ('bridge_v_strip', (130, 98, 4, 1))):
        bridge = Image.new('RGBA', (32, 32))
        block(bridge, 0, 0, x, y, w, h)
        save(bridge, name)

    # Wall pieces follow Dungeon_Draw_Walls. Keep the full three rows/columns.
    for level in range(1, 14):
        wx, wy = (118, 88) if level == 13 else (0, 4 + (level - 1) * 6)
        for floor in range(2):
            sx0 = wx + floor * 17
            wall = []
            for side in range(4):
                for parity in range(2):
                    for i in range(3):
                        if side == 0:
                            sx, sy = sx0 + 7 - parity, wy + i
                        elif side == 1:
                            sx, sy = sx0 + 8 + i, wy + 1 - parity
                        elif side == 2:
                            sx, sy = sx0 + 10 - parity, wy + 2 + i
                        else:
                            sx, sy = sx0 + 6 + i, wy + 4 - parity
                        tile = Image.new('RGBA', (8, 8))
                        block(tile, 0, 0, sx, sy, 1, 1)
                        wall.append(tile)
            for corner in range(8):
                part = Image.new('RGBA', (24, 24))
                if corner < 4:
                    block(part, 0, 0, sx0, wy, 3, 3)
                    part = part.rotate((0, 270, 180, 90)[corner])
                else:
                    sx, sy = ((11, 0), (14, 0), (14, 3), (11, 3))[corner - 4]
                    block(part, 0, 0, sx0 + sx, wy + sy, 3, 3)
                for j in range(3):
                    for i in range(3):
                        wall.append(part.crop((i * 8, j * 8, i * 8 + 8, j * 8 + 8)))
            assert len(wall) == 96
            # One square sprite per theme and height. Individual tiles are
            # addressed within it; thousands of tiny atlas entries pack slowly.
            parts = Image.new('RGBA', (96, 96))
            for i, tile in enumerate(wall):
                parts.alpha_composite(tile, (8 * (i % 12), 8 * (i // 12)))
            save(parts, f'source_walls_{level}_{floor}')

    for level in range(1, 14):
        monument = Image.new('RGBA', (32, 32))
        block(monument, 0, 0, 120, 4 + (level - 1) * 6, 4, 4)
        save(monument, f'target_monument_{level}')

    for level in range(1, 14):
        platform = Image.new('RGBA', (32, 32))
        block(platform, 0, 0, 110, 4 + (level - 1) * 6, 3, 4)
        save(platform, f'altar_platform_{level}')

    (gfx / 'dungeon_art.t3s').write_text('--atlas -f rgba5551 -z auto\n' + ''.join(f'"{p.as_posix()}"\n' for p in files))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tileset', type=Path)
    parser.add_argument('--gfx', type=Path, default=ROOT / 'gfx')
    args = parser.parse_args()
    export(args.tileset, args.gfx.resolve())
