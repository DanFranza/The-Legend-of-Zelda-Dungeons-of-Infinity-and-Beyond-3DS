import re
import struct
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'tools'))
import export_audio  # noqa: E402

SOURCE = HERE.parent / 'source'


def enum_names(header, prefix, last):
    body = next(b for b in re.findall(r'enum\s*\{(.*?)\};', header, re.S) if prefix in b)
    return [n for n in re.findall(prefix + r'(\w+)', body) if n not in (last, 'NONE')]


class AudioListTest(unittest.TestCase):
    def test_list_matches_enums(self):
        wanted = export_audio.parse_list(HERE.parent / 'audio.txt')
        sfx = enum_names((SOURCE / 'sfx.h').read_text(), 'SFX_', 'COUNT')
        music = enum_names((SOURCE / 'audio.h').read_text(), 'MUS_', 'COUNT')
        self.assertEqual(sfx, [a for a, _ in wanted['sfx']])
        self.assertEqual(music, [a for a, _ in wanted['music']])

    def test_pack_layout(self):
        data = export_audio.pack([('music', 16000, b'\x03\x00' * 5), ('sfx', 22050, b'\x01\x00\x02\x00')])
        self.assertEqual(data[:4], b'DOIA')
        self.assertEqual(struct.unpack_from('<4H', data, 4), (1, 1, 1, 0))
        sfx = struct.unpack_from('<3I', data, 12)
        music = struct.unpack_from('<3I', data, 24)
        self.assertEqual(sfx, (22050, 2, 36))
        self.assertEqual(music, (16000, 5, 40))
        self.assertEqual(data[36:40], b'\x01\x00\x02\x00')

    def test_audio_streams(self):
        body = struct.pack('<I2I', 2, 28, 34) + struct.pack('<I', 2) + b'Og' + struct.pack('<I', 3) + b'Ogg'
        form = b'AUDO' + struct.pack('<I', len(body)) + body
        data = b'FORM' + struct.pack('<I', len(form)) + form
        self.assertEqual(export_audio.audo_streams(data), [b'Og', b'Ogg'])
        with self.assertRaises(ValueError):
            export_audio.audo_streams(b'FORM' + struct.pack('<I', 0))


if __name__ == '__main__':
    unittest.main()
