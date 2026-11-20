#!/usr/bin/env python3
"""Turns the collision masks exported by tools/export_masks.csx into source/masks_data.c.

Usage: build_masks.py <export dir> [output .c]

Every mask is stored as an inclusive pixel box (l, t, r, b) relative to an anchor, plus the instance origin relative
to that same anchor (ax, ay) and, for the sprites GameMaker marks as precise, one bit per pixel of the box (MSB first,
rows padded to whole bytes). Sprites the port draws from their origin (Link, the sword) are anchored there; sprites it
draws centred (enemies, bosses) are anchored on their centre.
"""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

# (C name, [(sprite, frame)], anchor)
MASKS = [
    ('MASK_SWORD', [('sSword0', f) for f in range(4)], 'origin'),
    ('MASK_SWORD_UPGRADES', [(f'sSword{level}', f) for level in range(1, 6) for f in range(4)], 'origin'),
    ('MASK_ENEMY', [('sEnemy_Octorok_Down', 0), ('sEnemy_Keese_Flying', 0), ('sEnemy_Rope_Down', 0), ('sEnemy_Zol', 0), ('sEnemy_Rat_Walk_Down', 0)], 'centre'),
    ('MASK_FINAL5', [('sEnemy_Pikit', 0), ('sEnemy_Cannon', 0), ('sEnemy_Medusa', 0), ('sEnemy_Beamos', 0), ('sEnemy_MovingSpikeBlock', 0)], 'centre'),
    ('MASK_ADVANCED', [('sEnemy_Soldier_Advanced_Up', 0), ('sEnemy_Soldier_Advanced_Down', 0), ('sEnemy_Soldier_Advanced_Left', 0), ('sEnemy_Soldier_Advanced_Right', 0)], 'centre'),
    ('MASK_MACE', [('sEnemy_Soldier_Slasher_Up', 0), ('sEnemy_Soldier_Slasher_Down', 0), ('sEnemy_Soldier_Slasher_Left', 0), ('sEnemy_Soldier_Slasher_Right', 0)], 'centre'),
    ('MASK_THREE', [('sEnemy_Bubble', 0), ('sEnemy_SkeletonBody_Standing', 0), ('sEnemy_Hinox_Walk_Down', 0)], 'centre'),
    ('MASK_ZAZAK', [('sEnemy_Zazak_Up', 0), ('sEnemy_Zazak_Down', 0), ('sEnemy_Zazak_Left', 0), ('sEnemy_Zazak_Right', 0)], 'centre'),
    ('MASK_BATCH10B', [('sEnemy_Eyegore_Stand', 0), ('sEnemy_Geldman_Walk', 0), ('sEnemy_Goriya_Down', 0), ('sEnemy_Zazak_Down', 0)], 'centre'),
    ('MASK_ZIRRO', [('sEnemy_Zirro_Up', 0), ('sEnemy_Zirro_Down', 0), ('sEnemy_Zirro_Left', 0), ('sEnemy_Zirro_Right', 0)], 'zirro'),
    ('MASK_BATCH10A', [('sEnemy_Armos', 0), ('sEnemy_Leever_Walking', 0), ('sEnemy_Wizzrobe_Down', 0), ('sEnemy_Kodongo_Walk_Down', 0), ('sEnemy_Helmasaur_Down', 0)], 'centre'),
    ('MASK_BATCH5', [('sEnemy_SnapDragon_Up', 0), ('sEnemy_Poe', 0), ('sEnemy_Moldorm_Head', 0), ('sEnemy_BuzzBlob', 0), ('sEnemy_Bari_Walking', 0)], 'centre'),
    ('MASK_FLOATING_HEAD', [('sEnemy_FloatingHead', 0)], 'centre'),
    ('MASK_BLOB_SHOCK', [('sEnemy_BuzzBlob_Shock', 0)], 'blobshock'),
    ('MASK_NEW_ENEMIES', [('sEnemy_Gibdo_Down', 0), ('sEnemy_Buzz_Down', 0), ('sEnemy_Ropa', 0), ('sEnemy_Tektite_Standing', 0), ('sEnemy_HardhatBeetle', 0)], 'centre'),
    ('MASK_HOARDER', [('sEnemy_Hoarder', 0)], 'centre'),
    ('MASK_POPO', [('sEnemy_Popo', 0)], 'centre'),
    ('MASK_CRAB', [('sEnemy_Crab', 0)], 'centre'),
    ('MASK_SOLDIER', [('sEnemy_Soldier_Simple_Up', 0), ('sEnemy_Soldier_Simple_Down', 0), ('sEnemy_Soldier_Simple_Left', 0), ('sEnemy_Soldier_Simple_Right', 0)], 'centre'),
    ('MASK_ARMOS', [('sBoss_Armos', 0)], 'centre'),
    ('MASK_AGHANIM', [('sBoss_Aghanim_Down', 0), ('sBoss_Aghanim_Up', 0)], 'centre'),
    ('MASK_LANMOLA', [('sBoss_Lanmola_Head', 0), ('sBoss_Lanmola_Body', 0), ('sBoss_Lanmola_Tail', 0)], 'centre'),
    ('MASK_MOLDORM', [('sBoss_Moldorm_Head', 0), ('sBoss_Moldorm_Body_Large', 0), ('sBoss_Moldorm_Tail', 0)], 'centre'),
    ('MASK_LINK_HIT', [('sLink_HitBox', 0)], 'origin'),
    ('MASK_POT', [('sPot', 0)], 'origin'),
    ('MASK_BEAM', [('sSwordBeam', 0)], 'centre'),
]
# Directions of one enemy sprite share a mask; the port draws all of them with the same table entry.
SAME_AS = {
    'sEnemy_Wizzrobe_Down': ['sEnemy_Wizzrobe2_Down'],
    'sEnemy_Kodongo_Walk_Down': ['sEnemy_Kodongo_Shoot_Down'],
    'sEnemy_SnapDragon_Up': ['sEnemy_SnapDragon_Down'],
    'sEnemy_Bari_Walking': ['sEnemy_Bari_Shock'],
    'sEnemy_Gibdo_Down': ['sEnemy_Gibdo_Up', 'sEnemy_Gibdo_Left', 'sEnemy_Gibdo_Right'],
    'sEnemy_Buzz_Down': ['sEnemy_Buzz_Up', 'sEnemy_Buzz_Left', 'sEnemy_Buzz_Right'],
    'sEnemy_Tektite_Standing': ['sEnemy_Tektite_Jumping'],
    'sEnemy_Octorok_Down': ['sEnemy_Octorok_Up', 'sEnemy_Octorok_Left', 'sEnemy_Octorok_Right'],
    'sEnemy_Rope_Down': ['sEnemy_Rope_Up', 'sEnemy_Rope_Left', 'sEnemy_Rope_Right'],
    'sEnemy_Rat_Walk_Down': ['sEnemy_Rat_Walk_Up', 'sEnemy_Rat_Walk_Left', 'sEnemy_Rat_Walk_Right', 'sEnemy_Rat_Stand_Up',
                             'sEnemy_Rat_Stand_Down', 'sEnemy_Rat_Stand_Left', 'sEnemy_Rat_Stand_Right'],
}


def margins(sprite):
    return sprite['left'], sprite['top'], sprite['right'], sprite['bottom']


def entry(sprite, frame, anchor):
    left, top, right, bottom = margins(sprite)
    if anchor == 'origin':
        cx, cy = sprite['ox'], sprite['oy']
    elif anchor == 'zirro':
        cx, cy = sprite['ox'], sprite['oy'] - 6
    elif anchor == 'blobshock':
        # The shocked sprite shares the original instance origin with the normal Buzz Blob.
        cx, cy = sprite['ox'], sprite['oy'] - 9
    else:
        cx, cy = sprite['w'] // 2, sprite['h'] // 2
    bits = None
    if sprite['sepmasks'] == 'Precise':
        masks = sprite['masks']
        raw = bytes.fromhex(masks[min(frame, len(masks) - 1)])
        stride = (right - left + 8) // 8
        if len(raw) != stride * (bottom - top + 1):
            raise ValueError(f"{sprite} mask has {len(raw)} bytes, expected {stride * (bottom - top + 1)}")
        bits = raw
    return {'l': left - cx, 't': top - cy, 'r': right - cx, 'b': bottom - cy, 'ax': sprite['ox'] - cx,
            'ay': sprite['oy'] - cy, 'bits': bits, 'stride': (right - left + 8) // 8}


def link_wall_entry(link):
    """Link's own sprites all carry the same box relative to his feet; check that and return it."""
    boxes = set()
    for sprite in link.values():
        left, top, right, bottom = sprite['mask']
        boxes.add((left - sprite['orig'][0], top - sprite['orig'][1], right - sprite['orig'][0], bottom - sprite['orig'][1]))
    if len(boxes) != 1:
        raise ValueError(f"Link's masks differ between sprites: {sorted(boxes)}")
    l, t, r, b = boxes.pop()
    return {'l': l, 't': t, 'r': r, 'b': b, 'ax': 0, 'ay': 0, 'bits': None, 'stride': 0}


def render(export, link):
    for base, others in SAME_AS.items():
        for name in others:
            if margins(export[name]) != margins(export[base]) or export[name]['ox'] != export[base]['ox'] or export[name]['oy'] != export[base]['oy']:
                raise ValueError(f"{name} does not share {base}'s mask")
    out = ['/* Generated by tools/build_masks.py from the exported sprite masks. Do not edit. */',
           '#include "masks.h"', '']
    tables = []
    for name, frames, anchor in MASKS:
        rows = []
        for index, (sprite, frame) in enumerate(frames):
            e = entry(export[sprite], frame, anchor)
            if e['bits'] is not None:
                label = f"{name}_BITS_{index}"
                out.append(f"static const unsigned char {label}[] = {{ " + ', '.join(f"0x{v:02x}" for v in e['bits']) + ' };')
                e['label'] = label
            else:
                e['label'] = '0'
            rows.append((sprite, e))
        tables.append((name, rows))
    link_wall = link_wall_entry(link)
    out.append('')
    for name, rows in tables:
        out.append(f"const Mask {name}[{len(rows)}] = {{")
        for sprite, e in rows:
            out.append(f"\t{{ {e['l']}, {e['t']}, {e['r']}, {e['b']}, {e['stride']}, {e['ax']}, {e['ay']}, {e['label']} }}, /* {sprite} */")
        out.append('};')
    out.append(f"const Mask MASK_LINK_WALL = {{ {link_wall['l']}, {link_wall['t']}, {link_wall['r']}, {link_wall['b']}, 0, 0, 0, 0 }}; /* every sprite built by LinkSprites_Construct */")
    return '\n'.join(out) + '\n'


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    export = json.loads((Path(argv[1]) / 'masks.json').read_text())
    export.pop('_end', None)
    link = json.loads((HERE / 'link_sprites.json').read_text())
    target = Path(argv[2]) if len(argv) > 2 else HERE.parent / 'source' / 'masks_data.c'
    target.write_text(render(export, link))
    print(f"wrote {target}")
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
