#!/usr/bin/env python3
"""Build campaign_a2.res — single client overlay pack for Allods 2 Co-op Campaign.

Bundles everything a fresh Tangar PvP client needs to play the A2 co-op campaign
(apart from optional speech_en.res / speech_ru.res):
  - scenario/*                       (from vanilla scenario.res: scenario.reg, npc.reg, 10..110.alm)
  - graphics/global.map/*            (from vanilla graphics.res: global map sprites & pathmaps)
  - locale/en/sfx/characters/*       (English unit order/confirmation voice clips)
  - locale/{en,ru}/signs.txt         (campaign-only town signs [80100], [80101])
  - locale/{en,ru}/globalmap.txt     (Plagat #town1 / #description1 supplement)

Usage:
  python tool/build_campaign_a2_res.py \\
      --scenario-res ..\\a2land\\Server11\\scenario.res \\
      --graphics-res ..\\a2land\\client\\graphics.res \\
      --client-data  ..\\a2land\\client\\data \\
      --out          ..\\a2land\\client\\campaign_a2.res
"""

import argparse
import os
import struct
import sys
from typing import Dict, List, Tuple

RES_MAGIC = 0x31415926
FLAG_DIRECTORY = 0x00000001
FLAG_SORTED = 0x00000010


def read_res(path: str) -> Dict[str, bytes]:
    with open(path, "rb") as f:
        header = f.read(24)
        magic, root_off, root_sz, root_flags, fat_off, fat_sz = struct.unpack("<6I", header)
        if magic != RES_MAGIC:
            raise ValueError(f"{path}: bad magic 0x{magic:08x}")
        if (root_flags & 0x80000000) == 0:
            f.seek(fat_off)
        fat = [struct.unpack("<4I16s", f.read(32)) for _ in range(fat_sz)]

        out: Dict[str, bytes] = {}

        def walk(off: int, sz: int, prefix: str) -> None:
            for i in range(off, off + sz):
                _, o, s, fl, nm = fat[i]
                name = nm.split(b"\x00", 1)[0].decode("ascii").lower()
                rel = f"{prefix}/{name}" if prefix else name
                if fl & FLAG_DIRECTORY:
                    walk(o, s, rel)
                else:
                    f.seek(o)
                    out[rel] = f.read(s)

        walk(root_off, root_sz, "")
        return out


def extract_campaign_signs(raw: bytes) -> bytes:
    """Keep only campaign sign sections ([80100], [80101]) so PvP signs stay untouched."""
    text = raw.decode("cp1251")
    kept: List[str] = []
    keep = False
    for line in text.splitlines(keepends=True):
        stripped = line.strip()
        if stripped.startswith("[") and "]" in stripped:
            tag = stripped[1:stripped.index("]")]
            keep = tag in ("80100", "80101")
        if keep:
            kept.append(line)
    result = "".join(kept).strip() + "\r\n"
    return result.encode("cp1251")


def extract_town1_globalmap(raw: bytes) -> bytes:
    """Keep only #town1 / #description1 so base globalmap.txt stays untouched."""
    text = raw.decode("cp1251")
    idx = text.find("#town1")
    if idx == -1:
        raise ValueError("globalmap.txt does not contain #town1")
    chunk = text[idx:].strip() + "\r\n"
    return chunk.encode("cp1251")


def write_res(path: str, files: Dict[str, bytes]) -> None:
    # Build directory tree (all names lowercased, validated <= 15 ASCII chars).
    tree: dict = {}
    for rel, payload in files.items():
        parts = [p.lower() for p in rel.replace("\\", "/").split("/") if p]
        for seg in parts:
            if len(seg) > 15:
                raise ValueError(f"Path segment exceeds 15-char .res limit: '{seg}' in '{rel}'")
            seg.encode("ascii")
        cur = tree
        for seg in parts[:-1]:
            cur = cur.setdefault(seg, {})
            if not isinstance(cur, dict):
                raise ValueError(f"Path collision at '{seg}' in '{rel}'")
        cur[parts[-1]] = payload

    # Write file payloads first starting at offset 24 (after the 24-byte header).
    # Then lay out the FAT in BFS/level order so every directory's children are contiguous
    # and sorted lexicographically by ASCII name (FLAG_DIRECTORY | FLAG_SORTED).
    payload_blobs: List[bytes] = []
    file_offsets: Dict[Tuple[str, ...], Tuple[int, int]] = {}
    cur_off = 24

    def assign_payloads(node: dict, prefix: Tuple[str, ...]) -> None:
        nonlocal cur_off
        for name in sorted(node.keys()):
            val = node[name]
            key = prefix + (name,)
            if isinstance(val, dict):
                assign_payloads(val, key)
            else:
                file_offsets[key] = (cur_off, len(val))
                payload_blobs.append(val)
                cur_off += len(val)

    assign_payloads(tree, ())
    fat_offset = cur_off

    fat_entries: List[bytes] = []

    def emit_dir(node: dict, prefix: Tuple[str, ...]) -> Tuple[int, int]:
        names = sorted(node.keys())
        start_idx = len(fat_entries)
        # Reserve slots for this directory's children so they stay contiguous.
        for _ in names:
            fat_entries.append(b"")
        for idx_offset, name in enumerate(names):
            val = node[name]
            key = prefix + (name,)
            name_bytes = name.encode("ascii")
            name_padded = name_bytes + b"\x00" * (16 - len(name_bytes))
            if isinstance(val, dict):
                child_off, child_cnt = emit_dir(val, key)
                entry = struct.pack(
                    "<4I16s",
                    0,
                    child_off,
                    child_cnt,
                    FLAG_DIRECTORY | FLAG_SORTED,
                    name_padded,
                )
            else:
                f_off, f_sz = file_offsets[key]
                entry = struct.pack("<4I16s", 0, f_off, f_sz, 0, name_padded)
            fat_entries[start_idx + idx_offset] = entry
        return start_idx, len(names)

    root_off, root_cnt = emit_dir(tree, ())
    header = struct.pack(
        "<6I",
        RES_MAGIC,
        root_off,
        root_cnt,
        FLAG_DIRECTORY | FLAG_SORTED,
        fat_offset,
        len(fat_entries),
    )

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as f:
        f.write(header)
        for blob in payload_blobs:
            f.write(blob)
        for entry in fat_entries:
            f.write(entry)


def main() -> int:
    ap = argparse.ArgumentParser(description="Build campaign_a2.res client pack.")
    ap.add_argument("--scenario-res", required=True, help="Path to vanilla scenario.res")
    ap.add_argument("--graphics-res", required=True, help="Path to vanilla graphics.res")
    ap.add_argument("--client-data", required=True, help="Path to client data/ dir with locale/en/sfx/characters, signs.txt, globalmap.txt")
    ap.add_argument("--out", required=True, help="Output path for campaign_a2.res")
    args = ap.parse_args()

    packed: Dict[str, bytes] = {}

    # 1. All files from vanilla scenario.res -> scenario/*
    scen_files = read_res(args.scenario_res)
    for rel, data in scen_files.items():
        packed[f"scenario/{rel}"] = data
    print(f"  + scenario/*: {len(scen_files)} files ({sum(len(v) for v in scen_files.values()) / 1024 / 1024:.2f} MB)")

    # 2. Global map sprites/pathmaps from vanilla graphics.res -> graphics/global.map/*
    gfx_files = read_res(args.graphics_res)
    gmap_count = 0
    gmap_bytes = 0
    for rel, data in gfx_files.items():
        if rel.startswith("global.map/"):
            packed[f"graphics/{rel}"] = data
            gmap_count += 1
            gmap_bytes += len(data)
    if gmap_count == 0:
        raise RuntimeError("No global.map/* entries found in graphics.res")
    print(f"  + graphics/global.map/*: {gmap_count} files ({gmap_bytes / 1024 / 1024:.2f} MB)")

    # 3. English character confirmation/order voices -> locale/en/sfx/characters/*
    en_voices_dir = os.path.join(args.client_data, "locale", "en", "sfx", "characters")
    if not os.path.isdir(en_voices_dir):
        raise RuntimeError(f"Missing EN voice dir: {en_voices_dir}")
    voice_count = 0
    voice_bytes = 0
    for root, _, filenames in os.walk(en_voices_dir):
        for fn in filenames:
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, en_voices_dir).replace("\\", "/").lower()
            with open(full, "rb") as f:
                data = f.read()
            packed[f"locale/en/sfx/characters/{rel}"] = data
            voice_count += 1
            voice_bytes += len(data)
    print(f"  + locale/en/sfx/characters/*: {voice_count} files ({voice_bytes / 1024 / 1024:.2f} MB)")

    # 4. Campaign mission texts (locale/{en,ru}/mission*.txt) + signs & globalmap supplement
    mission_count = 0
    mission_bytes = 0
    for lang in ("en", "ru"):
        loc_dir = os.path.join(args.client_data, "locale", lang)
        for fn in sorted(os.listdir(loc_dir)):
            fl = fn.lower()
            if fl.startswith("mission") and fl.endswith(".txt"):
                with open(os.path.join(loc_dir, fn), "rb") as f:
                    data = f.read()
                packed[f"locale/{lang}/{fl}"] = data
                mission_count += 1
                mission_bytes += len(data)

        signs_src = os.path.join(loc_dir, "signs.txt")
        with open(signs_src, "rb") as f:
            packed[f"locale/{lang}/signs.txt"] = extract_campaign_signs(f.read())

        gmap_src = os.path.join(loc_dir, "globalmap.txt")
        with open(gmap_src, "rb") as f:
            packed[f"locale/{lang}/globalmap.txt"] = extract_town1_globalmap(f.read())
    print(f"  + locale/{{en,ru}}/mission*.txt: {mission_count} files ({mission_bytes / 1024 / 1024:.2f} MB)")
    print("  + locale/{en,ru}/{signs.txt, globalmap.txt}: 4 files")

    write_res(args.out, packed)

    # Round-trip verification
    verify = read_res(args.out)
    if set(verify.keys()) != set(packed.keys()):
        raise RuntimeError("Round-trip key mismatch!")
    for k, v in packed.items():
        if verify[k] != v:
            raise RuntimeError(f"Round-trip data mismatch for {k}!")

    out_mb = os.path.getsize(args.out) / 1024 / 1024
    print(f"Wrote {args.out}: {len(packed)} files, {out_mb:.2f} MB (round-trip verified OK)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
