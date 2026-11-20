import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

class VillageQuestTest(unittest.TestCase):
    def test_trade_chain_and_refusal(self):
        program = r'''
#include "village_quest.h"
int main(void) {
    VillageQuest q = { .items = VQ_BOOK };
    if (village_quest_exchange(&q,VQ_LIBRARIAN,1,0) != VQ_NO_CAPACITY || q.items != VQ_BOOK) return 1;
    if (village_quest_exchange(&q,VQ_LIBRARIAN,0,1) != VQ_EXCHANGED || q.items != VQ_MIRROR) return 2;
    if (village_quest_exchange(&q,VQ_MIRROR_LADY,0,1) != VQ_DECLINED || q.items != VQ_MIRROR) return 3;
    if (village_quest_exchange(&q,VQ_MIRROR_LADY,1,1) != VQ_EXCHANGED || q.items != VQ_MUSHROOM) return 4;
    if (village_quest_exchange(&q,VQ_POTION_KEEPER,1,1) != VQ_EXCHANGED || q.items != VQ_POWDER) return 5;
    if (village_quest_exchange(&q,VQ_TREEMAN,1,1) != VQ_UNAVAILABLE || q.items != VQ_POWDER) return 6;
    q.treeman_transformed = true;
    if (village_quest_exchange(&q,VQ_TREEMAN,1,1) != VQ_EXCHANGED || q.items != VQ_MEDALLION) return 7;
    if (village_quest_exchange(&q,VQ_KING,1,1) != VQ_EXCHANGED || q.items != VQ_TREASURE_KEY) return 8;
    if (village_quest_exchange(&q,VQ_KING,1,1) != VQ_ALREADY_DONE || q.items != VQ_TREASURE_KEY) return 9;
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory)
            (p / 'test.c').write_text(program)
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT / 'source'), str(p / 'test.c'), str(ROOT / 'source/village_quest.c'), '-o', str(p / 'test')], check=True)
            subprocess.run([str(p / 'test')], check=True)

if __name__ == '__main__':
    unittest.main()
