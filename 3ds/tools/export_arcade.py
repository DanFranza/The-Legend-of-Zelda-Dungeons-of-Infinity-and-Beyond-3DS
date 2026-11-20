#!/usr/bin/env python3
"""Rebuild the village-arcade sprites from assets/arcade-resources.zip.

The patch ships the arcade art as byte-range deltas against one frame of the original game
(`source_sprite` in manifest.json), exactly as src/arcade.csx applies them. This script applies the
same deltas and writes one PNG per frame next to the other exported sprites:

  python3 tools/export_arcade.py ../.build/export

The base frame must be the PNG that UndertaleModTool writes (the deltas are byte-exact against it), so
export it first with tools/export_arcade_base.csx (UndertaleModCli load game.droid --scripts ...) and put
it at <export>/arcade-base.png. The sha256 recorded in manifest.json is checked.
"""
import base64
import hashlib
import json
import sys
import zipfile
from pathlib import Path

ZIP = Path(__file__).resolve().parents[2] / 'assets' / 'arcade-resources.zip'


def apply_delta(base, delta):
    out = bytearray(delta['size'])
    out[:min(len(base), len(out))] = base[:len(out)]
    for offset, chunk in delta['ranges']:
        data = base64.b64decode(chunk)
        out[offset:offset + len(data)] = data
    if hashlib.sha256(out).hexdigest() != delta['sha256']:
        raise ValueError('arcade resource checksum mismatch')
    return bytes(out)


def open_zip():
    return zipfile.ZipFile(ZIP)


def export_sprites(export):
    sprites = Path(export) / 'sprites'
    with open_zip() as z:
        manifest = json.loads(z.read('manifest.json'))
        base = (Path(export) / 'arcade-base.png').read_bytes()
        if hashlib.sha256(base).hexdigest() != manifest['sprite_sha256']:
            raise ValueError('arcade-base.png is not the UndertaleModTool export of the source sprite')
        count = 0
        for item in manifest['sprites']:
            for frame in range(item['frames']):
                name = f"{item['name']}_{frame}"
                (sprites / f'{name}.png').write_bytes(apply_delta(base, json.loads(z.read(f'{name}.json'))))
                count += 1
    return count


if __name__ == '__main__':
    try:
        print(f'{export_sprites(sys.argv[1])} arcade frames')
    except (ValueError, KeyError, OSError, IndexError) as error:
        sys.exit(f'error: {error}')
