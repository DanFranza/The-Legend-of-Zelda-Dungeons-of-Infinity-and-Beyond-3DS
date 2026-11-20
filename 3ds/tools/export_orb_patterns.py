#!/usr/bin/env python3
"""Extract the seven fire/ice orb wave patterns from the original script."""
import ast
import re
import sys
from pathlib import Path

text = Path(sys.argv[1]).read_text()
rows = []
for index in range(7):
    match = re.search(r'Pattern\[%d\]\s*=\s*(\[\[.*?\]\]);' % index, text)
    if not match:
        raise ValueError('missing orb pattern %d' % index)
    grid = ast.literal_eval(match.group(1))
    if len(grid) != 9 or any(len(row) != 9 or any(c not in (0, 1) for c in row) for row in grid):
        raise ValueError('invalid orb pattern')
    rows.append([sum(bit << i for i, bit in enumerate(row)) for row in grid])
out = ['#ifndef ORB_PATTERN_H', '#define ORB_PATTERN_H',
       '/* Generated from oFireIceTower_Create by tools/export_orb_patterns.py. */',
       'static const unsigned short ORB_PATTERN[7][9] = {']
out += ['    { ' + ', '.join(str(n) for n in row) + ' },' for row in rows]
out += ['};', '#endif', '']
Path(sys.argv[2]).write_text('\n'.join(out))
