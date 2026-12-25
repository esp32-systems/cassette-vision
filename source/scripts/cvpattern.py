# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      cvpattern.py
#       Purpose :   Cassette Vision patterns : between a picture (PNG) and cvasm source
#       Date :      19th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 cvpattern.py toasm <sheet.png> [<out.inc>]
#               The patterns drawn on a sheet, as cvasm PATTERN / ROW lines (INCLUDE them).
#       python3 cvpattern.py topng <cart.cvc | source.asm's .cvc> <sheet.png> [scale]
#               A cartridge's patterns as a sheet, to edit (bent ones are drawn red).
#       python3 cvpattern.py blank <sheet.png> [scale]
#               An empty sheet with the grid marked, to draw on.
#
#       The sheet is 16 x 8 cells of 8 x 8 pixels (pattern n is column n % 16, row n / 16),
#       at any whole scale (128 x 64, 256 x 128, ...). In a cell, line 0 is pattern row 0
#       (not shown by the games' sprites : usually empty) and lines 1-7 are rows 1-7.
#       Patterns $00-$6F are 7 dots wide, in the cell's right 7 columns ; $70-$7F are 8
#       wide. A pixel is set if it is bright (more than half). Patterns $x7 and $xF are
#       never shown on the screen, so they are left out (with a warning if drawn on).
#
#       Needs Pillow.
#
# *******************************************************************************************
# *******************************************************************************************

import sys
from PIL import Image

COLS,ROWS,CELL = 16,8,8

def width(n):
    return 8 if n >= 0x70 else 7

def read_sheet(name):
    im = Image.open(name).convert("L")
    scale = im.size[0] // (COLS * CELL)
    if scale < 1 or im.size[0] != COLS * CELL * scale or im.size[1] != ROWS * CELL * scale:
        sys.exit("cvpattern : %s must be %d x %d pixels, or a whole multiple" % (name,COLS * CELL,ROWS * CELL))
    patterns = []
    for n in range(128):
        cx,cy = (n % COLS) * CELL,(n // COLS) * CELL
        rows = []
        for r in range(8):
            bits = 0
            for x in range(8):
                px = im.getpixel(((cx + x) * scale + scale // 2,(cy + r) * scale + scale // 2))
                if px > 127:
                    bits |= 0x80 >> x
            rows.append(bits)
        patterns.append(rows)
    return patterns

def to_asm(sheet,out):
    lines = ["; Patterns from %s (cvpattern.py)" % sheet,""]
    for n,rows in enumerate(read_sheet(sheet)):
        if not any(rows):
            continue
        if n & 7 == 7:
            print("cvpattern : pattern $%02X is drawn on, but $x7 and $xF are never shown" % n,file=sys.stderr)
            continue
        w = width(n)
        if w == 7 and any(r & 0x80 for r in rows):
            print("cvpattern : pattern $%02X is 7 wide : its left column is ignored" % n,file=sys.stderr)
        lines.append("        PATTERN $%02X" % n)
        for r in range(8):
            text = "".join("X" if rows[r] & (1 << (w - 1 - x)) else "." for x in range(w))
            if r == 0:
                if rows[0] & ((1 << w) - 1):
                    lines.append('        ROW0    "%s"' % text)
            else:
                lines.append('        ROW     "%s"' % text)
        lines.append("")
    text = "\n".join(lines) + "\n"
    if out:
        open(out,"w").write(text)
    else:
        sys.stdout.write(text)

def read_cart(name):
    data = open(name,"rb").read()
    if data[:6] != b"CVCART":
        sys.exit("cvpattern : %s is not a .cvc file" % name)
    pos,patt,bent = 16,None,bytes(16)
    for _ in range(data[8] | data[9] << 8):
        tag,length = data[pos:pos + 4],int.from_bytes(data[pos + 4:pos + 8],"little")
        body = data[pos + 8:pos + 8 + length]
        if tag == b"PATT": patt = body
        if tag == b"BENT": bent = body
        pos += 8 + length + (length & 1)
    return patt,bent

def to_png(cart,out,scale):
    patt,bent = read_cart(cart)
    im = draw_grid(scale)
    for n in range(128):
        cx,cy = (n % COLS) * CELL,(n // COLS) * CELL
        colour = (255,90,90) if bent[n >> 3] >> (n & 7) & 1 else (255,255,255)
        w = width(n)
        for r in range(8):
            for x in range(w):
                if patt[n * 8 + r] & (1 << (w - 1 - x)):
                    px = cx + 8 - w + x
                    for j in range(scale * scale):
                        im.putpixel((px * scale + j % scale,(cy + r) * scale + j // scale),colour)
    im.save(out)

def draw_grid(scale):
    im = Image.new("RGB",(COLS * CELL * scale,ROWS * CELL * scale),(0,0,0))
    for n in range(128):                                                            # Faint cells, checkered,
        cx,cy = (n % COLS) * CELL,(n // COLS) * CELL                                # darker for $x7 / $xF.
        shade = (0,0,40) if (n % COLS + n // COLS) % 2 == 0 else (0,30,0)
        if n & 7 == 7: shade = (50,0,0)
        for y in range(CELL * scale):
            for x in range(CELL * scale):
                im.putpixel((cx * scale + x,cy * scale + y),shade)
    return im

if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) >= 2 and a[0] == "toasm":
        to_asm(a[1],a[2] if len(a) > 2 else None)
    elif len(a) >= 3 and a[0] == "topng":
        to_png(a[1],a[2],int(a[3]) if len(a) > 3 else 4)
    elif len(a) >= 2 and a[0] == "blank":
        draw_grid(int(a[2]) if len(a) > 2 else 4).save(a[1])
    else:
        sys.exit("usage : cvpattern.py toasm <sheet.png> [out.inc] | topng <cart.cvc> <sheet.png> [scale] | blank <sheet.png> [scale]")
