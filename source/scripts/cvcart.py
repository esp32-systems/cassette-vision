#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      cvcart.py
#       Purpose :   Build, show and check .cvc cartridge files (documents/cartformat.md)
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       cvcart.py build <game.json> <out.cvc>     from a game description and its raw files
#       cvcart.py dump <file.cvc>                 show what is in a cartridge file
#       cvcart.py check <file.cvc> ...            check files, quietly : exit code 1 if bad
#       cvcart.py all [raw dir]                   build every source/carts/*.json, into disks/carts
#
#       A game description is JSON :
#
#           title, chip, part, year, source, author, note       (INFO and NOTE)
#           raw         base name of the raw files, in documents/reference/cartridges
#                       (or the directory given) : <raw>.prg (MAME,
#                       big endian), <raw>.pat (MAME bitstream) and <raw>.bent (PD777 list)
#           keys        { "A": [5 strobes], "B": [7 key inputs], "dpad": 0-2,
#                         "slide": bool, "gun": bool }
#           paddles     [4 dials] (optional)
#           xrepeat     [4 end columns] (optional)
#           quirks      [names] (optional)
#
#       It can be used as a module : build_cart(), read_cart().
#

import json, os, struct, sys, zlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
RAW = os.path.join(ROOT, "documents", "reference", "cartridges")

MAGIC = b"CVCART"
VERSION = 1
PROG_WORDS = 0x780
QUIRKS = { "HK_NOSKIP": 0, "MA1_LSB": 1, "A2A1_MOVE": 2, "ADD_SKIP": 3, "HA_7BIT": 4 }
DIALS = [ "none", "upper left", "lower left", "lower right", "upper right" ]


def read_mame_prg(data):
    """MAME prg (0xF00 bytes, big endian words, 7Fh slots $FFFF) -> 0x780 words."""
    if len(data) != PROG_WORDS * 2:
        raise ValueError(f"prg is {len(data):#x} bytes, not {PROG_WORDS * 2:#x}")
    words = list(struct.unpack(f">{PROG_WORDS}H", data))
    return [0 if (a & 0x7F) == 0x7F else w & 0xFFF for a, w in enumerate(words)]


def read_mame_pat(data):
    """MAME pat (0x4D0 bytes, 77 bits a pattern, 11 bits a row, MSB first) -> 1024 bytes."""
    if len(data) != 0x4D0:
        raise ValueError(f"pat is {len(data):#x} bytes, not 0x4d0")
    bit = lambda n: (data[n >> 3] >> (7 - (n & 7))) & 1
    patt = bytearray(1024)
    for p in range(128):
        if (p & 7) == 7:
            continue                                                    # ?7 and ?F don't exist.
        for r in range(7):
            v = 0
            for b in range(8):                                          # bits 7-0 of the row
                v = (v << 1) | bit(77 * p + 11 * r + 3 + b)
            patt[p * 8 + r + 1] = v if p >= 0x70 else v & 0x7F
    return bytes(patt)


def read_bent(text):
    """PD777's list, '<pattern hex> <1|2>' a line -> 16 byte bitmap."""
    bitmap = bytearray(16)
    for line in text.splitlines():
        line = line.split("#")[0].strip()
        if line:
            p = int(line.split()[0], 16)
            bitmap[p >> 3] |= 1 << (p & 7)
    return bytes(bitmap)


def prog_bytes(words):
    return struct.pack(f"<{PROG_WORDS}H", *words)


def cart_crc(prog, patt):
    return zlib.crc32(prog + patt) & 0xFFFFFFFF


def make_cart(info, prog_words, patt, bent, keys, paddles=None, xrepeat=None, quirks=0, note=None):
    """Assemble a cartridge file from its parts. info is a dict, keys a 16 byte KEYS."""
    prog = prog_bytes(prog_words)
    info = dict(info)
    info["crc"] = f"{cart_crc(prog, patt):08x}"
    text = "".join(f"{k}={v}\n" for k, v in info.items() if v is not None and v != "")
    chunks = [(b"INFO", text.encode("utf-8")), (b"PROG", prog), (b"PATT", bytes(patt)),
              (b"BENT", bytes(bent)), (b"KEYS", bytes(keys))]
    if xrepeat:
        chunks.append((b"XREP", bytes(xrepeat)))
    if paddles and any(paddles):
        chunks.append((b"PADL", bytes(paddles)))
    if quirks:
        chunks.append((b"QURK", struct.pack("<I", quirks)))
    if note:
        chunks.append((b"NOTE", note.encode("utf-8")))
    out = bytearray(MAGIC + bytes([VERSION, 0]) + struct.pack("<H", len(chunks)) + bytes(6))
    for tag, data in chunks:
        out += tag + struct.pack("<I", len(data)) + data
        if len(data) & 1:
            out += b"\0"
    return bytes(out)


def keys_chunk(k):
    a, b = k.get("A", [0] * 5), k.get("B", [7, 6, 5, 4, 3, 2, 1])
    if len(a) != 5 or len(b) != 7 or not all(0 <= x <= 4 for x in a) or not all(0 <= x <= 7 for x in b):
        raise ValueError("keys : A is 5 strobes (0-4), B is 7 key inputs (0-7)")
    flags = (k.get("dpad", 0) & 3) | (4 if k.get("slide") else 0) | (8 if k.get("gun") else 0)
    return bytes(a) + bytes(b) + bytes([flags, 0, 0, 0])


def build_cart(desc_path, raw_dir=RAW):
    """Build a cartridge from a game description (JSON) and its raw files."""
    with open(desc_path, encoding="utf-8") as f:
        d = json.load(f)
    raw = os.path.join(raw_dir, d["raw"])
    with open(raw + ".prg", "rb") as f:
        prog = read_mame_prg(f.read())
    with open(raw + ".pat", "rb") as f:
        patt = read_mame_pat(f.read())
    with open(raw + ".bent", encoding="utf-8") as f:
        bent = read_bent(f.read())
    quirks = 0
    for q in d.get("quirks", []):
        quirks |= 1 << QUIRKS[q]
    info = {k: d.get(k) for k in ("title", "chip", "part", "year", "author", "source")}
    return make_cart(info, prog, patt, bent, keys_chunk(d["keys"]), d.get("paddles"),
                     d.get("xrepeat"), quirks, d.get("note"))


def read_cart(data):
    """Read a cartridge file : a dict of tag -> bytes. Raises ValueError if it is bad."""
    if len(data) < 16 or data[:6] != MAGIC:
        raise ValueError("not a .cvc file")
    if data[6] != VERSION:
        raise ValueError(f"format version {data[6]}, this reads {VERSION}")
    count = struct.unpack_from("<H", data, 8)[0]
    pos, chunks = 16, {}
    for _ in range(count):
        if pos + 8 > len(data):
            raise ValueError("file ends inside a chunk header")
        tag = data[pos:pos + 4].decode("ascii", "replace")
        size = struct.unpack_from("<I", data, pos + 4)[0]
        if pos + 8 + size > len(data):
            raise ValueError(f"{tag} runs past the end of the file")
        if tag in chunks:
            raise ValueError(f"{tag} appears twice")
        chunks[tag] = data[pos + 8:pos + 8 + size]
        pos += 8 + size + (size & 1)
    sizes = {"PROG": PROG_WORDS * 2, "PATT": 1024, "BENT": 16, "KEYS": 16, "XREP": 4, "PADL": 4, "QURK": 4}
    for tag in ("INFO", "PROG", "PATT", "BENT", "KEYS"):
        if tag not in chunks:
            raise ValueError(f"no {tag} chunk")
    for tag, size in sizes.items():
        if tag in chunks and len(chunks[tag]) != size:
            raise ValueError(f"{tag} is {len(chunks[tag])} bytes, not {size}")
    info = parse_info(chunks["INFO"])
    if "crc" in info and int(info["crc"], 16) != cart_crc(chunks["PROG"], chunks["PATT"]):
        raise ValueError("the crc in INFO does not match PROG and PATT")
    return chunks


def parse_info(data):
    info = {}
    for line in data.decode("utf-8").splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            info[k.strip()] = v.strip()
    return info


def dump(path):
    with open(path, "rb") as f:
        chunks = read_cart(f.read())
    print(f"{path} : {', '.join(f'{t} {len(c)}' for t, c in chunks.items())}")
    for k, v in parse_info(chunks["INFO"]).items():
        print(f"  {k:8} {v}")
    words = struct.unpack(f"<{PROG_WORDS}H", chunks["PROG"])
    used = sum(1 for w in words if w)
    print(f"  program  {used} of {PROG_WORDS} words are not 000")
    bent = chunks["BENT"]
    print("  bent     " + " ".join(f"{p:02X}" for p in range(128) if bent[p >> 3] & (1 << (p & 7))))
    k = chunks["KEYS"]
    print("  strobes  " + " ".join(f"A{8 + i}=S{s}" for i, s in enumerate(k[:5]) if s))
    print("  inputs   " + " ".join(f"B{9 + i}=K{n}" for i, n in enumerate(k[5:12]) if n))
    print(f"  d-pad {k[12] & 3}, slide {'yes' if k[12] & 4 else 'no'}, gun {'yes' if k[12] & 8 else 'no'}")
    if "PADL" in chunks:
        print("  paddles  " + ", ".join(f"PD{i + 1} {DIALS[d]}" for i, d in enumerate(chunks["PADL"]) if d))
    if "XREP" in chunks:
        print("  x-repeat " + " ".join(str(x) for x in chunks["XREP"]))
    if "QURK" in chunks:
        q = struct.unpack("<I", chunks["QURK"])[0]
        print("  quirks   " + " ".join(n for n, b in QUIRKS.items() if q & (1 << b)))
    if "NOTE" in chunks:
        print("  note     " + chunks["NOTE"].decode("utf-8").replace("\n", "\n           "))


def main(argv):
    if len(argv) >= 3 and argv[1] == "build":
        data = build_cart(argv[2])
        with open(argv[3], "wb") as f:
            f.write(data)
        print(f"{argv[3]} : {len(data)} bytes")
    elif len(argv) == 3 and argv[1] == "dump":
        dump(argv[2])
    elif len(argv) >= 3 and argv[1] == "check":
        bad = 0
        for p in argv[2:]:
            try:
                with open(p, "rb") as f:
                    read_cart(f.read())
            except (OSError, ValueError) as e:
                print(f"{p} : {e}")
                bad += 1
        return 1 if bad else 0
    elif 2 <= len(argv) <= 3 and argv[1] == "all":
        carts, target = os.path.join(ROOT, "source", "carts"), os.path.join(ROOT, "disks", "carts")
        os.makedirs(target, exist_ok=True)
        for name in sorted(os.listdir(carts)):
            if name.endswith(".json"):
                src = os.path.join(carts, name)
                out = os.path.normpath(os.path.join(target, name[:-5] + ".cvc"))
                data = build_cart(src, *argv[2:])
                read_cart(data)
                with open(out, "wb") as f:
                    f.write(data)
                print(f"{out} : {len(data)} bytes")
    else:
        print(__doc__ or "cvcart.py build|dump|check|all ...")
        print("usage : cvcart.py build <game.json> <out.cvc> | dump <file> | check <files> | all [raw dir]")
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
