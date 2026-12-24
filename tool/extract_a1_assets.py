#!/usr/bin/env python3
"""Extract curated Allods 1 (Rage of Mages) look-and-feel assets into data/a1/.

Reads the retail RoM 1 .res archives (GRAPHICS.RES, MAIN.RES, SFX.RES,
ALLODS/MUSIC.RES) and writes only the differing UI, cursor, terrain (sand +
water), non-voice SFX, and music assets into <out>/data/a1/ (or directly into
<out> if it already ends with 'a1').

Spellbook bitmaps (spellbook.bmp, spb800*, spb1024*), PreCreate bitmaps,
unit voices, and RoM 1 text tables are intentionally excluded so RoM 2
gameplay, spellbook icons, and localized text stay intact.
"""

import argparse
import os
import struct
import sys

RES_MAGIC = 0x31415926

GRAPHICS_FILES = [
    # Differing cursors (19)
    "cursors/arrow0/sprites.16a",
    "cursors/arrow1/sprites.16a",
    "cursors/arrow2/sprites.16a",
    "cursors/arrow3/sprites.16a",
    "cursors/arrow4/sprites.16a",
    "cursors/arrow5/sprites.16a",
    "cursors/arrow6/sprites.16a",
    "cursors/arrow7/sprites.16a",
    "cursors/attack/sprites.16a",
    "cursors/cast/sprites.16a",
    "cursors/default/sprites.16a",
    "cursors/defend/sprites.16a",
    "cursors/move/sprites.16a",
    "cursors/pickup/sprites.16a",
    "cursors/sdefault/sprites.16a",
    "cursors/select/sprites.16a",
    "cursors/swarm/sprites.16a",
    "cursors/town/sprites.16a",
    "cursors/wait/sprites.16a",
    # Differing HUD, dialog chrome, shop buttons & scrollbars (50; excludes spellbook*)
    "interface/ar1.bmp",
    "interface/ar2.bmp",
    "interface/ar3.bmp",
    "interface/ar4.bmp",
    "interface/backpackcl.bmp",
    "interface/backpackop.bmp",
    "interface/bookclosed.bmp",
    "interface/bookopened.bmp",
    "interface/commandbarl.bmp",
    "interface/commandbarr.bmp",
    "interface/commanddnr.bmp",
    "interface/costm1.bmp",
    "interface/costm2.bmp",
    "interface/costm3.bmp",
    "interface/costm4.bmp",
    "interface/costm5.bmp",
    "interface/costm6.bmp",
    "interface/costm7.bmp",
    "interface/costs1.bmp",
    "interface/costs2.bmp",
    "interface/costs3.bmp",
    "interface/costs4.bmp",
    "interface/costs5.bmp",
    "interface/costs6.bmp",
    "interface/costs7.bmp",
    "interface/crystall.bmp",
    "interface/crystalr.bmp",
    "interface/diskette.bmp",
    "interface/extra1024l.bmp",
    "interface/extra1024r.bmp",
    "interface/extra800l.bmp",
    "interface/extra800r.bmp",
    "interface/headsl.bmp",
    "interface/headsr.bmp",
    "interface/humanbackl.bmp",
    "interface/humanbackr.bmp",
    "interface/humanmode.bmp",
    "interface/invframe.bmp",
    "interface/lm.256",
    "interface/minimapdata.bmp",
    "interface/radiob.256",
    "interface/scrlbars.256",
    "interface/shopbutton1.bmp",
    "interface/shopbutton2.bmp",
    "interface/shopbutton3.bmp",
    "interface/shopbutton4.bmp",
    "interface/shopmenu.bmp",
    "interface/spb1024l.bmp",
    "interface/spb1024r.bmp",
    "interface/spb800l.bmp",
    "interface/spb800r.bmp",
    "interface/textbackl.bmp",
    "interface/textbackr.bmp",
    "interface/textmode.bmp",
    # Character creation / character select panels (9; excludes PreCreate)
    "interface/chrgen/buttonsarea.bmp",
    "interface/chrgen/centerarea.bmp",
    "interface/chrgen/fighter/column.bmp",
    "interface/chrgen/fullstatsl.bmp",
    "interface/chrgen/fullstatsr.bmp",
    "interface/chrgen/loader/centerarea.bmp",
    "interface/chrgen/loader/leftup.bmp",
    "interface/chrgen/mag/column.bmp",
    "interface/chrgen/rollstatsr.bmp",
    # Tavern UI chrome & buttons (12; excludes unit* NPC portraits & unused legacy BMPs)
    "interface/inn/button1off.bmp",
    "interface/inn/button1on.bmp",
    "interface/inn/button2off.bmp",
    "interface/inn/button2on.bmp",
    "interface/inn/button3off.bmp",
    "interface/inn/button3on.bmp",
    "interface/inn/buttonsarea.bmp",
    "interface/inn/ldover.bmp",
    "interface/inn/leftpicture.bmp",
    "interface/inn/leftstats.bmp",
    "interface/inn/luover.bmp",
    "interface/inn/ruover.bmp",
    # Differing terrain: Sand (tile1-08..11) + Water (tile3-00..15) (20)
    "terrain/tile1-08.bmp",
    "terrain/tile1-09.bmp",
    "terrain/tile1-10.bmp",
    "terrain/tile1-11.bmp",
    "terrain/tile3-00.bmp",
    "terrain/tile3-01.bmp",
    "terrain/tile3-02.bmp",
    "terrain/tile3-03.bmp",
    "terrain/tile3-04.bmp",
    "terrain/tile3-05.bmp",
    "terrain/tile3-06.bmp",
    "terrain/tile3-07.bmp",
    "terrain/tile3-08.bmp",
    "terrain/tile3-09.bmp",
    "terrain/tile3-10.bmp",
    "terrain/tile3-11.bmp",
    "terrain/tile3-12.bmp",
    "terrain/tile3-13.bmp",
    "terrain/tile3-14.bmp",
    "terrain/tile3-15.bmp",
    # Allods 1 Heal spell blue-stars projectile effect (1)
    "projectiles/healing/sprites.16a",
]

MAIN_LOCALE_GFX = [
    "graphics/chrgen/leftup.bmp",
    "graphics/mainmenu/menu_.bmp",
    "graphics/mainmenu/menumask.bmp",
    "graphics/mainmenu/button1.bmp",
    "graphics/mainmenu/button1p.bmp",
    "graphics/mainmenu/button2.bmp",
    "graphics/mainmenu/button2p.bmp",
    "graphics/mainmenu/button3.bmp",
    "graphics/mainmenu/button3p.bmp",
    "graphics/mainmenu/button4.bmp",
    "graphics/mainmenu/button4p.bmp",
    "graphics/mainmenu/button5.bmp",
    "graphics/mainmenu/button5p.bmp",
    "graphics/mainmenu/button6.bmp",
    "graphics/mainmenu/button6p.bmp",
    "graphics/mainmenu/button7.bmp",
    "graphics/mainmenu/button7p.bmp",
    "graphics/mainmenu/button8.bmp",
    "graphics/mainmenu/button8p.bmp",
]

SFX_FILES = [
    "chrgen/char.wav",
    "chrgen/level1.wav",
    "chrgen/level2.wav",
    "chrgen/level3.wav",
    "magic/curse.wav",
    "magic/explosion.wav",
    "magic/haste.wav",
    "magic/spirit.wav",
    "monsters/ogre/dead.wav",
    "monsters/troll/dead.wav",
    "monsters/troll/easy.wav",
    "monsters/troll/hard.wav",
]

MUSIC_DIFF_FILES = [
    "menu.wav",
    "chrgen.wav",
    "b02.wav",
    "b04.wav",
    "b06.wav",
    "b10.wav",
    "b11.wav",
]

MUSIC_SHARED_FILES = [
    "b00.wav",
    "b01.wav",
    "b03.wav",
    "b05.wav",
    "b07.wav",
    "b08.wav",
    "b09.wav",
    "map.wav",
]


def parse_res(path: str) -> dict[str, tuple[str, int, int]]:
    with open(path, "rb") as f:
        hdr = f.read(24)
        magic, root_idx, root_cnt, _root_flags, fat_off, fat_cnt = struct.unpack("<6I", hdr)
        if magic != RES_MAGIC:
            raise ValueError(f"{path}: invalid .res magic {magic:#x}")
        f.seek(fat_off)
        fat_raw = f.read(fat_cnt * 32)
    entries = []
    for i in range(fat_cnt):
        ent = fat_raw[i * 32 : (i + 1) * 32]
        _m, off, sz, fl = struct.unpack("<4I", ent[:16])
        name = ent[16:32].split(b"\x00", 1)[0].decode("cp1251", errors="replace")
        entries.append((off, sz, fl, name))

    files: dict[str, tuple[str, int, int]] = {}

    def walk(idx: int, cnt: int, prefix: str) -> None:
        for i in range(idx, idx + cnt):
            off, sz, fl, name = entries[i]
            full = f"{prefix}/{name}" if prefix else name
            if fl & 1:
                walk(off, sz, full)
            else:
                files[full.lower()] = (full, off, sz)

    walk(root_idx, root_cnt, "")
    return files


def find_res(rom1_dir: str, *candidates: str) -> str:
    for rel in candidates:
        p = os.path.join(rom1_dir, rel)
        if os.path.isfile(p):
            return p
    raise FileNotFoundError(f"Could not find any of {candidates} under {rom1_dir}")


def extract_group(res_path: str, namespace: str, keys: list[str], out_root: str) -> tuple[int, int]:
    index = parse_res(res_path)
    written = 0
    total_bytes = 0
    with open(res_path, "rb") as rf:
        for k in keys:
            lk = k.lower()
            if lk not in index:
                print(f"  [WARN] missing in {os.path.basename(res_path)}: {k}", file=sys.stderr)
                continue
            _orig, off, sz = index[lk]
            rf.seek(off)
            data = rf.read(sz)
            dst = os.path.join(out_root, namespace, *lk.split("/"))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as wf:
                wf.write(data)
            written += 1
            total_bytes += sz
    return written, total_bytes


def extract_locale_from_main(main_res_path: str, out_root: str, base_data_dir: str | None) -> tuple[str, int, int]:
    """Extract localized MAIN.RES assets (tunes.txt + localized bitmaps) into locale/<lang>/."""
    index = parse_res(main_res_path)
    written = 0
    total_bytes = 0
    with open(main_res_path, "rb") as rf:
        if "text/tunes.txt" not in index:
            raise FileNotFoundError(f"text/tunes.txt missing in {main_res_path}")
        _orig, off, sz = index["text/tunes.txt"]
        rf.seek(off)
        tunes_raw = rf.read(sz)
        lang = "ru" if any(b >= 0x80 for b in tunes_raw) else "en"

        dst_tunes = os.path.join(out_root, "locale", lang, "tunes.txt")
        os.makedirs(os.path.dirname(dst_tunes), exist_ok=True)
        with open(dst_tunes, "wb") as wf:
            wf.write(tunes_raw)
        written += 1
        total_bytes += len(tunes_raw)

        for k in MAIN_LOCALE_GFX:
            lk = k.lower()
            if lk not in index:
                print(f"  [WARN] missing in {os.path.basename(main_res_path)}: {k}", file=sys.stderr)
                continue
            _orig, off, sz = index[lk]
            rf.seek(off)
            data = rf.read(sz)
            # Skip writing if byte-identical to existing base data/locale/<lang>/...
            if base_data_dir is not None:
                base_file = os.path.join(base_data_dir, "locale", lang, *lk.split("/"))
                if os.path.isfile(base_file):
                    with open(base_file, "rb") as bf:
                        if bf.read() == data:
                            continue
            dst = os.path.join(out_root, "locale", lang, *lk.split("/"))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as wf:
                wf.write(data)
            written += 1
            total_bytes += sz
    return lang, written, total_bytes


def composite_a2_column_with_a1_edges(a1_bmp: bytes, a2_bmp: bytes) -> bytes:
    """Blend A2's 4-skill center (x=20..299) onto A1's gray-stone edges (x=0..19, 300..319)."""
    off1 = struct.unpack_from("<I", a1_bmp, 10)[0]
    off2 = struct.unpack_from("<I", a2_bmp, 10)[0]
    w1, h1 = struct.unpack_from("<ii", a1_bmp, 18)
    w2, h2 = struct.unpack_from("<ii", a2_bmp, 18)
    if (w1, abs(h1)) != (w2, abs(h2)) or w1 != 320:
        raise ValueError(f"Unexpected column.bmp dimensions: A1={w1}x{h1}, A2={w2}x{h2}")
    stride = (w1 * 3 + 3) & ~3
    out = bytearray(a1_bmp)
    x_l, x_r = 20, 300
    for row in range(abs(h1)):
        r1 = off1 + row * stride
        r2 = off2 + row * stride
        out[r1 + x_l * 3 : r1 + x_r * 3] = a2_bmp[r2 + x_l * 3 : r2 + x_r * 3]
    return bytes(out)


def extract_a1_heal_icon(rom1_gfx_res: str, out_root: str) -> tuple[int, int]:
    """Crop the 36x36 green-leaf Heal icon (slot 12: col 0, row 1) from RoM 1 spellbook.bmp."""
    idx = parse_res(rom1_gfx_res)
    key = "interface/spellbook.bmp"
    if key not in idx:
        return 0, 0
    _, off, sz = idx[key]
    with open(rom1_gfx_res, "rb") as rf:
        rf.seek(off)
        bmp = rf.read(sz)
    px_off = struct.unpack_from("<I", bmp, 10)[0]
    w, h, _planes, bpp = struct.unpack_from("<iiHH", bmp, 18)
    top_down = h < 0
    ah = abs(h)
    if bpp != 24 or w < 42 or ah < 80:
        raise ValueError(f"Unexpected RoM 1 spellbook.bmp format: {w}x{h}@{bpp}bpp")
    src_stride = (w * 3 + 3) & ~3
    cw, ch = 36, 36
    x0, y0 = 6, 44  # col 0, row 1 (6 + 0*38, 6 + 1*38)
    dst_stride = (cw * 3 + 3) & ~3
    pixels = bytearray(dst_stride * ch)
    # Write standard bottom-up 24bpp Windows BMP matching SpellBack.bmp
    for dy in range(ch):
        src_y = (y0 + dy) if top_down else (ah - 1 - (y0 + dy))
        dst_y = ch - 1 - dy
        s = px_off + src_y * src_stride + x0 * 3
        d = dst_y * dst_stride
        pixels[d : d + cw * 3] = bmp[s : s + cw * 3]
    file_size = 54 + len(pixels)
    hdr = struct.pack(
        "<2sIHHI",
        b"BM",
        file_size,
        0,
        0,
        54,
    ) + struct.pack(
        "<IiiHHIIiiII",
        40,
        cw,
        ch,
        1,
        24,
        0,
        len(pixels),
        0,
        0,
        0,
        0,
    )
    out_bytes = hdr + bytes(pixels)
    dst = os.path.join(out_root, "graphics", "interface", "spell_heal.bmp")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "wb") as wf:
        wf.write(out_bytes)
    return 1, len(out_bytes)


def generate_mp_columns(rom1_gfx_res: str, rom2_dir: str, out_root: str) -> tuple[int, int]:
    """Generate 4-skill A1-edged column_mp.bmp for fighter and mage."""
    rom2_gfx_res = find_res(rom2_dir, "graphics.res", "GRAPHICS.RES")
    idx1 = parse_res(rom1_gfx_res)
    idx2 = parse_res(rom2_gfx_res)
    written = 0
    total_bytes = 0
    with open(rom1_gfx_res, "rb") as f1, open(rom2_gfx_res, "rb") as f2:
        for role in ("fighter", "mag"):
            key = f"interface/chrgen/{role}/column.bmp"
            if key not in idx1 or key not in idx2:
                continue
            _, off1, sz1 = idx1[key]
            _, off2, sz2 = idx2[key]
            f1.seek(off1)
            a1_data = f1.read(sz1)
            f2.seek(off2)
            a2_data = f2.read(sz2)
            comp = composite_a2_column_with_a1_edges(a1_data, a2_data)
            dst = os.path.join(out_root, "graphics", "interface", "chrgen", role, "column_mp.bmp")
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            with open(dst, "wb") as wf:
                wf.write(comp)
            written += 1
            total_bytes += len(comp)
    return written, total_bytes


def main() -> int:
    ap = argparse.ArgumentParser(description="Extract curated Allods 1 assets into data/a1/.")
    ap.add_argument("--rom1", required=True, help="Path to primary Rage of Mages 1 installation directory")
    ap.add_argument(
        "--rom1-extra",
        action="append",
        default=[],
        help="Optional additional Rage of Mages 1 installation (e.g. EN alongside RU) to extract locale assets from",
    )
    ap.add_argument(
        "--rom2",
        default=None,
        help="Optional Rage of Mages II directory (defaults to --out if graphics.res exists there) for generating 4-skill A1-edged column_mp.bmp",
    )
    ap.add_argument(
        "--out",
        required=True,
        help="Target client directory (writes to <out>/data/a1) or direct .../data/a1 path",
    )
    ap.add_argument(
        "--all-music",
        action="store_true",
        help="Also extract the 8 shared-composition A1 music tracks (b00, b01, b03, b05, b07-09, map)",
    )
    args = ap.parse_args()

    out_norm = os.path.normpath(args.out)
    if os.path.basename(out_norm).lower() == "a1":
        out_root = out_norm
    elif os.path.basename(out_norm).lower() == "data":
        out_root = os.path.join(out_norm, "a1")
    else:
        out_root = os.path.join(out_norm, "data", "a1")

    music_files = list(MUSIC_DIFF_FILES)
    if args.all_music:
        music_files.extend(MUSIC_SHARED_FILES)

    gfx_primary = find_res(args.rom1, "GRAPHICS.RES", "graphics.res")
    plan = [
        ("graphics", gfx_primary, GRAPHICS_FILES),
        ("sfx", find_res(args.rom1, "SFX.RES", "sfx.res"), SFX_FILES),
        ("music", find_res(args.rom1, "ALLODS/MUSIC.RES", "MUSIC.RES", "music.res"), music_files),
    ]

    total_files = 0
    total_bytes = 0
    print(f"Extracting Allods 1 assets from {args.rom1} -> {out_root}")
    for ns, res_path, keys in plan:
        cnt, sz = extract_group(res_path, ns, keys, out_root)
        total_files += cnt
        total_bytes += sz
        print(f"  {ns:10}: {cnt:3}/{len(keys):3} files ({sz / 1024:.1f} KB)")

    cnt, sz = extract_a1_heal_icon(gfx_primary, out_root)
    total_files += cnt
    total_bytes += sz
    print(f"  {'spell_heal':10}: {cnt:3} files ({sz / 1024:.1f} KB) cropped from spellbook.bmp")

    rom2_dir = args.rom2
    if rom2_dir is None:
        # Auto-detect graphics.res in target client dir
        for cand in (out_norm, os.path.dirname(out_norm), os.path.dirname(os.path.dirname(out_norm))):
            if os.path.isfile(os.path.join(cand, "graphics.res")):
                rom2_dir = cand
                break
    if rom2_dir is not None:
        cnt, sz = generate_mp_columns(gfx_primary, rom2_dir, out_root)
        total_files += cnt
        total_bytes += sz
        print(f"  {'column_mp':10}: {cnt:3} files ({sz / 1024:.1f} KB) composited with {rom2_dir}")

    base_data_dir = os.path.dirname(out_root) if os.path.basename(os.path.dirname(out_root)).lower() == "data" else None
    for src_dir in [args.rom1, *args.rom1_extra]:
        main_res = find_res(src_dir, "MAIN.RES", "main.res")
        lang, cnt, sz = extract_locale_from_main(main_res, out_root, base_data_dir)
        total_files += cnt
        total_bytes += sz
        print(f"  locale/{lang:3}: {cnt:3} files ({sz / 1024:.1f} KB) from {src_dir}")

    print(f"Done: {total_files} files, {total_bytes / (1024 * 1024):.2f} MB total.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
