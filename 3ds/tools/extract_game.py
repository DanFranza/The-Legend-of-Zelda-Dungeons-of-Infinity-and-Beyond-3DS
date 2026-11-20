#!/usr/bin/env python3
"""Export sprites, tilesets and room names from a GameMaker game.droid without UndertaleModTool.

Runs on macOS, Linux and Windows with Python 3.11+ and Pillow (`pip install pillow`).
Use your own copy of the game: `python3 build.py` downloads the pinned package into .build/port.zip,
and assets/game.droid inside zeldadoi.port is the input.

  python3 3ds/tools/extract_game.py game.droid assets_export

Output: sprites/<name>_<frame>.png, tilesets/<name>.png, manifest.json (sprite sizes, origins, frame counts).
Only sprite and tileset art is exported. Dungeon rooms are generated at runtime by the game's GML,
so there is no room data to convert.
"""
import argparse
import io
import json
import struct
import sys
from pathlib import Path

from PIL import Image


class Game:
    def __init__(self, data):
        if data[:4] != b'FORM' or struct.unpack_from('<I', data, 4)[0] != len(data) - 8:
            raise ValueError('not a GameMaker FORM file')
        self.data = data
        self.chunks = {}
        offset = 8
        while offset + 8 <= len(data):
            tag, size = struct.unpack_from('<4sI', data, offset)
            self.chunks[tag.decode('latin1')] = (offset + 8, size)
            offset += 8 + size
        self.textures = self.load_textures()
        self.pages = self.load_pages()

    def u32(self, offset):
        return struct.unpack_from('<I', self.data, offset)[0]

    def table(self, tag):
        start, _ = self.chunks[tag]
        return [self.u32(start + 4 + i * 4) for i in range(self.u32(start))]

    def string(self, pointer):
        length = self.u32(pointer - 4)
        return self.data[pointer:pointer + length].decode('utf-8', 'replace')

    def load_textures(self):
        images = []
        for entry in self.table('TXTR'):
            size, pointer = self.u32(entry + 8), self.u32(entry + 24)
            blob = self.data[pointer:pointer + size]
            if blob[:8] != b'\x89PNG\r\n\x1a\n':
                raise ValueError('unsupported texture encoding (only PNG pages are handled)')
            images.append(Image.open(io.BytesIO(blob)).convert('RGBA'))
        return images

    def load_pages(self):
        pages = {}
        for pointer in self.table('TPAG'):
            x, y, w, h, tx, ty, tw, th, bw, bh, texture = struct.unpack_from('<HHHHHHHHHHH', self.data, pointer)
            pages[pointer] = (x, y, w, h, tx, ty, bw, bh, texture)
        return pages

    def crop(self, pointer):
        x, y, w, h, tx, ty, bw, bh, texture = self.pages[pointer]
        canvas = Image.new('RGBA', (bw, bh), (0, 0, 0, 0))
        canvas.paste(self.textures[texture].crop((x, y, x + w, y + h)), (tx, ty))
        return canvas

    def sprites(self):
        for entry in self.table('SPRT'):
            name = self.string(self.u32(entry))
            width, height = self.u32(entry + 4), self.u32(entry + 8)
            origin = struct.unpack_from('<ii', self.data, entry + 48)
            frames = self.sprite_frames(entry)
            yield name, width, height, origin, frames

    def sprite_frames(self, entry):
        """Locate the trailing frame table: a count followed by that many TPAG pointers."""
        end = entry + 0x80
        for offset in range(entry + 0x40, end, 4):
            count = self.u32(offset)
            if 0 < count < 4096 and offset + 4 + count * 4 <= len(self.data):
                pointers = struct.unpack_from(f'<{count}I', self.data, offset + 4)
                if all(p in self.pages for p in pointers):
                    return list(pointers)
        return []

    def tilesets(self):
        for entry in self.table('BGND'):
            pointer = self.u32(entry + 16)
            if pointer in self.pages:
                yield self.string(self.u32(entry)), pointer


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('game', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    game = Game(args.game.read_bytes())
    (args.output / 'sprites').mkdir(parents=True, exist_ok=True)
    (args.output / 'tilesets').mkdir(exist_ok=True)
    manifest = {'sprites': {}, 'tilesets': []}
    for name, width, height, origin, frames in game.sprites():
        for index, pointer in enumerate(frames):
            game.crop(pointer).save(args.output / 'sprites' / f'{name}_{index}.png')
        manifest['sprites'][name] = {'width': width, 'height': height, 'origin': origin, 'frames': len(frames)}
    for name, pointer in game.tilesets():
        game.crop(pointer).save(args.output / 'tilesets' / f'{name}.png')
        manifest['tilesets'].append(name)
    (args.output / 'manifest.json').write_text(json.dumps(manifest, indent=1))
    frames = sum(s['frames'] for s in manifest['sprites'].values())
    print(f"{len(manifest['sprites'])} sprites ({frames} frames), {len(manifest['tilesets'])} tilesets")


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError, struct.error) as error:
        sys.exit(f'error: {error}')
