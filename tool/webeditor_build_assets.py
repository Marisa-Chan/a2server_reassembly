"""Builds the data the web editor loads, from the game data directory and the headless oracle.

    python -I tool/webeditor_build_assets.py [--web-editor DIR] [--data DIR] [--out DIR]

    assets.json   the registries and template numbers the loader, the savers and the renderer need
                  (the oracle's asset-dump)
    terrain.bin   the terrain bitmaps laid out as the editor keeps them in memory (editor: 403f00)
    terrain.pal   96 brightness rows per loaded tileset, RGB565 (CBitmap::ResetPalette(96, 3, 1))
    slope.bin     g_SlopeTable of InitBrightnessLookup (editor: 405f60)
    graphics/     the sprite sheets the renderer loads lazily, as CSprite256 reads them (raw .256,
                  RLE kept as is), the font, the palettes and the two interface bitmaps; the page
                  fetches them by the registry's own path, e.g. graphics\\objects\\pine1\\sprites

The web editor defaults to ./webeditor in this checkout (--web-editor DIR): its data/ is written
(--out DIR) and the headless oracle (rea2mep.exe) is run — either <web-editor>/tools/oracle/rea2mep.exe
or the local build/Debug/rea2mep.exe (--oracle PATH). The game data defaults to
../a2land/client/data (--data DIR).

The palettes and the slope table are also taken from the oracle's gfx-dump and must match what is
built here, so the page never depends on a table this script produced wrongly. The brightness
lookup, the sprite palettes and the player palettes are built by the page (src/sprites.js) and
compared with the oracle's dumps by tests/gfx.mjs.
"""
import argparse
import json
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
A2 = os.path.dirname(REPO)
TILESET_COUNT = 13   # LoadTerrainTiles(0x1FFF) in editor_app.cpp
VARIANTS = 4
ROWS = 96

p = argparse.ArgumentParser(description="build the data of the web map editor")
p.add_argument("--web-editor", default=os.path.join(REPO, "webeditor"),
               help="the web editor's folder: its data/ is written (default: <repo>/webeditor)")
p.add_argument("--oracle", default=None,
               help="path to rea2mep.exe (default: <web-editor>/tools/oracle/rea2mep.exe or build/{Debug,Release}/rea2mep.exe)")
p.add_argument("--data", default=os.path.join(A2, "a2land", "client", "data"), help="the game data directory")
p.add_argument("--out", default=None, help="where to write (default: <web-editor>/data)")
p.add_argument("--oracle-out", default=os.path.join(os.environ.get("TEMP", "."), "a2-web-editor-assets"))
args = p.parse_args()

if args.out is None:
    args.out = os.path.join(args.web_editor, "data")
if args.oracle is not None:
    ORACLE = args.oracle
else:
    candidates = [
        os.path.join(args.web_editor, "tools", "oracle", "rea2mep.exe"),
        os.path.join(REPO, "build", "Debug", "rea2mep.exe"),
        os.path.join(REPO, "build", "Release", "rea2mep.exe"),
    ]
    ORACLE = next((c for c in candidates if os.path.exists(c)), candidates[0])
if not os.path.exists(ORACLE):
    sys.exit("the oracle is not at %s (build rea2mep or pass --oracle PATH)" % ORACLE)

oracle_dir = os.path.dirname(os.path.abspath(ORACLE))
if os.path.isdir(os.path.join(oracle_dir, "data")) or os.path.exists(os.path.join(oracle_dir, "graphics.res")):
    oracle_cwd = oracle_dir
else:
    oracle_cwd = os.path.dirname(os.path.abspath(args.data))

os.makedirs(args.out, exist_ok=True)
os.makedirs(args.oracle_out, exist_ok=True)
dump_dir = os.path.join(args.oracle_out, "gfx")
assets_json = os.path.join(args.oracle_out, "assets.json")
script = os.path.join(args.oracle_out, "script.txt")
with open(script, "w", newline="\n") as f:
    f.write("asset-dump %s\ngfx-dump %s\necho done\n" % (assets_json.replace("\\", "/"), dump_dir.replace("\\", "/")))
proc = subprocess.run([ORACLE, "-headless", script, "-out", args.oracle_out], cwd=oracle_cwd, capture_output=True)
if proc.returncode != 0:
    sys.exit("the oracle failed (exit %d); see %s" % (proc.returncode, os.path.join(args.oracle_out, "log.txt")))
with open(assets_json, encoding="utf-8") as f:
    dumped = json.load(f)


def bmp_pixels(path):
    """(pixel rows top-down, RGB palette) of an 8-bit uncompressed BMP."""
    raw = open(path, "rb").read()
    bits_off = struct.unpack_from("<I", raw, 10)[0]
    width, height, _, bpp, compression, _ = struct.unpack_from("<iiHHII", raw, 18)
    if bpp != 8 or compression != 0 or width % 4 != 0:
        raise SystemExit("%s: expected an uncompressed 8-bit BMP, got %dx%d %d bpp" % (path, width, height, bpp))
    colors = struct.unpack_from("<I", raw, 46)[0] or 256
    palette = [(raw[54 + i * 4 + 2], raw[54 + i * 4 + 1], raw[54 + i * 4 + 0]) for i in range(colors)]
    rows = [raw[bits_off + (height - 1 - y) * width: bits_off + (height - y) * width] for y in range(height)]
    return rows, palette, raw[54:54 + colors * 4]


def terrain_file(tileset, variant):
    # editor: 40f420  tile_set = (group >> 2) + 1, tile_idx = (group & 3) << 2 + variant
    index = (tileset & 3) * 4 + variant
    name = "tile%d-%02d.bmp" % ((tileset >> 2) + 1, index)
    return os.path.join(args.data, "graphics", "terrain", name)


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


images = []
palettes = []
for tileset in range(TILESET_COUNT):
    for variant in range(VARIANTS):
        rows, palette, palette_raw = bmp_pixels(terrain_file(tileset, variant))
        width, height = len(rows[0]), len(rows)
        # CBmp256 keeps the flipped pixels, then the zero-padded palette right behind them;
        # a tile with a sub-tile index past the image reads that palette, as in the editor.
        pixels = b"".join(rows) + palette_raw.ljust(0x400, b"\0")
        images.append(struct.pack("<IIII", tileset, variant, width, height) + pixels)
        if variant == 0:
            rows96 = []
            for lvl in range(ROWS, 0, -1):
                for r, g, b in palette:
                    # g_DeltaR/G/B are zero at the time of day the editor starts with (720).
                    rows96.append(rgb565(min(255, r * lvl // 32), min(255, g * lvl // 32), min(255, b * lvl // 32)))
            palettes.append(rows96)
with open(os.path.join(args.out, "terrain.bin"), "wb") as f:
    f.write(struct.pack("<I", len(images)))
    f.write(b"".join(images))
with open(os.path.join(args.out, "terrain.pal"), "wb") as f:
    for rows96 in palettes:
        f.write(struct.pack("<%dH" % len(rows96), *rows96))

slope = bytearray(128 * 128)
for row in range(1, 128):
    acc = 0x8000
    step = 0x200000 // (row + 1)
    for col in range(row + 1):
        acc += step
        slope[row * 128 + col] = (acc >> 16) & 0xFF
with open(os.path.join(args.out, "slope.bin"), "wb") as f:
    f.write(slope)


def check(name, built):
    """What the oracle dumped must be byte for byte what was built here."""
    dumped_bytes = open(os.path.join(dump_dir, name), "rb").read()
    if dumped_bytes != built:
        raise SystemExit("%s differs from the oracle's dump" % name)


for tileset in range(TILESET_COUNT):
    check("terrain_%d.pal" % tileset, struct.pack("<I", ROWS) + struct.pack("<%dH" % (ROWS * 256), *palettes[tileset]))
check("slope_table.bin", bytes(slope))

def pick(record, fields):
    return {name: record[name] for name in fields}


def music_melodies():
    """Melody1..Count of the embedded music INI (kEmbeddedMusicIni, editor_embedded_data.cpp),
    read as EditorIniReader::ParseBuffer does: lines trimmed, [sections], key = value with the
    value trimmed and unquoted."""
    source = open(os.path.join(REPO, "src", "editor", "editor_embedded_data.cpp"), encoding="utf-8").read()
    start = source.index("const char kEmbeddedMusicIni[] =")
    end = source.index(";", start)
    ini = "".join(bytes(part, "latin1").decode("unicode_escape")
                  for part in re.findall(r'"((?:[^"\\]|\\.)*)"', source[start:end]))
    entries = []
    for line in ini.split("\n"):
        line = line.strip(" \t\r\n")
        if not line or line.startswith(";"):
            continue
        if line[0] == "[" and line[-1] == "]":
            section = line[1:-1].strip(" \t\r\n")
            continue
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        key, value = key.strip(" \t\r\n"), value.strip(" \t\r\n")
        if len(value) >= 2 and value[0] == value[-1] and value[0] in "\"'":
            value = value[1:-1]
        entries.append((section, key, value))

    def find(section, key, default):
        for s, k, v in entries:
            if s == section and k == key:
                return v
        return default

    count = int(find("Global", "Count", "0") or 0)
    names = [find("Global", "Melody%d" % i, "Unnamed") for i in range(1, count + 1)]
    if count == 0 or not names:
        raise SystemExit("the embedded music INI does not list its melodies")
    return names


# g_ObjectInfos is indexed by position (DrawEntities reads g_ObjectInfos[obj_val - 1]);
# g_UnitInfos and g_StructureInfos are indexed by id (SetAtGrow), so null gaps stay in place.
for position, info in enumerate(dumped["objects"]):
    if info["index_in_array"] != position:
        raise SystemExit("object %d is not at its array position in the oracle's dump" % position)
object_fields = ("id", "file_idx", "sprite_idx", "phases", "anim_length", "fire_object", "dead_object",
                 "in_map_editor", "width", "height", "center_x", "center_y", "desc_text")
unit_fields = ("id", "file_idx", "move_phases", "move_begin_phases", "attack_phases", "dying_phases",
               "bone_phases", "idle_phases", "width", "height", "center_x", "center_y",
               "move_anim_frames", "attack_anim_frames", "idle_anim_frames", "selection_x1",
               "selection_y1", "selection_x2", "selection_y2", "dying", "palette_count", "tile_size",
               "flip", "desc_text")
structure_fields = ("id", "base_path", "tile_width", "tile_height", "full_height", "phases", "selection_x1",
                    "selection_y1", "selection_x2", "selection_y2", "shadow_y", "anim_length", "anim_frames",
                    "anim_mask", "anim_mask_count", "picture", "indestructible", "desc_text", "variable_size",
                    "usable", "light_radius", "light_pulse", "flat")

assets = {
    "build": dumped["build"],
    "object_files": dumped["object_files"],
    "objects": [pick(v, object_fields) for v in dumped["objects"]],
    "unit_files": dumped["unit_files"],
    "units": [pick(v, unit_fields) if v else None for v in dumped["units"]],
    "structures": [pick(v, structure_fields) if v else None for v in dumped["structures"]],
    # [face, type_id, server_id, vision, name, health_max]
    "monster_templates": [[m["face"], m["type_id"], m["server_id"], m["vision"], m["name"], m["health_max"]]
                          for m in dumped["monster_templates"]],
    # [type_id, server_id, mind, reaction, scan_range, skills, name, health_max]
    "human_templates": [[h["type_id"], h["server_id"], h["mind"], h["reaction"], h["scan_range"], h["skills"],
                         h["name"], h["health_max"]] for h in dumped["human_templates"]],
    # [id, the server's name (itemserv.txt), the in-game name (itemname.txt) or null], by id.
    "item_names": dumped["item_names"],
    # The melodies of the music dialog (CMusicDlg) in the order music.ini names them: the
    # editor reads .\\music.ini and falls back to the INI embedded in its executable, which
    # is what the oracle does too (its folder has no music.ini).
    "music_melodies": music_melodies(),
    # The templates the Check and Instance Managers offer (g_CheckTemplates and
    # g_InstantTemplates of editor_templates.cpp, read from the embedded INI): name, type_id,
    # the ten values, param types and param names, run_once. The oracle's asset-dump writes them
    # in the INI's order.
    "check_templates": dumped["check_templates"],
    "instant_templates": dumped["instant_templates"],
}
with open(os.path.join(args.out, "assets.json"), "w", encoding="utf-8") as f:
    json.dump(assets, f, separators=(",", ":"), ensure_ascii=False)


# The files the renderer reads. CSprite256, CSpriteFont16 and CBmp64k all open them under the data
# directory by the path the registry names, so they keep that path here.
sheet_bases = sorted(set(dumped["object_files"]) | set(dumped["unit_files"]) |
                     {v["base_path"] for v in dumped["structures"] if v})
copied = []
missing = []
for base in sheet_bases:
    for suffix in (".256", "b.256"):
        rel = base + suffix
        if os.path.exists(os.path.join(args.data, rel)):
            copied.append(rel)
        else:
            missing.append(rel)
# The fire sheets of the seven burning trees are not in the install. The editor stops with
# "FATAL ERROR: can't load" on a map that shows one; the page does the same (src/sheets.js).
for rel in ("graphics\\backpack\\sprites.256", "graphics\\backpack\\spritesb.256",
            "graphics\\units\\humans\\human.pal",
            "graphics\\font3\\font3.16", "graphics\\font3\\font3.dat",
            "graphics\\interface\\MiniMapData.bmp", "graphics\\interface\\Ball.bmp"):
    if os.path.exists(os.path.join(args.data, rel)):
        copied.append(rel)
    else:
        raise SystemExit("%s is not in the data directory" % rel)

# UnitSpriteFile palettes: 0x400 bytes at 0x36 of palette.pal / paletteN+1.pal next to the sheet
# (LoadUnitGfx, editor_assets.cpp). What the page reads there must be what the oracle read.
for info in dumped["units"]:
    if not info or not info["palette_count"]:
        continue
    folder = dumped["unit_files"][info["file_idx"]].rsplit("\\", 1)[0]
    for p in range(info["palette_count"]):
        rel = folder + "\\" + ("palette.pal" if p == 0 else "palette%d.pal" % (p + 1))
        path = os.path.join(args.data, rel)
        raw = open(path, "rb").read() if os.path.exists(path) else b""
        if len(raw) < 0x436 or raw[0x36:0x436] != bytes.fromhex(info["raw_palettes"][p]):
            raise SystemExit("%s does not hold the palette the oracle read" % rel)
        copied.append(rel)

sheet_bytes = 0
for rel in copied:
    target = os.path.join(args.out, rel)
    os.makedirs(os.path.dirname(target), exist_ok=True)
    body = open(os.path.join(args.data, rel), "rb").read()
    if not os.path.exists(target) or open(target, "rb").read() != body:
        with open(target, "wb") as f:
            f.write(body)
    sheet_bytes += len(body)

total = sum(os.path.getsize(os.path.join(args.out, n)) for n in ("assets.json", "terrain.bin", "terrain.pal", "slope.bin"))
print("oracle build %s; %d terrain images; %d bytes into %s" % (dumped["build"], len(images), total, args.out))
print("%d files copied (%d bytes) into %s; %d sheets not in the install: %s" % (
    len(copied), sheet_bytes, os.path.join(args.out, "graphics"), len(missing),
    ", ".join(os.path.basename(m) for m in missing)))
