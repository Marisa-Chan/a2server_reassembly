#!/usr/bin/env python3
"""Stamp unique `itemlore` (modifier 38) treasure IDs (1..31) onto all
QUEST_TREASURE (3667) items across servers 6-10 ALM maps in rom2maps.

One-off script.

Usage:
    python tool/stamp_treasures.py --dry-run
    python tool/stamp_treasures.py --maps-root path/to/a2/rom2maps
"""

import argparse
import os
import struct
import sys

QUEST_TREASURE_ID = 3667
MODIFIER_ITEMLORE = 38

SEC_GENERAL = 0
SEC_SACKS = 8
SEC_EFFECTS = 9

# Canonical assignment matching src/core/treasures.h (IDs 1..31).
# Maps in 7_t1 share one ID per unique level layout.
MAP_TREASURE_IDS = {
    # Server 6: 6_horror (8 unique)
    ("6_horror", "cross_t1.alm"): [1, 2],
    ("6_horror", "forbland_t1.alm"): [3, 4],
    ("6_horror", "heaven_t1.alm"): [5, 6],
    ("6_horror", "wsruined_t1.alm"): [7, 8],
    # Server 7: 7_t1 (5 unique levels across 16 maps)
    ("7_t1", "1_astral_w_shield.alm"): [9],
    ("7_t1", "6_astral_m_cape.alm"): [9],
    ("7_t1", "11_astral_w_bracers.alm"): [9],
    ("7_t1", "15_astral_m_amu.alm"): [9],
    ("7_t1", "2_havec_m_cap.alm"): [10],
    ("7_t1", "7_havec_w_mail.alm"): [10],
    ("7_t1", "12_havec_w_amu.alm"): [10],
    ("7_t1", "3_rara_w_helm.alm"): [11],
    ("7_t1", "8_rara_m_gloves.alm"): [11],
    ("7_t1", "13_rara_w_boots.alm"): [11],
    ("7_t1", "4_rodion_m_dress.alm"): [12],
    ("7_t1", "9_rodion_w_gauntlets.alm"): [12],
    ("7_t1", "14_rodion_w_ring.alm"): [12],
    ("7_t1", "5_formic_w_cuirass.alm"): [13],
    ("7_t1", "10_formic_m_shoes.alm"): [13],
    ("7_t1", "16_formic_m_ring.alm"): [13],
    # Server 8: 8_t2 (6 unique)
    ("8_t2", "dl_t1.alm"): [14, 15, 16],
    ("8_t2", "randr_t1.alm"): [17, 18, 19],
    # Server 9: 9_t3 (9 unique)
    ("9_t3", "citadel_t2.alm"): [20, 21, 22],
    ("9_t3", "life_t2.alm"): [23, 24, 25],
    ("9_t3", "niagara_t2.alm"): [26, 27, 28],
    # Server 10: 10_t4 (3 unique)
    ("10_t4", "grave_t1.alm"): [29],
    ("10_t4", "ktd_t1.alm"): [30],
    ("10_t4", "mount_t1.alm"): [31],
}


def _consume_section(raw: bytes, pos: int, sec_id: int, sec_size: int, version: int, counts: dict) -> int:
    """Advance stream offset past a section using exact src/alm.cpp read order."""
    if sec_id == SEC_GENERAL:
        start = pos
        vals = struct.unpack_from("<12i", raw, pos)
        pos += 48
        counts["width"] = vals[0]
        counts["height"] = vals[1]
        counts["players"] = vals[7]
        counts["buildings"] = vals[8]
        counts["units"] = vals[9]
        counts["triggers"] = vals[10]
        counts["sacks"] = vals[11]
        if version >= 1150:
            (counts["groups"],) = struct.unpack_from("<i", raw, pos)
            pos += 4
        if version >= 1230:
            counts["taverns"], counts["shops"], counts["pointers"] = struct.unpack_from("<3i", raw, pos)
            pos += 12
        if version >= 1300:
            (counts["music"],) = struct.unpack_from("<i", raw, pos)
            pos += 4
        pos += 64 + 8 # map_name[64] + recommended_player_count + map_level
        if version >= 1160:
            pos += 8 # id0_unk1, id0_unk2
        pos += 512 # map_author[512]
        return pos
    if sec_id == 1: # landscape
        return pos + counts["width"] * counts["height"] * 2
    if sec_id in (2, 3): # heights, objects
        return pos + sec_size
    if sec_id == 4: # buildings
        for _ in range(counts["buildings"]):
            _, _, type_flags, _, _, _ = struct.unpack_from("<IIIHIH", raw, pos)
            pos += 20
            if type_flags == 0x21 or (type_flags & 0x01000000) != 0:
                pos += 8
        return pos
    if sec_id == 5: # players
        # color(4) + flags(4) + gold(4) + name(32) + diplomacy(16*2) = 76
        return pos + counts["players"] * 76
    if sec_id == 6: # units
        for _ in range(counts["units"]):
            pos += 16 # x(4), y(4), type_id(2), face(2), flags1(4)
            if version >= 1150:
                pos += 4
            if version >= 987:
                pos += 4
            pos += 16 # player_id(4), sack_id(4), rotation(4), hp(2), max_hp(2)
            if version < 1100:
                pos += 4 # raw_0x24, raw_0x26
                if version >= 951:
                    pos += 4
                pos += 6 # 0x28..0x2d
                if version >= 985:
                    pos += 1
                pos += 13 # 0x2f, 0x30, 0x31[6], 0x37[5]
            pos += 4 if version >= 1110 else 2
            pos += 4 # group_id
        return pos
    if sec_id == 7: # logic
        # MapLogicData: name(64) + type_id(4) + index(4) + exec_once(4) + arg_vals(40) + arg_types(40) + arg_names(640) = 796
        (inst_cnt,) = struct.unpack_from("<i", raw, pos)
        pos += 4 + inst_cnt * 796
        (chk_cnt,) = struct.unpack_from("<i", raw, pos)
        pos += 4 + chk_cnt * 796
        # MapLogicTrigger: name(128) + check_ids(24) + instance_ids(16) + ops(12) + exec_once(4) = 184
        (trig_cnt,) = struct.unpack_from("<i", raw, pos)
        pos += 4 + trig_cnt * 184
        return pos
    if sec_id == SEC_SACKS:
        for _ in range(counts["sacks"]):
            (item_count,) = struct.unpack_from("<i", raw, pos)
            pos += 16 + (4 if version >= 989 else 0) + item_count * 10
        return pos
    if sec_id == SEC_EFFECTS:
        (num_effects,) = struct.unpack_from("<i", raw, pos)
        pos += 4
        for _ in range(num_effects):
            if version > 989:
                pos += 4
            pos += 18 # trap_x(4), trap_y(4), values(6), type_and_strength(4)
            (num_mods,) = struct.unpack_from("<i", raw, pos)
            pos += 4 + num_mods * 6
        return pos
    if sec_id == 10: # groups
        return pos + counts["groups"] * 16
    if sec_id == 11: # inns_shops
        return pos + counts["taverns"] * 12 + counts["shops"] * 84 + counts["pointers"] * 12
    if sec_id == 12: # music
        return pos + (1 + counts["music"]) * 28
    return pos + sec_size


def parse_alm(raw: bytes):
    if len(raw) < 20 or raw[:4] != b"M7R\x00":
        raise ValueError("Not a valid M7R ALM file")
    sig, gap, section_count, version = struct.unpack_from("<4s8sII", raw, 0)
    pos = 20
    sections = []
    counts = {
        "width": 0, "height": 0, "players": 0, "buildings": 0, "units": 0,
        "triggers": 0, "sacks": 0, "groups": 0, "taverns": 0, "shops": 0,
        "pointers": 0, "music": 0,
    }
    for _ in range(section_count):
        if version == 0x3E8:
            sec_size_a, sig_a, val1, sec_id, sec_size = struct.unpack_from("<5I", raw, pos)
            alm_size = sig_a
            sec_sig = sec_size_a
        else:
            val1, alm_size, sec_size, sec_id, sec_sig = struct.unpack_from("<5I", raw, pos)
        pos += 20
        end = _consume_section(raw, pos, sec_id, sec_size, version, counts)
        if end > len(raw):
            raise ValueError(f"Truncated section {sec_id}: {end} > {len(raw)}")
        body = raw[pos:end]
        pos = end
        sections.append({
            "val1": val1,
            "alm_size": alm_size,
            "orig_sec_size": sec_size,
            "sec_id": sec_id,
            "signature": sec_sig,
            "body": body,
            "modified": False,
        })
    trailing = raw[pos:]
    return {
        "sig": sig,
        "gap": gap,
        "version": version,
        "sections": sections,
        "trailing": trailing,
        "counts": counts,
    }


def get_sack_count(alm):
    return alm["counts"]["sacks"]


def parse_effects(body: bytes, version: int):
    pos = 0
    (num_effects,) = struct.unpack_from("<i", body, pos)
    pos += 4
    effects = []
    for _ in range(num_effects):
        effect_id = 0
        if version > 989:
            (effect_id,) = struct.unpack_from("<I", body, pos)
            pos += 4
        trap_x, trap_y = struct.unpack_from("<II", body, pos)
        pos += 8
        values = body[pos:pos + 6]
        pos += 6
        (type_and_strength,) = struct.unpack_from("<I", body, pos)
        pos += 4
        (num_mods,) = struct.unpack_from("<i", body, pos)
        pos += 4
        mods = []
        for _ in range(num_mods):
            x, y, flags = struct.unpack_from("<HHH", body, pos)
            pos += 6
            mods.append([x, y, flags])
        effects.append({
            "effect_id": effect_id,
            "trap_x": trap_x,
            "trap_y": trap_y,
            "values": values,
            "type_and_strength": type_and_strength,
            "mods": mods,
        })
    if pos != len(body):
        raise ValueError(f"Effects parse mismatch: {pos} != {len(body)}")
    return effects


def serialize_effects(effects, version: int) -> bytes:
    parts = [struct.pack("<i", len(effects))]
    for eff in effects:
        if version > 989:
            parts.append(struct.pack("<I", eff["effect_id"]))
        parts.append(struct.pack("<II", eff["trap_x"], eff["trap_y"]))
        parts.append(eff["values"])
        parts.append(struct.pack("<I", eff["type_and_strength"]))
        parts.append(struct.pack("<i", len(eff["mods"])))
        for x, y, flags in eff["mods"]:
            parts.append(struct.pack("<HHH", x, y, flags))
    return b"".join(parts)


def parse_sacks(body: bytes, sack_count: int, version: int):
    pos = 0
    sacks = []
    for _ in range(sack_count):
        item_count, unit_id, x, y = struct.unpack_from("<iIII", body, pos)
        pos += 16
        gold = 0
        if version >= 989:
            (gold,) = struct.unpack_from("<I", body, pos)
            pos += 4
        items = []
        for _ in range(item_count):
            item_id, wielded, effect_id = struct.unpack_from("<IHI", body, pos)
            pos += 10
            items.append([item_id, wielded, effect_id])
        sacks.append({
            "unit_id": unit_id,
            "x": x,
            "y": y,
            "gold": gold,
            "items": items,
        })
    if pos != len(body):
        raise ValueError(f"Sacks parse mismatch: {pos} != {len(body)}")
    return sacks


def serialize_sacks(sacks, version: int) -> bytes:
    parts = []
    for sack in sacks:
        parts.append(struct.pack("<iIII", len(sack["items"]), sack["unit_id"], sack["x"], sack["y"]))
        if version >= 989:
            parts.append(struct.pack("<I", sack["gold"]))
        for item_id, wielded, effect_id in sack["items"]:
            parts.append(struct.pack("<IHI", item_id, wielded, effect_id))
    return b"".join(parts)


def serialize_alm(alm) -> bytes:
    parts = [struct.pack("<4s8sII", alm["sig"], alm["gap"], len(alm["sections"]), alm["version"])]
    for sec in alm["sections"]:
        sec_size = len(sec["body"]) if sec.get("modified", True) else sec["orig_sec_size"]
        if alm["version"] == 0x3E8:
            parts.append(struct.pack("<5I", sec["signature"], sec["alm_size"], sec["val1"], sec["sec_id"], sec_size))
        else:
            parts.append(struct.pack("<5I", sec["val1"], sec["alm_size"], sec_size, sec["sec_id"], sec["signature"]))
        parts.append(sec["body"])
    parts.append(alm["trailing"])
    return b"".join(parts)


def stamp_map(path: str, expected_ids, dry_run: bool):
    with open(path, "rb") as f:
        raw = f.read()

    alm = parse_alm(raw)
    version = alm["version"]
    sack_count = get_sack_count(alm)

    eff_sec_idx = None
    sack_sec_idx = None
    for i, sec in enumerate(alm["sections"]):
        if sec["sec_id"] == SEC_EFFECTS:
            eff_sec_idx = i
        elif sec["sec_id"] == SEC_SACKS:
            sack_sec_idx = i

    if sack_sec_idx is None:
        raise ValueError(f"{path}: missing sacks section")

    if eff_sec_idx is None:
        # Insert an empty effects section right before sacks (alm.cpp loads effects before sacks).
        alm["sections"].insert(sack_sec_idx, {
            "val1": 5,
            "alm_size": alm["sections"][sack_sec_idx]["alm_size"],
            "sec_id": SEC_EFFECTS,
            "signature": alm["sections"][sack_sec_idx]["signature"],
            "body": struct.pack("<i", 0),
        })
        eff_sec_idx = sack_sec_idx
        sack_sec_idx += 1
    elif eff_sec_idx > sack_sec_idx:
        raise ValueError(f"{path}: effects section appears after sacks section")

    effects = parse_effects(alm["sections"][eff_sec_idx]["body"], version)
    sacks = parse_sacks(alm["sections"][sack_sec_idx]["body"], sack_count, version)

    # Collect all QUEST_TREASURE slots in deterministic sack/item order.
    slots = []
    for s_idx, sack in enumerate(sacks):
        for i_idx, item in enumerate(sack["items"]):
            if item[0] == QUEST_TREASURE_ID:
                slots.append((s_idx, i_idx))

    if len(slots) != len(expected_ids):
        raise ValueError(f"{path}: found {len(slots)} treasures, expected {len(expected_ids)}")

    changed = False
    for (s_idx, i_idx), tid in zip(slots, expected_ids):
        sack = sacks[s_idx]
        item = sack["items"][i_idx]
        eff_idx = item[2]
        if eff_idx == 0:
            new_eff = {
                "effect_id": i_idx,
                "trap_x": 0,
                "trap_y": 0,
                "values": b"\x00" * 6,
                "type_and_strength": 0,
                "mods": [[MODIFIER_ITEMLORE, tid, 0]],
            }
            effects.append(new_eff)
            item[2] = len(effects) # 1-based index
            changed = True
        else:
            eff = effects[eff_idx - 1]
            found_mod = False
            for mod in eff["mods"]:
                if mod[0] == MODIFIER_ITEMLORE:
                    found_mod = True
                    if mod[1] != tid or mod[2] != 0:
                        mod[1] = tid
                        mod[2] = 0
                        changed = True
                    break
            if not found_mod:
                eff["mods"].append([MODIFIER_ITEMLORE, tid, 0])
                changed = True

    alm["sections"][eff_sec_idx]["body"] = serialize_effects(effects, version)
    alm["sections"][eff_sec_idx]["modified"] = True
    alm["sections"][sack_sec_idx]["body"] = serialize_sacks(sacks, version)
    alm["sections"][sack_sec_idx]["modified"] = True
    out = serialize_alm(alm)

    # Verify round-trip read-back before touching disk.
    verify_alm = parse_alm(out)
    v_eff = parse_effects(verify_alm["sections"][eff_sec_idx]["body"], verify_alm["version"])
    v_sacks = parse_sacks(verify_alm["sections"][sack_sec_idx]["body"], get_sack_count(verify_alm), verify_alm["version"])
    verified_ids = []
    for s_idx, i_idx in slots:
        e_id = v_sacks[s_idx]["items"][i_idx][2]
        assert e_id > 0, "Missing effect index after stamp"
        mods = [m[1] for m in v_eff[e_id - 1]["mods"] if m[0] == MODIFIER_ITEMLORE]
        assert len(mods) == 1, f"Expected 1 itemlore mod, got {mods}"
        verified_ids.append(mods[0])
    assert verified_ids == expected_ids, f"Round-trip mismatch: {verified_ids} != {expected_ids}"

    if not dry_run and changed:
        with open(path, "wb") as f:
            f.write(out)

    return changed, verified_ids, [(sacks[s]["unit_id"], s, i) for s, i in slots]


def main():
    parser = argparse.ArgumentParser(description="Stamp unique treasure itemlore IDs onto rom2maps servers 6-10.")
    parser.add_argument(
        "--maps-root",
        default=r"C:\Users\ikacn\Desktop\stuff\a2\rom2maps",
        help="Path to rom2maps root directory",
    )
    parser.add_argument("--dry-run", action="store_true", help="Inspect and verify without writing files")
    args = parser.parse_args()

    # Check that every .alm file in 6_horror..10_t4 is accounted for.
    expected_folders = ["6_horror", "7_t1", "8_t2", "9_t3", "10_t4"]
    seen_keys = set()
    for folder in expected_folders:
        fdir = os.path.join(args.maps_root, folder)
        if not os.path.isdir(fdir):
            print(f"ERROR: missing folder {fdir}", file=sys.stderr)
            return 1
        for fn in sorted(os.listdir(fdir)):
            if not fn.lower().endswith(".alm"):
                continue
            key = (folder, fn)
            seen_keys.add(key)
            if key not in MAP_TREASURE_IDS:
                print(f"ERROR: unmapped ALM file {folder}/{fn}", file=sys.stderr)
                return 1

    missing = set(MAP_TREASURE_IDS.keys()) - seen_keys
    if missing:
        print(f"ERROR: expected ALM files not found: {sorted(missing)}", file=sys.stderr)
        return 1

    updated = 0
    for (folder, fn), tids in MAP_TREASURE_IDS.items():
        path = os.path.join(args.maps_root, folder, fn)
        changed, verified, info = stamp_map(path, tids, args.dry_run)
        status = "WOULD UPDATE" if (args.dry_run and changed) else ("UPDATED" if changed else "UNCHANGED")
        if changed:
            updated += 1
        print(f"[{status:12s}] {folder}/{fn}: ids={verified} slots={info}")

    print(f"Done. {len(MAP_TREASURE_IDS)} maps checked, {updated} {'would be ' if args.dry_run else ''}updated.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
