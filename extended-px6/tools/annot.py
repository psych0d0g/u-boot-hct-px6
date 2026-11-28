#!/usr/bin/env python3
"""annot.py <vendor.bin> <vendor.dis> <map.txt> <start> <end>: disassembly with resolved strings (adrp+add) and bl target names."""
import sys, re, bisect
d = open(sys.argv[1], 'rb').read()
rows = [l.split() for l in open(sys.argv[3])]
names = sorted((int(r[2].lstrip('~'), 16), r[3]) for r in rows)
keys = [a for a, _ in names]
def fname(a):
    i = bisect.bisect_right(keys, a) - 1
    return names[i][1] + ('' if names[i][0] == a else '+0x%x' % (a - names[i][0])) if i >= 0 else '?'
def cstr(a):
    o = a - 0x200000
    if 0 <= o < len(d):
        e = d.find(b'\0', o)
        s = d[o:e]
        if 0 < len(s) < 120 and all(32 <= c < 127 or c in (9, 10) for c in s):
            return repr(s.decode())
s, e = int(sys.argv[4], 16), int(sys.argv[5], 16)
page = {}
for l in open(sys.argv[2]):
    m = re.match(r'([0-9a-f]+):\t[0-9a-f]+ \t(.*)', l)
    if not m: continue
    a = int(m.group(1), 16)
    if not (s <= a < e): continue
    ins = m.group(2); note = ''
    mm = re.match(r'adrp\s+(x\d+), 0x([0-9a-f]+)', ins)
    if mm: page[mm.group(1)] = int(mm.group(2), 16)
    mm = re.match(r'add\s+(x\d+), (x\d+), #0x([0-9a-f]+)', ins)
    if mm and mm.group(2) in page:
        t = page[mm.group(2)] + int(mm.group(3), 16); note = cstr(t) or hex(t)
    mm = re.match(r'(bl|b)\s+0x([0-9a-f]+)', ins)
    if mm: note = fname(int(mm.group(2), 16))
    if a in keys: print(f"\n<{fname(a)}>")
    print(f"{a:x}: {ins}" + (f"   ; {note}" if note else ''))
