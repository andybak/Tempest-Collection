"""List every 68K call of gpurun in Tempest 2000 (reference/tempest2k/symout/yak.lst): the call's address in the
retail ROM (= remaster.cpp's Caller(): the return address - 6), the label it sits under, and the line's comment.
For native T2K's remaster capture (each submit_gpu_draw site of Frogacuda's code is given its original caller).
  python -I tools/t2k_gpurun_sites.py [--around ADDR]
"""
import re
import sys
from pathlib import Path

LST = Path(__file__).resolve().parent.parent / 'reference' / 'tempest2k' / 'symout' / 'yak.lst'
TEXT = 0x802000

def main():
    rows = []
    label = '?'
    pat = re.compile(r'^\s*\d+\s+([0-9A-F]{8})\s+\S+\s+(.*)$')
    for raw in LST.read_text(encoding='latin-1').splitlines():
        m = pat.match(raw)
        if not m:
            # a label alone on its line ("    123                          name:")
            lm = re.match(r'^\s*\d+\s+(?:[0-9A-F]{8}\s+)?([A-Za-z_.][\w.]*):', raw)
            if lm and not lm.group(1).startswith('.'):
                label = lm.group(1)
            continue
        off, rest = int(m.group(1), 16), m.group(2)
        lm = re.match(r'([A-Za-z_][\w]*):', rest)
        if lm:
            label = lm.group(1)
            rest = rest[lm.end():]
        if re.search(r'\b(jsr|bsr(\.[sw])?|jmp)\s+gpurun\b', rest):
            code, _, comment = rest.partition(';')
            rows.append((TEXT + off, label, comment.strip()))
    for a, l, c in rows:
        print(f'${a:06X}  {l:<20} {c}')
    print(f'{len(rows)} calls', file=sys.stderr)

if __name__ == '__main__':
    main()
