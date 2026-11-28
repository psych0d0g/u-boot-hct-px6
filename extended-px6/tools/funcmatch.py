#!/usr/bin/env python3
"""Function-level comparison: build (ELF + nm list) against the vendor binary.

Usage: funcmatch.py <vendor.bin> <built.bin> <nm.txt> [--list]
nm.txt: output of `nm -S --defined-only u-boot` (text symbols t/T/W).
Both binaries are read from load address TEXT_BASE. Address-dependent fields
(b/bl, b.cond, cbz/tbz, adr/adrp, add/ldr/str imm12, ldr literal) are masked,
then every function of the build is searched in the vendor binary.
Prints the share of functions/bytes found and, with --list, the missing ones.
"""
import sys, struct

TEXT_BASE = 0x200000

def mask(w):
    if (w & 0x7C000000) == 0x14000000: return w & 0xFC000000      # b, bl
    if (w & 0xFF000010) == 0x54000000: return w & 0xFF00001F      # b.cond
    if (w & 0x7E000000) == 0x34000000: return w & 0xFF00001F      # cbz/cbnz
    if (w & 0x7E000000) == 0x36000000: return w & 0xFFF8001F      # tbz/tbnz
    if (w & 0x1F000000) == 0x10000000: return w & 0x8000001F      # adr/adrp
    if (w & 0x7F800000) == 0x11000000: return w & 0xFFC003FF      # add/sub imm
    if (w & 0x3B000000) == 0x39000000: return w & 0xFFC003FF      # ldr/str imm12
    if (w & 0x3B000000) == 0x18000000: return w & 0xFF00001F      # ldr literal
    return w

def masked(d):
    n = len(d) // 4
    return struct.pack('<%dI' % n, *(mask(w) for w in struct.unpack('<%dI' % n, d[:n*4])))

def main():
    v = masked(open(sys.argv[1], 'rb').read())
    braw = open(sys.argv[2], 'rb').read()
    syms = []
    for line in open(sys.argv[3]):
        p = line.split()
        if len(p) == 4 and p[2] in 'tTW':
            a, s = int(p[0], 16), int(p[1], 16)
            if s >= 16 and a >= TEXT_BASE:
                syms.append((a, s, p[3]))
    ok = bad = okb = badb = 0
    miss = []
    for a, s, name in syms:
        off = a - TEXT_BASE
        if off + s > len(braw): continue
        f = masked(braw[off:off+s])
        pos = v.find(f)
        while pos != -1 and pos % 4:
            pos = v.find(f, pos + 1)
        if pos != -1:
            ok += 1; okb += s
        else:
            bad += 1; badb += s; miss.append((s, name))
    print(f"funcs found {ok}/{ok+bad} ({ok/(ok+bad)*100:.1f}%), bytes {okb/(okb+badb)*100:.1f}%")
    if '--list' in sys.argv:
        for s, name in sorted(miss, key=lambda x: x[1]):
            print(f"  {s:6d} {name}")

if __name__ == '__main__':
    main()
