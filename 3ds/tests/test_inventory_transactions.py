"""Exercise real rewards, physical inventory and Pikit interactions together."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

from test_rooms import game_sources

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent / 'source'


class InventoryTransactionsTest(unittest.TestCase):
    def test_rewards_capacity_theft_recovery_and_use(self):
        flags = ['-fsanitize=address,undefined', '-fno-omit-frame-pointer'] if os.environ.get('DOI_TEST_ASAN') else []
        with tempfile.TemporaryDirectory() as d:
            binary = Path(d) / 'inventory_transactions'
            subprocess.run(['cc', '-O1', '-g', '-Wall', '-Wextra', '-Werror'] + flags +
                           ['-I', str(SOURCE), str(HERE / 'inventory_transactions_test.c')] +
                           game_sources(SOURCE) + ['-lm', '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == '__main__':
    unittest.main()
