"""Mark the generated HOME Menu icon as using stereoscopic 3D.

The devkitPro smdhtool default omits SMDH_USE_3D_EFFECT (bit 2).
See https://github.com/devkitPro/3dstools/blob/master/src/smdhtool.cpp.
"""
import struct
import sys
from pathlib import Path


def enable(path):
    path = Path(path)
    data = bytearray(path.read_bytes())
    if len(data) != 0x36C0 or data[:4] != b'SMDH' or struct.unpack_from('<H', data, 4)[0] != 0:
        raise ValueError('Expected a complete version-zero SMDH icon')
    flags = struct.unpack_from('<I', data, 0x2028)[0]
    struct.pack_into('<I', data, 0x2028, flags | (1 << 2))
    path.write_bytes(data)


if __name__ == '__main__':
    enable(sys.argv[1])
