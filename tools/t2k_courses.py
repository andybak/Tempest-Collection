# T2K bonus round courses: prints every ring height per bonus (^ = up arrow, v = down arrow). NOTES.md "T2K bonus round height".
# Usage: python -I tools/t2k_courses.py reference/tempest2k/src/yak.s
import re, sys
src = open(sys.argv[1], encoding='latin-1').read().splitlines()
start = next(i for i, l in enumerate(src) if l.startswith('course1:'))
cur = None; data = {}
for l in src[start:start + 420]:
    m = re.match(r'^(course\d):', l)
    if m: cur = m.group(1); data[cur] = []
    m = re.search(r'dc\.l\s+\$([0-9a-fA-F]{8})', l)
    if m and cur:
        v = int(m.group(1), 16)
        t, x, y, ty = v >> 24, (v >> 16) & 255, (v >> 8) & 255, v & 255
        sx = x - 256 if x > 127 else x; sy = y - 256 if y > 127 else y
        data[cur].append((t, sx, sy, ty))
order = ['course1','course6','course3','course2','course7','course5','course4','course8']
for n, c in enumerate(order):
    rows = data[c]
    out = [f'{sy}{"^" if ty==1 else "v" if ty==2 else ""}' for t, sx, sy, ty in rows if ty != 255]
    far = sum(1 for t, sx, sy, ty in rows if ty != 255 and abs(sy) > 47)
    print(f'bonus {n+1} ({c}): {len(out)} rings, {far} beyond +-47; y: ' + ' '.join(out))
