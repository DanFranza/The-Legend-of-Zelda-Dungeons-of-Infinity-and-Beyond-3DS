#!/usr/bin/env python3
"""Recovers how the original game builds Link's sprites into tools/link_sprites.json.

`LinkSprites_Construct` fails to decompile, so the input is its bytecode listing
(UndertaleModCli `Disassemble`). The script replays the straight-line surface calls:
  surface_create(w, h) / draw_sprite_part* / draw_sprite* / sprite_create_from_surface (origin)
  / sprite_add_from_surface (next frame) / sprite_set_speed / sprite_collision_mask.
A `pushi N; dup; ... bt` loop around sprite_add_from_surface holds that frame for N frames.
Usage: extract_link_sprites.py <LinkSprites_Construct.asm> [out.json]
"""
import json
import re
import sys
from pathlib import Path

PREFIX = 'global.LinkSpr_'
KEEP = ('Stand', 'Walk', 'Sword', 'Push', 'Carrying', 'Throwing', 'PickUp', 'Hurt',
        'Boomerang', 'Bow', 'Hookshot', 'Rod', 'HoldingItem')


def parse(listing):
    lines = listing.split('\n')
    start = next(i for i, l in enumerate(lines) if l.startswith('> gml_Script_LinkSprites_Construct')) + 1
    end = next(i for i, l in enumerate(lines) if l.startswith('> gml_Script_LinkSprites_Destroy'))
    stack, env, sprites, cur, loop = [], {}, {}, None, None

    def resolve(a):
        return env.get(a[1], a) if isinstance(a, tuple) and a[0] == 'L' else a

    for raw in lines[start:end]:
        line = raw.strip()
        if not line or line.startswith(':'):
            continue
        op = line.split()[0]
        if op in ('pushi.e', 'push.l', 'push.i', 'push.e'):
            try:
                stack.append(int(line.split()[1]))
            except ValueError:
                stack.append(line.split()[1])
        elif op == 'pushloc.v':
            stack.append(('L', line.split('local.')[1]))
        elif op == 'pushglb.v':
            stack.append(('G', line.split('global.')[1]))
        elif op == 'push.v':
            stack.append(('V', line.split()[1]))
        elif op == 'dup.i':
            loop = stack[-1] if stack and isinstance(stack[-1], int) else None
        elif op in ('pop.v.i', 'pop.v.v'):
            target = line.split()[-1]
            value = stack.pop() if stack else None
            if target.startswith('local.'):
                env[target[6:]] = resolve(value)
            elif target.startswith(PREFIX) and cur is not None:
                sprites[target[len(PREFIX):]] = cur
        elif op in ('add.i.v', 'sub.i.i'):
            b, a = stack.pop(), stack.pop()
            stack.append((op, a, b))
        elif op == 'call.i':
            m = re.match(r'call\.i\s+(\S+?)\(argc=(\d+)\)', line)
            name, argc = m.group(1), int(m.group(2))
            args = [resolve(stack.pop()) for _ in range(argc)]
            if name == 'surface_create':
                env['SprW'], env['SprH'] = args[0], args[1]
                cur = {'w': args[0], 'h': args[1], 'frames': [], 'cur': []}
            elif name in ('draw_sprite_part', 'draw_sprite_part_ext', 'draw_sprite_ext', 'draw_sprite'):
                cur['cur'].append(encode(name, args))
            elif name == 'draw_clear_alpha':
                cur['cur'] = []
            elif name in ('sprite_create_from_surface', 'sprite_add_from_surface'):
                repeat = loop if (name == 'sprite_add_from_surface' and loop) else 1
                for _ in range(repeat):
                    cur['frames'].append(list(cur['cur']))
                loop = None
                if name == 'sprite_create_from_surface':
                    cur['orig'] = [args[7], args[8]]
            elif name == 'sprite_set_speed':
                cur['fps'] = args[1]
            elif name == 'sprite_collision_mask':
                cur['mask'] = args[3:7]  # left, top, right, bottom of the bounding box
            stack.append('ret')
        elif op in ('popz.v', 'popz.i'):
            if op == 'popz.i':
                loop = None
            if stack:
                stack.pop()
    return sprites


def encode(name, a):
    """Compact draw record: ['part', left, top, w, h, x, y, xscale, yscale] or ['spr', name, sub, x, y, xscale]."""
    if name == 'draw_sprite_part':
        return ['part', a[2], a[3], a[4], a[5], a[6], a[7], 1, 1]
    if name == 'draw_sprite_part_ext':
        return ['part', a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9]]
    scale = a[4] if name == 'draw_sprite_ext' else 1
    ref = a[0][1].replace('LinkSpr_', '') if isinstance(a[0], tuple) else None
    return ['spr', ref, a[1], a[2], a[3], scale]


def main():
    listing = Path(sys.argv[1]).read_text()
    out = Path(sys.argv[2] if len(sys.argv) > 2 else Path(__file__).with_name('link_sprites.json'))
    sprites = parse(listing)
    kept = {}
    for name, s in sprites.items():
        if name.split('_')[0] in KEEP:
            kept[name] = {'w': s['w'], 'h': s['h'], 'orig': s['orig'], 'fps': s.get('fps', 0),
                          'mask': s['mask'], 'frames': s['frames']}
    out.write_text(json.dumps(kept, separators=(',', ':')))
    print(f'{len(kept)} sprites -> {out}')


if __name__ == '__main__':
    main()
