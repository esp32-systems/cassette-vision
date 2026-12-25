#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      pd777cpp.py
#       Purpose :   Read the ROM data from a PD777 emulator rom.cpp (as in the "Epoch Cassette
#                   Vision ROMs and Emulator" pack) and write MAME format prg and pat files.
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       A PD777 rom.cpp has (the file is only read, never compiled) :
#
#           rawRom[4096]            (address, word) pairs, in the program counter's order
#           patternRom[686]         98 7x7 patterns (0x00-0x6F without the x7s and xFs),
#                                   7 rows each, bit 6 the leftmost dot
#           patternRom8[98]         14 8x7 patterns (0x70-0x7F the same), bit 7 leftmost
#           characterAttribute[]    (pattern, CHAR_BENT1/2) pairs, 0xFF ends : bent patterns
#
#       MAME's formats (hash/cassvisn_cart.xml) :
#
#           prg     0xF00 bytes : 0x780 big endian 16 bit words, by (linear) address. The
#                   7Fh of each page, which the program counter never reaches, is $FFFF.
#           pat     0x4D0 bytes : one bit stream, most significant bit first, of 128 patterns
#                   x 7 rows x 11 bits. Each row is "000" then bits 7-0, as the chip's pattern
#                   dump sends it serially (777 Design Note p.99). x7 and xF patterns are 0.
#
#       Usage : pd777cpp.py <rom.cpp> <output stem>     writes <stem>.prg, <stem>.pat and
#                                                       <stem>.bent (the bent pattern list)
#
# *******************************************************************************************

import re
import sys
import zlib


def readArrays(text):
    """Return each array's numbers (comments removed), by name."""
    text = re.sub(r"//[^\n]*", "", text)
    arrays = {}
    for m in re.finditer(r"PD777::(\w+)\s*\[[^\]]*\]\s*=\s*\{(.*?)\};", text, re.S):
        values = []
        for token in re.findall(r"0b[01]+|0x[0-9A-Fa-f]+|\d+|CHAR_BENT1|CHAR_BENT2", m.group(2)):
            if token == "CHAR_BENT1":
                values.append(4)
            elif token == "CHAR_BENT2":
                values.append(8)
            else:
                values.append(int(token, 0))
        arrays[m.group(1)] = values
    return arrays


def realPatterns(first, last):
    """The pattern numbers that exist (not x7 or xF) from first to last."""
    return [p for p in range(first, last + 1) if (p & 7) != 7]


def convert(text):
    a = readArrays(text)
    raw = a["rawRom"]
    words = [0xFFFF if (a & 0x7F) == 0x7F else 0 for a in range(0x780)]
    for i in range(0, len(raw) - 1, 2):
        address, word = raw[i], raw[i + 1]
        if address < 0x780 and (address & 0x7F) != 0x7F:
            words[address] = word & 0xFFF
    prg = b"".join(w.to_bytes(2, "big") for w in words)                         # (12 bits, or $FFFF)

    rows = [[0] * 7 for _ in range(128)]                                            # 8 bit rows, bit 7 leftmost
    p7, p8 = a["patternRom"], a["patternRom8"]
    for n, p in enumerate(realPatterns(0x00, 0x6F)):
        rows[p] = [p7[n * 7 + r] & 0x7F for r in range(7)]
    for n, p in enumerate(realPatterns(0x70, 0x7F)):
        rows[p] = [p8[n * 7 + r] & 0xFF for r in range(7)]
    bits = "".join(format(rows[p][r], "011b") for p in range(128) for r in range(7))
    pat = int(bits, 2).to_bytes(len(bits) // 8, "big")

    attr = a.get("characterAttribute", [])
    bent = []
    for i in range(0, len(attr) - 1, 2):
        if attr[i] == 0xFF:
            break
        bent.append((attr[i], attr[i + 1]))
    return prg, pat, bent


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("Usage : pd777cpp.py <rom.cpp> <output stem>")
    prg, pat, bent = convert(open(sys.argv[1], encoding="utf-8-sig").read())
    open(sys.argv[2] + ".prg", "wb").write(prg)
    open(sys.argv[2] + ".pat", "wb").write(pat)
    with open(sys.argv[2] + ".bent", "w") as f:
        for p, kind in bent:
            f.write("%02X %d\n" % (p, 1 if kind == 4 else 2))
    print("%s : prg %08x pat %08x, %d bent" % (sys.argv[1], zlib.crc32(prg), zlib.crc32(pat), len(bent)))
