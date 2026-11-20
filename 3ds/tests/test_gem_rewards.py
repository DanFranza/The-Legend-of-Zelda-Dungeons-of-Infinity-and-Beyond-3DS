import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class GemRewardsTest(unittest.TestCase):
    def test_original_data_and_pair_selection(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / 'gem_rewards_test'
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-std=c11', '-I', str(ROOT / 'source'),
                            str(ROOT / 'source/gem_rewards.c'), str(ROOT / 'tests/gem_rewards_test.c'), '-o', str(output)], check=True)
            subprocess.run([str(output)], check=True)

    def test_table_matches_recovered_game_when_available(self):
        dump = ROOT.parent / '.build/dump/gml_GlobalScript___Gems.gml'
        if not dump.exists():
            self.skipTest('original data dump unavailable')
        pattern = (r'global\.GemPrize\[(\d+)\]\[(\d+)\]\s*=\s*\{\s*'
                   r'Class:\s*(?:UnknownEnum\.Value_)?(\d+),\s*'
                   r'Index:\s*(?:UnknownEnum\.Value_)?(\d+),\s*Amount:\s*(\d+)\s*\}')
        reference = {tuple(map(int, item)) for item in re.findall(pattern, dump.read_text())}
        ported = {tuple(map(int, item)) for item in re.findall(
            r'\[(\d+)\]\[(\d+)\] = \{ (\d+), (\d+), (\d+) \}',
            (ROOT / 'source/gem_rewards.c').read_text())}
        self.assertEqual(len(reference), 45)
        self.assertEqual(reference, ported)


if __name__ == '__main__':
    unittest.main()
