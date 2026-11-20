#!/usr/bin/env python3
"""Reconstruct static village furniture artwork from the original atlas and room data.

The tile coordinates and variant strides come from Dungeon_Draw_SpecialObjs_Forced.
The output is preparation for object-based rendering; it does not change gameplay.
"""
import argparse
import json
from pathlib import Path
from PIL import Image
from outside_compose import Tiles

# gid: atlas column, row, width and height in tiles, variant stride
SPECS = {158:(50,76,4,4,4), 159:(66,76,3,4,3), 160:(72,76,4,4,4),
         161:(80,76,6,3,0), 162:(50,80,4,6,0), 163:(58,80,4,5,0),
         164:(62,80,6,5,0), 165:(58,85,4,5,4), 166:(66,85,3,5,3),
         167:(68,81,6,4,0), 168:(58,90,4,3,4), 169:(66,90,2,3,2),
         170:(74,81,6,4,0)}

def generate(data_path, atlas_path, output):
    classes = json.loads(Path(data_path).read_bytes().rstrip(b'\0'))
    variants = set()
    for template in classes[4][1]:
        for obj in template.get('Objs', []):
            gid = int(obj.get('gid', -1))
            if gid in SPECS:
                raw = obj.get('type', '')
                style = int(raw) if raw and SPECS[gid][4] else 0
                variants.add((gid, style))
    tiles = Tiles(atlas_path)
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    for gid, style in sorted(variants):
        col, row, w, h, stride = SPECS[gid]
        image = Image.new('RGBA', (w * 8, h * 8))
        for y in range(h):
            for x in range(w):
                image.alpha_composite(tiles.tile(col + style * stride + x, row + y), (x * 8, y * 8))
        image.save(output / f'furniture_{gid}_{style}.png')
    return len(variants)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data_r')
    parser.add_argument('atlas')
    parser.add_argument('output')
    args = parser.parse_args()
    print(f'{generate(args.data_r, args.atlas, args.output)} furniture images reconstructed')
