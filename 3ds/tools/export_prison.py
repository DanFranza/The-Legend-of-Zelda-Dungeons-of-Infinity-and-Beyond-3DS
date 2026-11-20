#!/usr/bin/env python3
"""Export prisoner bounds, origins and animation speed from the original SPRT chunk."""
import argparse
import struct
from pathlib import Path

def extract(blob):
    if blob[:4] != b'FORM' or struct.unpack_from('<I', blob, 4)[0] != len(blob)-8:
        raise ValueError('invalid GameMaker FORM')
    offset = 8
    while offset+8 <= len(blob):
        tag, size = struct.unpack_from('<4sI', blob, offset)
        if tag == b'SPRT':
            break
        offset += 8+size
    else:
        raise ValueError('SPRT missing')
    count = struct.unpack_from('<I', blob, offset+8)[0]
    sprites = {}
    for index in range(count):
        entry = struct.unpack_from('<I', blob, offset+12+index*4)[0]
        data = struct.unpack_from('<14i', blob, entry)
        name = blob[data[0]:].split(b'\0',1)[0].decode()
        if not (name.startswith('sPrisoner') and name[9:].isdigit()):
            continue
        _, width, height, left, right, bottom, top, _, _, _, _, _, ox, oy = data
        if blob[entry+56:entry+60] != b'\xff'*4:
            raise ValueError('unsupported SPRT version')
        speed, speed_type = struct.unpack_from('<fI',blob,entry+68)
        if speed_type != 0:
            raise ValueError('expected frames per second')
        frames = struct.unpack_from('<I',blob,entry+84)[0]
        sprites[int(name[9:])] = (ox, oy, frames, left-ox, top-oy, right-ox, bottom-oy, speed)
    if sorted(sprites) != list(range(14)):
        raise ValueError('expected 14 prisoners')
    return [sprites[i] for i in range(14)]

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game',type=Path)
    parser.add_argument('--out',type=Path,default=Path(__file__).resolve().parents[1]/'source'/'prison_data.h')
    args=parser.parse_args()
    rows=extract(args.game.read_bytes())
    lines=['/* Generated from game.droid SPRT by tools/export_prison.py. */',
           '#ifndef PRISON_DATA_H', '#define PRISON_DATA_H',
           'typedef struct { unsigned char ox,oy,frames; signed char l,t,r,b; float fps; } PrisonSprite;',
           'static const PrisonSprite PRISON_SPRITE[14] = {']
    lines += ['    { '+', '.join(map(str,row[:-1]))+', '+str(row[-1])+'f },' for row in rows]
    args.out.write_text('\n'.join(lines+['};','#endif','']))
    print('14 prisoner bounds and animation rates ->',args.out)

if __name__=='__main__':
    main()
