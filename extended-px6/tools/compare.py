#!/usr/bin/env python3
"""Compare a built u-boot.bin with the vendor binary.

Usage: compare.py <vendor.bin> <built.bin> [--strings]
Metrics:
  size      size of both files
  ident     share of identical bytes at the same offset
  blocks    share of the vendor's 32-byte blocks (4-byte grid) found anywhere in the build
  strings   strings only in the vendor / only in the build
"""
import sys, re

def strs(d, n=6):
    return set(m.group().decode() for m in re.finditer(rb'[\x20-\x7e]{%d,}' % n, d))

def main():
    v = open(sys.argv[1], 'rb').read()
    b = open(sys.argv[2], 'rb').read()
    n = min(len(v), len(b))
    same = sum(1 for i in range(n) if v[i] == b[i])
    W = 32
    bs = set(b[i:i+W] for i in range(0, len(b) - W, 4))
    tot = hit = 0
    for i in range(0, len(v) - W, W):
        blk = v[i:i+W]
        if blk.count(0) == W:
            continue
        tot += 1
        hit += blk in bs
    print(f"size vendor=0x{len(v):x} built=0x{len(b):x} diff={len(b)-len(v):+d}")
    print(f"ident {same/len(v)*100:.2f}%  blocks {hit/tot*100:.2f}% ({hit}/{tot})")
    sv, sb = strs(v), strs(b)
    print(f"strings only-vendor={len(sv-sb)} only-built={len(sb-sv)} common={len(sv&sb)}")
    if '--strings' in sys.argv:
        print("--- only vendor"); print("\n".join(sorted(sv - sb)))
        print("--- only built"); print("\n".join(sorted(sb - sv)))

if __name__ == '__main__':
    main()
