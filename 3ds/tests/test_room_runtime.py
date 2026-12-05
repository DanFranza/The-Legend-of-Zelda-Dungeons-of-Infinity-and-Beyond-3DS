"""Large source rooms have one live population across storage-cell boundaries."""
import subprocess
import tempfile
import unittest
from pathlib import Path
from test_rooms import DUNGEONS, TEMPLATES, game_sources

HERE = Path(__file__).resolve().parent


class RoomRuntimeTest(unittest.TestCase):
    def test_large_room_actors_projectiles_and_previews(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'room_runtime'
            subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(source),
                            str(HERE / 'room_runtime_test.c')] + game_sources(source)
                           + ['-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary), str(DUNGEONS), str(TEMPLATES)],
                                    capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        print(result.stdout.strip())
