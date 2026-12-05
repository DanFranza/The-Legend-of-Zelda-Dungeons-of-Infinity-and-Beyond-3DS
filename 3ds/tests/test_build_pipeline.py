"""Check release rejection paths and real production/diagnostic isolation."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import unittest

NATIVE = Path(__file__).resolve().parents[1]
TOOLS = NATIVE / 'tools'
sys.path.insert(0, str(TOOLS))
from atlas_paths import validate
from native_release import verify_artifacts


class BuildPipelineTest(unittest.TestCase):
    def test_atlases_are_local_and_external_paths_are_refused(self):
        self.assertGreater(validate(NATIVE / 'gfx'), 8000)
        with tempfile.TemporaryDirectory() as name:
            path = Path(name)
            (path / 'test.t3s').write_text('--atlas\n"../outside.png"\n')
            with self.assertRaises(ValueError):
                validate(path)

    def test_packages_reject_wrong_identity_version_and_diagnostic_markers(self):
        with tempfile.TemporaryDirectory() as name:
            path = Path(name); romfs = path / 'romfs'; romfs.mkdir()
            room = b'room-template-verification'; dungeon = b'dungeon-data-verification'
            (romfs / 'roomtpl.bin').write_bytes(room); (romfs / 'dungeons.bin').write_bytes(dungeon)
            icon = bytearray(0x36C0); icon[:4] = b'SMDH'; struct.pack_into('<I', icon, 0x2028, 0x145)
            data = bytearray(64); data[:4] = b'3DSX'
            struct.pack_into('<III', data, 32, 64, len(icon), 64 + len(icon))
            data += icon + room + dungeon
            cia = bytearray(0x400)
            struct.pack_into('<IHHIIIIQ', cia, 0, 0x40, 0, 0, 0, 0, 0x300, 0, 0)
            struct.pack_into('>H', cia, 0x40 + 0x1DC, 13)
            ncch = 0x340
            cia += bytearray(ncch + 0x220 - len(cia))
            cia[ncch + 0x100:ncch + 0x104] = b'NCCH'
            struct.pack_into('<Q', cia, ncch + 0x118, 0x000400000D013E00)
            struct.pack_into('<I', cia, ncch + 0x21C, 0x40000)
            exefs = ncch + 3 * 512
            struct.pack_into('<I', cia, ncch + 0x1A0, 3)
            cia += bytearray(exefs + 512 - len(cia))
            cia[exefs:exefs + 8] = b'icon\0\0\0\0'
            struct.pack_into('<II', cia, exefs + 8, 0, len(icon))
            cia += icon + room + dungeon
            (path / 'doi3ds.smdh').write_bytes(icon)
            (path / 'doi3ds.3dsx').write_bytes(data)
            (path / 'doi3ds.cia').write_bytes(cia)
            self.assertEqual(verify_artifacts(path, 13, romfs)['title_version'], 13)
            with self.assertRaisesRegex(ValueError, 'title version'):
                verify_artifacts(path, 12, romfs)
            (path / 'doi3ds.3dsx').write_bytes(data + b'quads_peak')
            with self.assertRaisesRegex(ValueError, 'Diagnostic marker'):
                verify_artifacts(path, 13, romfs)
            (path / 'doi3ds.3dsx').write_bytes(data)
            struct.pack_into('<Q', cia, ncch + 0x118, 0x000400000BAD0000)
            (path / 'doi3ds.cia').write_bytes(cia)
            with self.assertRaisesRegex(ValueError, 'Title ID'):
                verify_artifacts(path, 13, romfs)

    def test_profile_switches_and_rapid_flag_changes_rebuild_real_arm_objects(self):
        sdk = Path(os.environ.get('DEVKITPRO', '/opt/devkitpro'))
        arm = Path(os.environ.get('DEVKITARM', str(sdk / 'devkitARM')))
        if not (arm / 'bin/arm-none-eabi-gcc').is_file():
            self.skipTest('devkitARM unavailable; exercised by the native ARM CI job')
        with tempfile.TemporaryDirectory(prefix='doi-profile-smoke-') as name:
            path = Path(name); (path / 'source').mkdir(); (path / 'tools').mkdir()
            (path / 'gfx/generated_dungeon').mkdir(parents=True)
            for file in ('Makefile', 'icon.png', 'tools/build_fingerprint.py', 'tools/build_home_icon.py',
                         'tools/enable_smdh_3d.py', 'gfx/generated_dungeon/sTriforce_0.png'):
                shutil.copy2(NATIVE / file, path / file)
            shutil.copy2(path / 'gfx/generated_dungeon/sTriforce_0.png', path / 'gfx/tile.png')
            (path / 'gfx/tiny.t3s').write_text('--atlas\n--format rgba8\n--compress none\n"tile.png"\n')
            (path / 'source/probe.c').write_text('#include "tiny.h"\nint foo(void);int main(void){return foo();}\n')
            (path / 'source/helper.c').write_text('int foo(void){return 0;}\n')
            env = os.environ.copy(); env.update(DEVKITPRO=str(sdk), DEVKITARM=str(arm))
            env['PATH'] += ':' + str(sdk / 'tools/bin') + ':' + str(arm / 'bin')
            def build(*options):
                result = subprocess.run(['make', '-C', str(path), 'ROMFS=', 'GFXBUILD=gfx-cache',
                                         '-j2', *options], env=env, text=True, capture_output=True)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            build()
            atlas_stamp = (path / 'gfx-cache/tiny.t3x').stat().st_mtime_ns
            header_stamp = (path / 'build-gfx/tiny.h').stat().st_mtime_ns
            original = hashlib.sha256((path / 'doi3ds.elf').read_bytes()).digest()
            stamp = (path / 'build/probe.o').stat().st_mtime_ns
            build()
            self.assertEqual(stamp, (path / 'build/probe.o').stat().st_mtime_ns)
            build('EXTRA_CFLAGS=-DDOI_AUTOPLAY')
            self.assertEqual(atlas_stamp, (path / 'gfx-cache/tiny.t3x').stat().st_mtime_ns)
            self.assertEqual(header_stamp, (path / 'build-gfx/tiny.h').stat().st_mtime_ns)
            self.assertFalse((path / 'build-diagnostic/tiny.h').exists())
            self.assertTrue((path / 'build-diagnostic/doi3ds.elf').is_file())
            self.assertEqual(original, hashlib.sha256((path / 'doi3ds.elf').read_bytes()).digest())
            stamp = (path / 'build-diagnostic/probe.o').stat().st_mtime_ns
            build('EXTRA_CFLAGS=-DDOI_PERF_PROBE')
            self.assertGreater((path / 'build-diagnostic/probe.o').stat().st_mtime_ns, stamp)
            build()
            self.assertEqual(original, hashlib.sha256((path / 'doi3ds.elf').read_bytes()).digest())
            # PNG dependencies are processed by the outer make, even after a profile switch.
            time.sleep(1.05)
            os.utime(path / 'gfx/tile.png', None)
            build()
            self.assertGreater((path / 'gfx-cache/tiny.t3x').stat().st_mtime_ns, atlas_stamp)
