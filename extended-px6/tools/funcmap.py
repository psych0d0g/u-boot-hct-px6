#!/usr/bin/env python3
"""Map functions of the build to addresses in the vendor binary.
Usage: funcmap.py <vendor.bin> <built.bin> <nm.txt>
Output per function: built_addr size vendor_addr|~guess name (gaps estimated from neighbours)."""
import sys
sys.path.insert(0, __import__('os').path.dirname(__file__))
from funcmatch import masked, TEXT_BASE
v = masked(open(sys.argv[1], 'rb').read())
b = open(sys.argv[2], 'rb').read()
syms = sorted({(int(p[0],16), int(p[1],16), p[3]) for p in (l.split() for l in open(sys.argv[3]))
               if len(p) == 4 and p[2] in 'tTW' and int(p[0],16) >= TEXT_BASE and int(p[1],16) >= 4})
prev_end = None
for a, s, n in syms:
    off = a - TEXT_BASE
    f = masked(b[off:off+s])
    pos = v.find(f); hits = []
    while pos != -1 and len(hits) < 3:
        if pos % 4 == 0: hits.append(pos)
        pos = v.find(f, pos + 1)
    if hits and s >= 16:
        # take the hit closest to the expected position
        exp = prev_end if prev_end is not None else hits[0]
        h = min(hits, key=lambda x: abs(x - exp))
        print(f"{a:08x} {s:6d} {h+TEXT_BASE:08x} {n}")
        prev_end = h + s
    else:
        g = prev_end if prev_end is not None else 0
        print(f"{a:08x} {s:6d} ~{g+TEXT_BASE:07x} {n}")
        prev_end = g + s
