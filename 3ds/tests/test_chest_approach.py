"""Exercise chest input priority through actual gameplay movement and rewards."""
import subprocess
import tempfile
import unittest
from pathlib import Path
from test_rooms import game_sources
HERE=Path(__file__).resolve().parent

class ChestApproachTest(unittest.TestCase):
    def test_interaction_precedes_turning_and_movement(self):
        source=HERE.parent/'source'
        with tempfile.TemporaryDirectory() as d:
            binary=Path(d)/'chest_approach'
            subprocess.run(['cc','-O2','-Wall','-Wextra','-Werror','-I',str(source),str(HERE/'chest_approach_test.c')]+game_sources(source)+['-lm','-o',str(binary)],check=True)
            result=subprocess.run([str(binary)],capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr)
            print(result.stdout,end="")
