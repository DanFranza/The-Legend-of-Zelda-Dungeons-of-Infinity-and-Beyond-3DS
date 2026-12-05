#!/usr/bin/env python3
"""Convert an asset export (see tools/export_assets.csx) into 3DS romfs data.

Input directory:
  rooms.json        (optional) {"rooms": [{"name", "neighbors": {"up","down","left","right"},
                     "solid": 14x16 grid of 0/1, "tiles": 14x16 grid of tile ids,
                     "instances": [{"type": "enemy", "x", "y"}]}]}
  sprites/*.png     one PNG per sprite frame (written by extract_game.py)

Output:
  romfs/rooms.bin       binary rooms read by source/rooms.c
  gfx/sprites.t3s       atlas description for tex3ds (run `make`)
"""
import os
import shutil
import argparse
import json
import struct
import sys
from pathlib import Path

COLS, ROWS, MAX_INST = 16, 14, 64
INSTANCE_TYPES = {'enemy': 1}
DIRECTIONS = ('up', 'down', 'left', 'right')


def grid(room, key, fill=None):
    data = room.get(key)
    if data is None and fill is not None:
        return [[fill] * COLS for _ in range(ROWS)]
    if not isinstance(data, list) or len(data) != ROWS or any(len(row) != COLS for row in data):
        raise ValueError(f"room {room['name']!r}: {key} must be {ROWS} rows of {COLS} values")
    return data


def pack_rooms(rooms):
    names = {room['name']: index for index, room in enumerate(rooms)}
    if len(names) != len(rooms):
        raise ValueError('duplicate room names')
    if len(rooms) > 0xFFFF:
        raise ValueError('too many rooms')
    out = bytearray(b'DOIR' + struct.pack('<HH', 1, len(rooms)))
    for room in rooms:
        neighbors = room.get('neighbors', {})
        for direction in DIRECTIONS:
            target = neighbors.get(direction)
            if target is not None and target not in names:
                raise ValueError(f"room {room['name']!r}: unknown neighbor {target!r}")
            out += struct.pack('<h', -1 if target is None else names[target])
        solid = grid(room, 'solid')
        tiles = grid(room, 'tiles', 0)
        out += bytes(1 if value else 0 for row in solid for value in row)
        for row in tiles:
            for value in row:
                out += struct.pack('<H', value)
        instances = room.get('instances', [])
        if len(instances) > MAX_INST:
            raise ValueError(f"room {room['name']!r}: more than {MAX_INST} instances")
        out += struct.pack('<H', len(instances))
        for inst in instances:
            kind = INSTANCE_TYPES.get(inst['type'])
            if kind is None:
                raise ValueError(f"room {room['name']!r}: unknown instance type {inst['type']!r}")
            out += struct.pack('<Hhh', kind, int(inst['x']), int(inst['y']))
    return bytes(out)


def parse_sprite_list(text):
    entries = []
    for line in text.splitlines():
        line = line.split('#', 1)[0].strip()
        if line:
            alias, source = line.split()
            entries.append((alias, source))
    return entries


TILESET_COLUMNS = 125  # atlas columns; the game's tile ids count 156 per row, so ids are remapped
ID_STRIDE = 156
TILE_STEP = 12  # 8 px tile plus a 2 px border on each side


def tile_image(export, col, row):
    """One 8x8 tile of the tileset atlas (game tile coordinates), repeated 2x2 into a 16x16 cell."""
    from PIL import Image
    atlas = Image.open(export / 'tilesets' / 'Tileset.png').convert('RGBA')
    tile_id = row * ID_STRIDE + col
    x, y = tile_id % TILESET_COLUMNS * TILE_STEP + 2, tile_id // TILESET_COLUMNS * TILE_STEP + 2
    if x + 8 > atlas.width or y + 8 > atlas.height:
        raise ValueError(f'tile {col},{row} lies outside the tileset')
    tile = atlas.crop((x, y, x + 8, y + 8))
    cell = Image.new('RGBA', (16, 16))
    for dy in (0, 8):
        for dx in (0, 8):
            cell.paste(tile, (dx, dy))
    return cell


def resolve_sprites(export, entries, generated):
    """Return one PNG path per entry, cropping `crop:` sources into `generated`."""
    from PIL import Image
    generated.mkdir(parents=True, exist_ok=True)
    paths = []
    for alias, source in entries:
        if source.startswith('tile:'):
            _, col, row = source.split(':')
            path = generated / f'{alias}.png'
            tile_image(export, int(col), int(row)).save(path)
        elif source.startswith('ice_tower:'):
            # shd_PixelRender.DoColor with tint [0, .25, 1] and YUV weights.
            name = source.split(':', 1)[1]
            img = Image.open(export / 'sprites' / f'{name}.png').convert('RGBA')
            tint = (0.0, 0.25, 1.0)
            pivot = 0.299 * tint[0] + 0.587 * tint[1] + 0.114 * tint[2]
            def recolor(px):
                r, g, b, a = px
                lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255.0
                if lum < pivot:
                    rgb = [v * lum / pivot for v in tint]
                else:
                    k = min(1.0, (lum - pivot) / (1.0 - pivot))
                    rgb = [v + (1.0 - v) * k for v in tint]
                return tuple(max(0, min(255, round(v * 255))) for v in rgb) + (a,)
            img.putdata([recolor(px) for px in img.getdata()])
            path = generated / f'{alias}.png'
            img.save(path)
        elif source == 'charger:':
            cell = Image.new('RGBA', (32, 32))
            for y in range(4):
                for x in range(4):
                    cell.paste(tile_image(export, 36 + x, y).crop((0, 0, 8, 8)), (x * 8, y * 8))
            path = generated / f'{alias}.png'
            cell.save(path)
        elif source.startswith('bridge:'):
            # Original Dungeon_Draw_SpecialObjs_Forced: 134,94 (4 rows)
            # and 130,98 (4 columns). Each cell holds a 2-by-2 slice.
            edge = source.split(':', 1)[1]
            coords = {'htop': ((134, 94), (134, 94), (134, 95), (134, 95)),
                      'hbottom': ((134, 96), (134, 96), (134, 97), (134, 97)),
                      'vleft': ((130, 98), (131, 98), (130, 98), (131, 98)),
                      'vright': ((132, 98), (133, 98), (132, 98), (133, 98))}[edge]
            cell = Image.new('RGBA', (16, 16))
            for i, (col, row) in enumerate(coords):
                cell.paste(tile_image(export, col, row).crop((0, 0, 8, 8)), ((i % 2) * 8, (i // 2) * 8))
            path = generated / f'{alias}.png'
            cell.save(path)
        elif source.startswith('wallblock:'):
            # The original draws three 8px strips; retain the two interior strips
            # within this port's 16px cell geometry.
            edge = source.split(':', 1)[1]
            coords = {'top': ((7, 5), (6, 5), (7, 6), (6, 6)),
                      'bottom': ((10, 6), (9, 6), (10, 7), (9, 7)),
                      'left': ((7, 8), (8, 8), (7, 7), (8, 7)),
                      'right': ((8, 5), (9, 5), (8, 4), (9, 4))}[edge]
            cell = Image.new('RGBA', (16, 16))
            for i, (col, row) in enumerate(coords):
                cell.paste(tile_image(export, col, row).crop((0, 0, 8, 8)), ((i % 2) * 8, (i // 2) * 8))
            path = generated / f'{alias}.png'
            cell.save(path)
        elif source.startswith('village:'):
            path = generated.parent / 'generated_village_objects' / (source.split(':', 1)[1] + '.png')
            if not path.is_file():
                raise ValueError(f'missing village furniture {path}; run tools/export_village_furniture.py')
        elif source.startswith('palette:'):
            _, name, palette, column = source.split(':')
            sheet = Image.open(export / 'sprites' / f'{name}.png').convert('RGBA')
            colors = Image.open(export / 'sprites' / f'{palette}_0.png').convert('RGBA')
            path = generated / f'{alias}.png'
            tunic_swap(sheet, colors, int(column)).save(path)
        elif source.startswith('crop:'):
            _, name, x, y, w, h = source.split(':')
            x, y, w, h = int(x), int(y), int(w), int(h)
            sheet = Image.open(export / 'sprites' / f'{name}.png').convert('RGBA')
            path = generated / f'{alias}.png'
            sheet.crop((x, y, x + w, y + h)).save(path)
        else:
            path = generated / f'{alias}.png'
            Image.open(export / 'sprites' / f'{source}.png').convert('RGBA').save(path)
        paths.append(path)
    return paths


ANIMS = ('Stand', 'Walk', 'Sword', 'Push', 'Carrying', 'Throwing', 'PickUp', 'Hurt')
DIRS = ('Up', 'Down', 'Left', 'Right')


# The nine selectable characters in the order of global.LinkCharacterSpr (LinkSprites_Load).
CHARACTERS = ('Link', 'Girl', 'Monkey', 'Frog', 'Fox', 'Penguin', 'Rabbit', 'Wolf', 'Mouse')


TUNICS = 4  # the tunic levels (green, blue, red, yellow): the columns of sPalette_<character>


def tunic_swap(sheet, palette, tunic):
    """DoPalette of shd_PixelRender: a pixel within 0.004 of a colour of palette column 0 takes that row's colour in column `tunic`."""
    if tunic <= 0:
        return sheet
    rows = [(palette.getpixel((0, y)), palette.getpixel((tunic, y))) for y in range(palette.height)]
    rows = [(src, dst) for src, dst in rows if src != dst]
    out = sheet.copy()
    pixels = out.load()
    for y in range(out.height):
        for x in range(out.width):
            px = pixels[x, y]
            for src, dst in rows:
                if sum((a - b) ** 2 for a, b in zip(px, src)) < (0.004 * 255) ** 2:
                    pixels[x, y] = dst
                    break
    return out


def render_link_frames(export, data, character='Link', tunic=0):
    """Replays the recovered draw lists of the Link sprites on a character's sheet in a tunic colour; returns {name: [PIL images]}."""
    from PIL import Image
    sheet = Image.open(export / 'sprites' / f'sLinkCharacter_{character}_0.png').convert('RGBA')
    if tunic:
        sheet = tunic_swap(sheet, Image.open(export / 'sprites' / f'sPalette_{character}_0.png').convert('RGBA'), tunic)
    done = {}

    def render(name):
        if name in done:
            return done[name]
        spr = data[name]
        ox, oy = spr['orig']
        frames = done[name] = []
        for draws in spr['frames']:
            canvas = Image.new('RGBA', (spr['w'], spr['h']), (0, 0, 0, 0))
            for d in draws:
                if d[0] == 'part':
                    _, sx, sy, w, h, x, y, xs, ys = d
                    part = sheet.crop((sx, sy, sx + w, sy + h))
                    if xs < 0:
                        part = part.transpose(Image.FLIP_LEFT_RIGHT)
                        x -= w
                    if ys < 0:
                        part = part.transpose(Image.FLIP_TOP_BOTTOM)
                        y -= h
                    canvas.paste(part, (int(x), int(y)), part)
                else:
                    _, ref, sub, x, y, scale = d
                    src = render(ref)
                    rox, roy = data[ref]['orig']
                    img = src[min(sub, len(src) - 1)]
                    if scale < 0:
                        img = img.transpose(Image.FLIP_LEFT_RIGHT)
                        rox = img.width - rox
                    canvas.paste(img, (int(x) - rox, int(y) - roy), img)
            frames.append(canvas)
        return frames

    for name in data:
        render(name)
    return done


def write_link_frames(export, gfx, root):
    """Renders Link's frames into the atlas and writes source/link_frames.h (indices after SPR_COUNT)."""
    import hashlib
    data_file = Path(__file__).with_name('link_sprites.json')
    data = json.loads(data_file.read_text())
    rendered = render_link_frames(export, data)
    images, index, paths = [], {}, []
    (gfx / 'generated').mkdir(parents=True, exist_ok=True)
    rows = []
    for anim in ANIMS:
        for d in DIRS:
            src = anim + '_' + ('Right' if d == 'Left' else d)
            spr = data[src]
            ids = []
            for img in rendered[src]:
                key = hashlib.sha1(img.tobytes() + bytes(img.size)).hexdigest()
                if key not in index:
                    index[key] = len(images)
                    path = gfx / 'generated' / f'linkframe_{len(images)}.png'
                    img.save(path)
                    paths.append(path)
                    images.append(img)
                ids.append(index[key])
            ox = spr['w'] - spr['orig'][0] if d == 'Left' else spr['orig'][0]
            rows.append((anim, d, spr, ox, ids))
    out = ['/* Generated by tools/build_assets.py from tools/link_sprites.json. Frame ids are relative to SPR_COUNT. */',
           '#ifndef LINK_FRAMES_H', '#define LINK_FRAMES_H', '',
           'typedef struct { short w, h, ox, oy, fps, count, first; short flip; } LinkAnim;', '',
           'enum { LA_STAND, LA_WALK, LA_SWORD, LA_PUSH, LA_CARRYING, LA_THROWING, LA_PICKUP, LA_HURT, LA_COUNT };', '',
           'static const LinkAnim LINK_ANIMS[LA_COUNT][4] = {  /* dir: 0 up, 1 down, 2 left, 3 right */']
    flat, first = [], 0
    for i, (anim, d, spr, ox, ids) in enumerate(rows):
        if i % 4 == 0:
            out.append('	{')
        out.append(f'		{{ {spr["w"]}, {spr["h"]}, {ox}, {spr["orig"][1]}, {spr["fps"]}, {len(ids)}, {first}, {1 if d == "Left" else 0} }},')
        flat += ids
        first += len(ids)
        if i % 4 == 3:
            out.append('	},')
    out += ['};', '', f'static const short LINK_FRAMES[{len(flat)}] = {{', '	' + ', '.join(map(str, flat)), '};', '',
            f'#define LINK_IMAGE_COUNT {len(images)}', '', '#endif', '']
    (root / 'source' / 'link_frames.h').write_text('\n'.join(out))
    return paths


def write_character_sheets(export, gfx):
    """One atlas per character and tunic but Link's green one (that is in the main atlas): the frames in LINK_FRAMES order, loaded when it plays."""
    data = json.loads(Path(__file__).with_name('link_sprites.json').read_text())
    out = gfx / 'generated_chars'
    for index, character in enumerate(CHARACTERS):
        for tunic in range(TUNICS):
            if index == 0 and tunic == 0:
                continue
            rendered = render_link_frames(export, data, character, tunic)
            name = f'{index}_{tunic}'
            folder = out / name
            folder.mkdir(parents=True, exist_ok=True)
            paths = []
            for anim in ANIMS:
                for d in DIRS:
                    for img in rendered[anim + '_' + ('Right' if d == 'Left' else d)]:
                        path = folder / f'frame_{len(paths)}.png'
                        img.save(path)
                        paths.append(path)
            (gfx / f'char_{name}.t3s').write_text('\n'.join(['--atlas -f rgba5551 -z auto'] + ['"'+p.relative_to(gfx).as_posix()+'"' for p in paths]) + '\n')


def write_atlas(export, gfx, sprite_list=None):
    if sprite_list is not None:
        sprites = resolve_sprites(export, parse_sprite_list(sprite_list.read_text()), gfx / 'generated')
    else:
        generated = gfx / 'generated'
        generated.mkdir(parents=True, exist_ok=True)
        sprites = []
        for source in sorted((export / 'sprites').glob('*.png')):
            destination = generated / source.name
            shutil.copy2(source, destination)
            sprites.append(destination)
    if not sprites:
        return 0
    gfx.mkdir(parents=True, exist_ok=True)
    lines = ['--atlas -f rgba5551 -z auto']
    lines += ['"'+os.path.relpath(path,gfx).replace(os.sep, "/")+'"' for path in sprites]
    if sprite_list is not None and (export / 'sprites' / 'sLinkCharacter_Link_0.png').is_file():
        lines += ['"'+path.relative_to(gfx).as_posix()+'"' for path in write_link_frames(export, gfx, sprite_list.parent)]
        write_character_sheets(export, gfx)
    (gfx / 'sprites.t3s').write_text('\n'.join(lines) + '\n')
    return len(sprites)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('export', type=Path)
    parser.add_argument('--root', type=Path, default=Path(__file__).resolve().parent.parent)
    args = parser.parse_args()
    rooms_file = args.export / 'rooms.json'
    rooms = json.loads(rooms_file.read_text())['rooms'] if rooms_file.is_file() else []
    if rooms:
        romfs = args.root / 'romfs'
        romfs.mkdir(exist_ok=True)
        (romfs / 'rooms.bin').write_bytes(pack_rooms(rooms))
    sprite_list = args.root / 'sprites.txt'
    sprites = write_atlas(args.export, args.root / 'gfx', sprite_list if sprite_list.is_file() else None)
    print(f'{len(rooms)} rooms, {sprites} sprites')


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError) as error:
        sys.exit(f'error: {error}')
