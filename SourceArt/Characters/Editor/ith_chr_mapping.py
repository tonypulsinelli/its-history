"""ith_chr_mapping -- pure functions that turn a cast entry (our genetic look,
from Libs/Characters via Data/Characters/cast.json) into a MetaHuman edit plan.
No `unreal` here: unit-tested in SourceArt/Characters/Tools/tests.
It's History, a game by Apoth/TP.
"""
from __future__ import annotations

import hashlib
import re

ADULT_BANDS = ("teen", "adult")


def asset_name(entry) -> str:
    name = re.sub(r"[^A-Za-z0-9]", "", entry["name"]) or "Person"
    age = entry["age"]
    age_txt = ("%g" % age).replace(".", "p")
    return "MHC_ITH_%s_%s" % (name, age_txt)


def stable_index(key: str, count: int) -> int:
    """Deterministic pick from a string key (Python's hash() is salted per run)."""
    if count <= 0:
        return -1
    digest = hashlib.sha256(key.encode("utf-8")).digest()
    return int.from_bytes(digest[:8], "big") % count


def tokens(text: str):
    return [t for t in re.split(r"[^a-z0-9]+", str(text).lower()) if t]


NOT_HEAD_HAIR = ("brow", "lash", "beard", "moustache", "mustache", "stubble", "fuzz", "peachfuzz", "goatee")


def leaf(path: str) -> str:
    """Asset name only: '/A/B/WI_Tee.WI_Tee' -> 'WI_Tee'. Folder names never match."""
    return str(path).replace("\\", "/").rsplit("/", 1)[-1].split(".", 1)[0]


def is_head_hair(path: str) -> bool:
    name = leaf(path).lower()
    return any(k in name for k in ("hair", "groom")) and not any(k in name for k in NOT_HEAD_HAIR)


def keyword_hit(keyword: str, candidate: str) -> bool:
    """True when every token of keyword appears in the candidate's asset name
    (not its folders), as a word or a word prefix ('sneaker' hits 'Sneakers_Low')."""
    cand = tokens(leaf(candidate))
    for k in tokens(keyword):
        if not any(c.startswith(k) for c in cand):
            return False
    return True


def pick_item(keywords, items, key: str):
    """First keyword with any match wins; ties between matches broken by a stable
    pick on key so a family doesn't all wear the same item."""
    for kw in keywords:
        hits = sorted(i for i in items if keyword_hit(kw, i))
        if hits:
            return hits[stable_index(key + "|" + kw, len(hits))]
    return None


def garment_keywords(slot_rules, garment_name: str):
    """MetaHuman keywords for one of our garments, or [] if the slot is skipped."""
    ours = tokens(garment_name)
    for rule in slot_rules.get("rules", []):
        if any(any(t.startswith(o.replace("-", "")) or t == o for t in ours) for o in rule["ours"]):
            return list(rule["metahuman"])
    return list(slot_rules.get("fallback", []))


def body_plan(entry):
    mh = entry["metahuman"]
    band = mh["bodyBand"]
    plan = {
        "band": band,
        "constraints": {"height": entry["heightCm"], "chest": mh["chestCm"],
                        "waist": mh["waistCm"], "hips": mh["hipsCm"]},
        # Child bands: MetaHuman can't make child bodies. Build at the smallest
        # adult body with the child's girth shares; body_bands.json gives the
        # child proportions at runtime (see CHARACTERS.md section 6).
        "needsBodyBands": band not in ADULT_BANDS,
    }
    if plan["needsBodyBands"]:
        # Keep the child's chest/waist/hip shares of height but on the shortest
        # adult frame (the script clamps to the probe's real minimum).
        h = entry["heightCm"]
        plan["constraints"] = {"height": 0.0,  # 0 = use the constraint's minimum
                               "chestShare": mh["chestCm"] / h,
                               "waistShare": mh["waistCm"] / h,
                               "hipsShare": mh["hipsCm"] / h}
    return plan


def plan_for(entry, wardrobe_sets, wardrobe_items=(), groom_items=()):
    """Full edit plan for one cast entry. wardrobe_items / groom_items are the
    asset names the probe found (empty outside the editor)."""
    mh = entry["metahuman"]
    key = entry.get("faceKey") or mh.get("faceKey") or entry["name"]
    plan = {
        "asset": asset_name(entry),
        "sex": entry["sex"],
        "age": entry["age"],
        "body": body_plan(entry),
        "skin": {"tone": mh["skinTone"], "undertone": mh["skinUndertone"],
                 "freckles": entry.get("freckles", 0.0), "wrinkles": entry.get("wrinkles", 0.0)},
        "eyes": {"iris": mh["iris"], "left": entry.get("eyeL"), "right": entry.get("eyeR")},
        "hair": {"family": mh["groom"], "melanin": mh["melanin"], "redness": mh["redness"],
                 "whiteness": mh["whiteness"], "bald": entry.get("bald", 0.0)},
        "faceKey": key,
        "clothes": [],
        "skipped": [],
    }
    grooms = wardrobe_sets["grooms"]
    hair_kw = grooms["bald"] if plan["hair"]["bald"] > 0.7 else grooms["byFamily"].get(mh["groom"], [])
    plan["hair"]["item"] = pick_item(hair_kw, groom_items, key) if groom_items else None
    plan["hair"]["keywords"] = hair_kw
    slots = wardrobe_sets["slots"]
    for piece in entry.get("outfit", []):
        rules = slots.get(piece["slot"])
        if rules is None or not rules.get("metahumanSlot"):
            plan["skipped"].append(piece["name"])
            continue
        kws = garment_keywords(rules, piece["name"])
        item = pick_item(kws, wardrobe_items, key + piece["slot"]) if wardrobe_items else None
        if item is None and piece["slot"] == "fullbody" and wardrobe_items:
            split = rules.get("splitIfMissing", {})
            for sub_slot, sub_name in sorted(split.items()):
                sub_kws = garment_keywords(slots[sub_slot], sub_name)
                sub_item = pick_item(sub_kws, wardrobe_items, key + sub_slot)
                plan["clothes"].append({"ours": piece["name"], "slot": sub_slot, "colour": piece.get("colour"),
                                        "keywords": sub_kws, "item": sub_item})
            continue
        plan["clothes"].append({"ours": piece["name"], "slot": piece["slot"], "colour": piece.get("colour"),
                                "keywords": kws, "item": item})
    return plan
