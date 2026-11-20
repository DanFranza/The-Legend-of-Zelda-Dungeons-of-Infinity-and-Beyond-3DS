#!/usr/bin/env python3
"""Pack the game's own sound effects and music into romfs/audio.bin.

The OGG streams live in game.droid (audio group 0) and in audiogroup1.dat (effects) and
audiogroup2.dat (music), shipped next to it in the PortMaster package. The SOND chunk maps a
sound name to its group, index and volume. ffmpeg decodes every selected stream to mono 16-bit
PCM, because the console build has no Ogg decoder; the volume from SOND is baked in.

  python3 tools/export_audio.py ../.build/port/apk/assets romfs/audio.bin

The selection comes from audio.txt. Format (little endian), read by source/audiopack.c:
  "DOIA" u16 version(1) u16 sfxCount u16 musicCount u16 0
  per sound (effects first, then music): u32 sampleRate u32 sampleCount u32 byteOffset
  samples: signed 16-bit mono, byteOffset counts from the start of the file
"""
import argparse
import json
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from extract_game import Game  # noqa: E402
import export_arcade  # noqa: E402

SFX_RATE = 22050
MUSIC_RATE = 16000
SFX_SECONDS = 4
MUSIC_SECONDS = 120


def parse_list(path):
    sounds = {'sfx': [], 'music': []}
    for line in Path(path).read_text().splitlines():
        line = line.split('#')[0].strip()
        if not line:
            continue
        kind, alias, name = line.split()
        sounds[kind].append((alias, name))
    return sounds


def audo_streams(data):
    """The OGG blobs of a FORM file's AUDO chunk."""
    if data[:4] != b'FORM':
        raise ValueError('not a GameMaker FORM file')
    offset = 8
    while offset + 8 <= len(data):
        tag, size = struct.unpack_from('<4sI', data, offset)
        if tag == b'AUDO':
            base = offset + 8
            count = struct.unpack_from('<I', data, base)[0]
            offsets = struct.unpack_from(f'<{count}I', data, base + 4)
            streams = []
            for o in offsets:
                length = struct.unpack_from('<I', data, o)[0]
                streams.append(data[o + 4:o + 4 + length])
            return streams
        offset += 8 + size
    raise ValueError('no AUDO chunk')


def sound_table(game):
    table = {}
    for pointer in game.table('SOND'):
        name, _, _, _, _, volume, _, group, index = struct.unpack_from('<IIIIIffii', game.data, pointer)
        table[game.string(name)] = (group, index, volume)
    return table


def arcade_sound(name, table, groups):
    """The village-arcade sounds are deltas (assets/arcade-resources.zip) against the stream of the sound `source_sound`."""
    with export_arcade.open_zip() as z:
        manifest = json.loads(z.read('manifest.json'))
        volume = next(s['volume'] for s in manifest['sounds'] if s['name'] == name)
        group, index, _ = table[manifest['source_sound']]
        return export_arcade.apply_delta(groups[group][index], json.loads(z.read(name + '.json'))), volume


def decode(ogg, rate, seconds, volume, ffmpeg):
    cmd = [ffmpeg, '-v', 'error', '-i', 'pipe:0', '-t', str(seconds), '-ac', '1', '-ar', str(rate),
           '-af', f'volume={volume:.3f}', '-f', 's16le', 'pipe:1']
    done = subprocess.run(cmd, input=ogg, capture_output=True)
    if done.returncode != 0 or not done.stdout:
        raise ValueError(f'ffmpeg failed: {done.stderr.decode(errors="replace").strip()}')
    return done.stdout[:len(done.stdout) // 2 * 2]


def pack(entries):
    """entries: list of (sfx|music, rate, pcm bytes), effects first."""
    sfx = [e for e in entries if e[0] == 'sfx']
    music = [e for e in entries if e[0] == 'music']
    ordered = sfx + music
    head = 12 + 12 * len(ordered)
    out = bytearray(b'DOIA' + struct.pack('<4H', 1, len(sfx), len(music), 0))
    offset, blobs = head, bytearray()
    for _, rate, pcm in ordered:
        out += struct.pack('<3I', rate, len(pcm) // 2, offset)
        blobs += pcm
        offset += len(pcm)
    return bytes(out + blobs)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('assets', type=Path, help='folder holding game.droid, audiogroup1.dat and audiogroup2.dat')
    parser.add_argument('output', type=Path)
    parser.add_argument('--list', type=Path, default=Path(__file__).resolve().parent.parent / 'audio.txt')
    args = parser.parse_args()
    ffmpeg = shutil.which('ffmpeg')
    if not ffmpeg:
        raise ValueError('ffmpeg is required to decode the Ogg audio')
    droid = (args.assets / 'game.droid').read_bytes()
    game = Game(droid)
    groups = {0: audo_streams(droid)}
    for number in (1, 2):
        groups[number] = audo_streams((args.assets / f'audiogroup{number}.dat').read_bytes())
    table = sound_table(game)
    wanted = parse_list(args.list)
    entries = []
    for kind, rate, seconds in (('sfx', SFX_RATE, SFX_SECONDS), ('music', MUSIC_RATE, MUSIC_SECONDS)):
        for alias, name in wanted[kind]:
            if name in table:
                group, index, volume = table[name]
                ogg = groups[group][index]
            else:
                ogg, volume = arcade_sound(name, table, groups)
            entries.append((kind, rate, decode(ogg, rate, seconds, volume, ffmpeg)))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    data = pack(entries)
    args.output.write_bytes(data)
    print(f'{len(wanted["sfx"])} effects, {len(wanted["music"])} tracks, {len(data) / 1e6:.1f} MB')


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError, struct.error, IndexError) as error:
        sys.exit(f'error: {error}')
