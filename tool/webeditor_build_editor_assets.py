"""Copies the editor's own pictures into the web editor's data/editor/, as the page shows them.

    python -I tool/webeditor_build_editor_assets.py [--web-editor DIR] [--res DIR] [--out DIR]

The editor's resources are src/editor/res of this checkout (rom2me.rc names them):
the two toolbars (the tools bar, res 132, and the tiles bar, res 147) go in as 4-bit BMPs and
come out as PNGs in the colours of their own palettes, with their bright gray (0xC0, 0xC0, 0xC0)
transparent; the cursors stay .cur files, the browser reads those as they are. Nothing here is
generated: the pictures are the editor's own buttons. The web editor is ../web-editor next to
this checkout (--web-editor DIR), and the pictures go into its data/editor/ (--out DIR).

The transparency is what MFC's toolbars do, measured on them (CToolBar::LoadToolBar of the three
bitmaps in a real control, every image drawn over magenta): the pixels that stay transparent are
exactly the bitmap's bright gray ones, wherever they are. MFC maps four greys of the bitmap to
the system colours (AfxLoadSysColorBitmap, bartool.cpp: black to COLOR_BTNTEXT, 0x80 gray to
COLOR_BTNSHADOW, bright gray to COLOR_BTNFACE, white to COLOR_BTNHIGHLIGHT) and the toolbar
control keeps the face colour out (a masked image list). The page keeps the bitmap's own values
for the four (the classic scheme's) and gives the buttons the face colour in style.css; the one
it does not follow is the dark gray, which on a Windows of today is 0xA0 and not the bitmap's 0x80.
"""
import argparse
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
A2 = os.path.dirname(REPO)

p = argparse.ArgumentParser(description="copy the editor's toolbar pictures and cursors for the web map editor")
p.add_argument("--web-editor", default=os.path.join(A2, "web-editor"), help="the web editor's folder: its data/editor/ is written")
p.add_argument("--res", default=os.path.join(REPO, "src", "editor", "res"), help="the editor's res folder")
p.add_argument("--out", default=None, help="where to write (default: <web-editor>/data/editor)")
args = p.parse_args()
if args.out is None:
    args.out = os.path.join(args.web_editor, "data", "editor")


def png_chunk(kind, body):
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)


def bmp_to_png(src, dst):
    raw = open(src, "rb").read()
    bits_off = struct.unpack_from("<I", raw, 10)[0]
    width, height, _, bpp, compression, _ = struct.unpack_from("<iiHHII", raw, 18)
    if bpp != 4 or compression != 0:
        raise SystemExit("%s: expected an uncompressed 4-bit BMP, got %d bpp" % (src, bpp))
    # The palette follows the 14-byte file header and the information header; an entry is blue,
    # green, red, reserved (RGBQUAD), so it is read backwards into (red, green, blue).
    header = struct.unpack_from("<I", raw, 14)[0]
    colors = struct.unpack_from("<I", raw, 46)[0] or 16
    palette = [struct.unpack_from("<BBBx", raw, 14 + header + 4 * i)[::-1] for i in range(colors)]
    # The button face colour is the transparent one, wherever it is in the bitmap.
    transparent = (0xC0, 0xC0, 0xC0)
    bottom_up = height > 0
    rows = height if bottom_up else -height
    stride = ((width + 7) // 8) * 4
    pixels = []
    for y in range(rows):
        row = []
        src_y = rows - 1 - y if bottom_up else y
        base = bits_off + src_y * stride
        for x in range(width):
            byte = raw[base + (x >> 1)]
            row.append(palette[(byte >> 4) if (x & 1) == 0 else (byte & 15)])
        pixels.append(row)
    out = []
    for y in range(rows):
        row = bytearray([0])
        for color in pixels[y]:
            if color == transparent:
                row += b"\0\0\0\0"
            else:
                row += bytes(color) + b"\xff"
        out.append(bytes(row))
    png = (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, rows, 8, 6, 0, 0, 0)) +
           png_chunk(b"IDAT", zlib.compress(b"".join(out), 9)) + png_chunk(b"IEND", b""))
    open(dst, "wb").write(png)
    print("wrote %s %dx%d" % (os.path.relpath(dst, args.out), width, rows))


os.makedirs(args.out, exist_ok=True)
for name in ("toolbar_132", "toolbar_147"):
    bmp_to_png(os.path.join(args.res, name + ".bmp"), os.path.join(args.out, name + ".png"))
# g_CursorTerrain (res 0x88) and the rest the view sets for its tools (editor_app.cpp), and the
# one the paste click borrows from the minimap.
for resource in (136, 173, 183, 184, 185, 220, 221, 222, 223, 224, 225, 293, 294):
    name = "cur_%d.cur" % resource
    data = open(os.path.join(args.res, name), "rb").read()
    open(os.path.join(args.out, name), "wb").write(data)
print("copied 13 cursors")
