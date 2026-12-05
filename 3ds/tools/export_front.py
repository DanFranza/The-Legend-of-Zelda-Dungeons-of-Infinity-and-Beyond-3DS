#!/usr/bin/env python3
"""Builds the title, menu and outdoor art of the 3DS port.

Reads front.txt (alias, sprite[:first-last]) and the exported sprites, then writes:
  gfx/front.t3s + gfx/generated_front/*.png      title screen and menu atlas
  gfx/outside.t3s + gfx/generated_outside/*.png  the castle approach (level 0) and its rain
  source/front_sprites.h                         one entry per alias: first atlas image, frames, size, origin
  source/menu_font.h                             advance of each glyph of sFont_Menu
  source/outside_data.c                          walls, bushes, the castle gate and the Frog of the four outdoor screens

Usage: export_front.py <export dir> <data_r> [--root DIR]
"""
import argparse
import base64
import hashlib
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import outside_compose as oc  # noqa: E402
from PIL import Image  # noqa: E402
from build_assets import CHARACTERS  # noqa: E402
import title_water  # noqa: E402

COLS, ROWS, TILE = 16, 14, 16
CELL_Y = (8, 264)  # the 256-high template cells are shown in 224 pixels (roomtpl.c's Y_SHIFT)
SCREEN_W, SCREEN_H = 256, 224


def parse_list(text):
    entries = []
    for line in text.splitlines():
        line = line.split('#', 1)[0].strip()
        if not line:
            continue
        alias, source = line.split()
        first, last = None, None
        if ':' in source:
            source, span = source.split(':')
            first, last = (int(v) for v in span.split('-'))
        entries.append((alias, source, first, last))
    return entries


CONTENT_ART = Path(__file__).resolve().parents[2] / 'assets' / 'content-art.json'


def export_wallmaster(export, manifest):
    """sNovaWallmaster is a byte delta of sGemRock's first frame (assets/content-art.json, applied by src/content.csx).

    The base is the UndertaleModTool export that tools/export_arcade_base.csx writes to <export>/arcade-base.png."""
    base = (export / 'arcade-base.png').read_bytes()
    specs = sorted((s for s in json.loads(CONTENT_ART.read_text()) if s['target'] == 'sNovaWallmaster'), key=lambda s: s['frame'])
    if not specs:
        raise ValueError('assets/content-art.json has no sNovaWallmaster frames')
    for spec in specs:
        if hashlib.sha256(base).hexdigest() != spec['source_sha256']:
            raise ValueError('arcade-base.png is not the UndertaleModTool export of sGemRock')
        out = bytearray(spec['size'])
        out[:min(len(base), len(out))] = base[:len(out)]
        for offset, chunk in spec['ranges']:
            data = base64.b64decode(chunk)
            out[offset:offset + len(data)] = data
        if hashlib.sha256(out).hexdigest() != spec['sha256']:
            raise ValueError('sNovaWallmaster checksum mismatch')
        (export / 'sprites' / f"sNovaWallmaster_{spec['frame']}.png").write_bytes(out)
    width, height = specs[0]['width'], specs[0]['height']
    manifest['sNovaWallmaster'] = {'frames': len(specs), 'width': width, 'height': height, 'origin': [width // 2, height - 1]}


HUD_FONT2 = " .!?':-<>()_0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
TITLE_VERSION = '1.1.6 - VM'  # drawn at the bottom left of the original title, in sHUD_Font2 with one pixel between glyphs


def bake_version(export):
    glyphs = []
    for ch in TITLE_VERSION:
        img = Image.open(export / 'sprites' / f'sHUD_Font2_{HUD_FONT2.index(ch)}.png').convert('RGBA')
        box = img.getchannel('A').getbbox()
        glyphs.append((img, 3 if box is None else box[2]))
    width = sum(adv + 1 for _, adv in glyphs)
    out = Image.new('RGBA', (width, 5), (0, 0, 0, 0))
    x = 0
    for img, adv in glyphs:
        out.alpha_composite(img, (x, 0))
        x += adv + 1
    return out


# Room_Title lays these 16- and 2-pixel strips out with a scale of 25 and 200 across the 400-pixel view: they repeat.
TILED = {'fg_trees': 25, 'fg_sky': 200}


def write_front(export, manifest, entries, root):
    out = root / 'gfx' / 'generated_front'
    out.mkdir(parents=True, exist_ok=True)
    paths, rows, index = [], [], 0
    for alias, name, first, last in entries:
        info = manifest[name]
        first = 0 if first is None else first
        last = info['frames'] - 1 if last is None else last
        for frame in range(first, last + 1):
            path = out / f'{alias}_{frame - first}.png'
            img = Image.open(export / 'sprites' / f'{name}_{frame}.png').convert('RGBA')
            if alias.endswith('_blk'):
                img = Image.merge('RGBA', (*(Image.new('L', img.size, 0),) * 3, img.getchannel('A')))
            elif alias.endswith('_grey'):  # the YUVval of _filter_greyscale, kept apart so main.c can cross-fade it at the filter's intensity
                luma = img.convert('RGB').convert('L', matrix=(0.299, 0.587, 0.114, 0))
                img = Image.merge('RGBA', (luma, luma, luma, img.getchannel('A')))
            tiles = TILED.get(alias[:-5] if alias.endswith('_grey') else alias, 1)
            if tiles > 1:
                row = Image.new('RGBA', (img.width * tiles, img.height))
                for i in range(tiles):
                    row.paste(img, (i * img.width, 0))
                img = row
            img.save(path)
            paths.append(path)
        count = last - first + 1
        rows.append((alias, index, count, img.width, img.height, info['origin'][0], info['origin'][1]))
        index += count
    version = bake_version(export)
    version.save(out / 'version_0.png')
    paths.append(out / 'version_0.png')
    rows.append(('version', index, 1, version.width, version.height, 0, 0))
    index += 1
    water = title_water.bake(export, manifest)
    luma = water.convert('RGB').convert('L', matrix=(0.299, 0.587, 0.114, 0))
    for alias, img in (('water', water), ('water_grey', Image.merge('RGBA', (luma, luma, luma, water.getchannel('A'))))):
        img.save(out / f'{alias}_0.png')
        paths.append(out / f'{alias}_0.png')
        rows.append((alias, index, 1, img.width, img.height, 0, 0))
        index += 1
    for number, character in enumerate(CHARACTERS):  # oMenu_Create's portraits: the head, over the body at y + 8
        sheet = Image.open(export / 'sprites' / f'sLinkCharacter_{character}_0.png').convert('RGBA')
        portrait = Image.new('RGBA', (16, 24), (0, 0, 0, 0))
        portrait.alpha_composite(sheet.crop((48, 16, 64, 32)), (0, 8))
        portrait.alpha_composite(sheet.crop((16, 0, 32, 16)), (0, 0))
        portrait.save(out / f'portrait_{number}.png')
        paths.append(out / f'portrait_{number}.png')
    rows.append(('portrait', index, len(CHARACTERS), 16, 24, 0, 0))
    index += len(CHARACTERS)
    (root / 'gfx' / 'front.t3s').write_text('\n'.join(['--atlas -f rgba5551 -z auto'] + ['"'+p.relative_to(root / "gfx").as_posix()+'"' for p in paths]) + '\n')
    lines = ['/* Generated by tools/export_front.py from front.txt. Do not edit. */', '#ifndef FRONT_SPRITES_H', '#define FRONT_SPRITES_H', '',
             'enum {']
    lines += [f'	FA_{alias},' for alias, *_ in rows]
    lines += ['	FA_COUNT', '};', '', '/* first: the sprite sheet image of frame 0; the frames follow one another. */',
              'typedef struct { short first, frames, w, h, ox, oy; } FrontSprite;', '',
              'static const FrontSprite FRONT_SPRITES[FA_COUNT] = {']
    lines += [f'	{{ {first}, {count}, {w}, {h}, {ox}, {oy} }}, /* {alias} */' for alias, first, count, w, h, ox, oy in rows]
    lines += ['};', '', '#endif', '']
    (root / 'source' / 'front_sprites.h').write_text('\n'.join(lines))
    return index


def write_font(export, root):
    """GameMaker sizes a proportional sprite font glyph by the right edge of its pixels (a space keeps its own mask)."""
    for sprite, macro, header in (('sFont_Menu', 'MENU_FONT', 'menu_font.h'), ('sHUD_Font', 'HUD_FONT', 'hud_font.h')):
        advances = []
        for code in range(32, 127):
            img = Image.open(export / 'sprites' / f'{sprite}_{code - 32}.png').convert('RGBA')
            box = img.getchannel('A').getbbox()
            advances.append(4 if box is None else box[2])
        lines = [f'/* Generated by tools/export_front.py: the advance in pixels of each glyph of {sprite}, ASCII 32 to 126. */',
                 f'#ifndef {macro}_H', f'#define {macro}_H', '',
                 f'static const unsigned char {macro}_ADVANCE[{len(advances)}] = {{', '	' + ', '.join(map(str, advances)), '};', '', '#endif', '']
        (root / 'source' / header).write_text('\n'.join(lines))


def clip_wall(wall, cell):
    """The part of a template-space wall (x, y, w, h, castle) that a 256 x 224 cell shows, in the cell's own pixels; None when it misses."""
    x, y, w, h, castle = wall
    y0 = CELL_Y[cell % 2]
    left, top, right, bottom = max(x, 0), max(y, y0), min(x + w, SCREEN_W), min(y + h, y0 + SCREEN_H)
    if left >= right or top >= bottom:
        return None
    return (left, top - y0, right - left, bottom - top, castle)


def c_string(text):
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'


def write_outside(export, data_r, root):
    raw = Path(data_r).read_bytes().rstrip(b'\0')
    starts = json.loads(raw)[9][1]
    assert [t['name'] for t in starts] == ['South', 'North'], [t['name'] for t in starts]
    south, north = starts
    tiles = oc.Tiles(export / 'tilesets' / 'Tileset.png')
    # Dungeon_CreateStruct_Room puts the level 0 entrance room (the South template) below the castle room (the North one)
    composed = [(north, oc.compose(north, tiles)), (south, oc.compose(south, tiles))]
    out = root / 'gfx' / 'generated_outside'
    out.mkdir(parents=True, exist_ok=True)
    paths, walls, bushes, door, frog = [], [], [], None, None
    for index, (template, (floor, over, template_walls, template_bushes, template_door, template_frog)) in enumerate(composed):
        for half, y0 in enumerate(CELL_Y):
            cell = 2 * index + half
            for name, layer in (('floor', floor), ('over', over)):
                path = out / f'{name}{cell}.png'
                layer.image.crop((0, y0, SCREEN_W, y0 + SCREEN_H)).save(path)
                paths.append(path)
            for wall in template_walls:
                clipped = clip_wall(wall, cell)
                if clipped:
                    walls.append((cell,) + clipped)
        for x, y, bombs in sorted(template_bushes, key=lambda b: (b[1], b[0])):
            for half, y0 in enumerate(CELL_Y):
                if y0 <= y < y0 + SCREEN_H:
                    bushes.append((2 * index + half, x, y - y0, 1 if bombs else 0))
        if template_door:
            assert door is None and index == 0
            door = template_door
        if template_frog:
            assert frog is None and index == 0
            frog = template_frog
    frames = ['sBush_0', 'sBush_1', 'sCastleWallDoor_0', 'sCastleWallDoor_1', 'sRainDrop_0', 'sRainSplash_0', 'sRainSplash_1', 'sRainSplash_2', 'sLeaf_0'] + \
             [f'sBush_Destroy_0_{i}' for i in range(8)] + \
             ['sFrog_0', 'sFrog_1', 'sFrog_2', 'sShadow_Large_0', 'sRainDrop_NoLights_0', 'sRainSplash_NoLights_0', 'sRainSplash_NoLights_1', 'sRainSplash_NoLights_2']
    for name in frames:
        path = out / f'{name}.png'
        Image.open(export / 'sprites' / f'{name}.png').convert('RGBA').save(path)
        paths.append(path)
    (root / 'gfx' / 'outside.t3s').write_text('\n'.join(['--atlas -f rgba5551 -z auto'] + ['"'+p.relative_to(root / "gfx").as_posix()+'"' for p in paths]) + '\n')

    lines = ['/* Generated by tools/export_front.py from the level 0 templates of data_r. Do not edit. */',
             '#include "outside.h"', '',
             '/* The oWall boxes the four screens show: cell, x, y, width, height and the one the gate opens a way in. */',
             f'const int OUTSIDE_WALL_TOTAL = {len(walls)};',
             'const OutsideWall OUTSIDE_WALLS[] = {']
    for cell, x, y, w, h, castle in walls:
        lines.append(f'	{{ {cell}, {x}, {y}, {w}, {h}, {castle} }},')
    lines += ['};', '']
    lines += ['/* Each bush: cell, top-left corner on its screen, holds a bomb. */',
              f'const int OUTSIDE_BUSH_TOTAL = {len(bushes)};',
              'const OutsideBush OUTSIDE_BUSHES[OUTSIDE_BUSH_MAX] = {'] + [f'	{{ {c}, {x}, {y}, {b} }},' for c, x, y, b in bushes] + ['};', '']
    dx, dy, dw, dh = (int(v) for v in door)
    lines += ['/* The castle gate: cell 0, x, y, width, height. */', f'const short OUTSIDE_DOOR[5] = {{ 0, {dx}, {dy - CELL_Y[0]}, {dw}, {dh} }};', '']
    fx, fy, text = frog
    sentences = text.split('\n')
    assert CELL_Y[0] <= fy < CELL_Y[0] + SCREEN_H
    lines += ['/* The Frog: cell 0, the position of its origin on that screen, and what it says in turn. */',
              f'const OutsideFrog OUTSIDE_FROG = {{ 0, {fx}, {fy - CELL_Y[0]} }};',
              f'const int OUTSIDE_FROG_LINE_TOTAL = {len(sentences)};',
              'const char *const OUTSIDE_FROG_LINES[] = {'] + [f'	{c_string(t)},' for t in sentences] + ['};', '']
    (root / 'source' / 'outside_data.c').write_text('\n'.join(lines))
    return len(paths), len(bushes)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('export', type=Path)
    parser.add_argument('data_r', type=Path)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parent.parent)
    args = parser.parse_args()
    manifest = json.loads((args.export / 'manifest.json').read_text())['sprites']
    export_wallmaster(args.export, manifest)
    entries = parse_list((args.root / 'front.txt').read_text())
    frames = write_front(args.export, manifest, entries, args.root)
    write_font(args.export, args.root)
    outside, bushes = write_outside(args.export, args.data_r, args.root)
    print(f'{len(entries)} front sprites ({frames} images), {outside} outside images, {bushes} bushes')


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError, AssertionError) as error:
        sys.exit(f'error: {error}')
