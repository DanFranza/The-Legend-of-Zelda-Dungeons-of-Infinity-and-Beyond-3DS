"""Exercise continuous controller approaches with actual door lock state."""
import subprocess
import tempfile
import unittest
from pathlib import Path
from test_rooms import game_sources
HERE = Path(__file__).resolve().parent


class DoorApproachTest(unittest.TestCase):
    def test_fractional_approaches_respect_locks_and_continue_simulation(self):
        source = HERE.parent / 'source'
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / 'doors'
            subprocess.run(['cc', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(source),
                            str(HERE / 'door_approach_test.c')] + game_sources(source)
                           + ['-lm', '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        print(result.stdout.strip())
