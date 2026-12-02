import subprocess
import tempfile
import unittest
from pathlib import Path

from test_rooms import game_sources

HERE = Path(__file__).resolve().parent


class PrisonFidelityTest(unittest.TestCase):
    def test_source_models_floors_and_save(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'prison_test'
            subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(source),
                            str(HERE / 'prison_fidelity_test.c')] + game_sources(source)
                           + ['-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary), str(HERE.parent / 'romfs/dungeons.bin'),
                                     str(HERE.parent / 'romfs/roomtpl.bin')], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        print(result.stdout.strip())
