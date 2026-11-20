import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT / 'tools'))
import gml_review  # noqa: E402
import review_data as data  # noqa: E402

DUMP = ROOT.parent / '.build' / 'dump'


class ReviewTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.inv = gml_review.load_inventory()

    def test_every_entry_is_classified(self):
        self.assertEqual(gml_review.problems(self.inv), [])

    def test_report_is_current(self):
        self.assertEqual(gml_review.REPORT.read_text(), gml_review.render(self.inv),
                         'run python3 tools/gml_review.py')

    def test_notes_and_statuses(self):
        for table in (data.FILES, data.FUNCS):
            for key, (status, symbol, note) in table.items():
                self.assertIn(status, data.STATUSES, key)
                self.assertTrue(note.strip(), key)
        for pattern, status, symbol, note in data.OBJECTS + data.PATCH:
            self.assertIn(status, data.STATUSES, pattern)
            self.assertTrue(note.strip(), pattern)

    def test_inventory_size(self):
        self.assertEqual(sum(len(v) for v in self.inv['files'].values()), 588)

    def test_read_functions_are_not_scan_defaults(self):
        for func in data.READ | data.PARTIAL:
            self.assertIn(func, data.FUNCS, func)

    @unittest.skipUnless(DUMP.exists(), 'decompiled dump not present')
    def test_inventory_matches_dump(self):
        self.assertEqual(gml_review.scan_dump(DUMP), self.inv)


if __name__ == '__main__':
    unittest.main()
