#!/usr/bin/env python3
"""fdiff.py <vendor.dis> <built.dis> <map.txt> <function>...
Disassembly diff build vs vendor, addresses/immediates normalised.
.dis = objdump output without indentation ("addr:\thex\tinsn")."""
import sys, re, difflib
def load(p):
    d = {}
    for l in open(p):
        m = re.match(r'\s*([0-9a-f]+):\t[0-9a-f ]+\t(.*)', l)
        if m: d[int(m.group(1), 16)] = m.group(2)
    return d
def norm(s):
    s = re.sub(r'\s+//.*', '', s)
    s = re.sub(r'[0-9a-f]+ <[^>]*>', 'ADDR', s)
    s = re.sub(r'0x[0-9a-f]+', 'ADDR', s)
    return re.sub(r'\s+', ' ', s).strip()
V, B = load(sys.argv[1]), load(sys.argv[2])
rows = [l.split() for l in open(sys.argv[3])]
vstarts = sorted({int(r[2].lstrip('~'), 16) for r in rows})
import bisect
for f in sys.argv[4:]:
    r = next(r for r in rows if r[3] == f)
    ba, bs, va = int(r[0], 16), int(r[1]), int(r[2].lstrip('~'), 16)
    ve = vstarts[bisect.bisect_right(vstarts, va)]
    b = [norm(B[a]) for a in range(ba, ba + bs, 4) if a in B]
    v = [norm(V[a]) for a in range(va, ve, 4) if a in V]
    print(f"### {f} built 0x{ba:x}+{bs} vendor 0x{va:x}+{ve-va}")
    for l in difflib.unified_diff(b, v, 'built', 'vendor', n=2, lineterm=''):
        print(l)
