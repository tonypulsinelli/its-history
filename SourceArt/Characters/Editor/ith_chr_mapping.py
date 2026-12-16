"""ith_chr_mapping -- pure functions that turn a cast entry (our genetic look,
from Libs/Characters via Data/Characters/cast.json) into a MetaHuman edit plan.
No `unreal` here: unit-tested in SourceArt/Characters/Tools/tests.
It's History, a game by Apoth/TP.
"""
from __future__ import annotations

import hashlib
import math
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
    """Lower-case words; CamelCase is split too ('MensShirt' -> mens, shirt)."""
    text = re.sub(r"([a-z0-9])([A-Z])", r"\1 \2", str(text))
    return [t for t in re.split(r"[^a-z0-9]+", text.lower()) if t]


def leaf(path: str) -> str:
    """Asset name only: '/A/B/WI_Tee.WI_Tee' -> 'WI_Tee'. Folder names never match."""
    return str(path).replace("\\", "/").rsplit("/", 1)[-1].split(".", 1)[0]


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
                        "waist": mh["waistCm"], "hip": mh["hipsCm"]},
        # Unitless body sliders (UE 5.8.4): sex, and fat from our body mass.
        # + is feminine: confirmed by the presets' sliders on the PC (16 Dec 2026).
        "shape": {"masculine/feminine": (-1.2 if entry["sex"] == "m" else 1.2) * (0.25 if entry["age"] < 12 else 1.0),
                  "fat": round((entry.get("bodyMass", 0.5) - 0.5) * 3.0, 3)},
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
                               "hipShare": mh["hipsCm"] / h}
    return plan


def srgb_to_linear(hexstr: str):
    h = hexstr.lstrip("#")
    out = []
    for i in range(3):
        c = int(h[2 * i:2 * i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return tuple(out)


FEMININE_WORDS = ("female", "women", "womens", "woman", "ladies", "girl", "girls")
MASCULINE_WORDS = ("male", "men", "mens", "man", "boy", "boys")


def item_dress(path: str, overrides=None) -> str:
    """'f', 'm' or 'any' from words in a wardrobe item's asset name.
    overrides: {word: 'f'|'m'} for items whose names carry no sex word."""
    words = tokens(leaf(path))
    flat = "".join(words)
    for w in sorted(overrides or {}):
        # substring, not whole word: Epic's Fab items run words together (WI_OA_TCrop3QSlv, WI_OA_Yogaakn)
        if w in flat:
            return overrides[w]
    # Epic's legacy prefix: WI_F_Blouse / WI_M_Shirt (only right after WI_; grooms
    # use _S_/_M_/_L_ later in the name for length).
    if len(words) > 2 and words[0] == "wi" and words[1] in ("f", "m"):
        return words[1]
    toks = set(words)
    if toks & set(FEMININE_WORDS):
        return "f"
    if toks & set(MASCULINE_WORDS):
        return "m"
    return "any"


def wearable(items, sex: str, overrides=None):
    """Conventional dress: drop items named for the other sex."""
    return [i for i in items if item_dress(i, overrides) in ("any", sex)]


def outfit_plan(entry, sets, outfit_items, key):
    """Our garments become MetaHuman wardrobe items in the 'Outfits' slot, one
    per piece (layered: top, bottom, outer, shoes; or a full-body piece). A
    body part no piece covers gets the slot's generic fallback item, and if the
    body is still not covered the default garment goes underneath."""
    slots = sets["slots"]
    palette = sets["palette"]
    sex = "m" if entry["sex"] == "m" else "f"
    items = [i for i in wearable(outfit_items, sex, sets.get("itemDress")) if not any(keyword_hit(d, i) for d in sets["outfitDefault"])]
    if entry["age"] < sets.get("noCropOrYogaUnder", 13):  # children: no crop tops or yoga pants
        items = [i for i in items if not any(w in "".join(tokens(leaf(i))) for w in ("crop", "yoga"))]
    order = sets["outfitOrder"]
    pieces = sorted((p for p in entry.get("outfit", []) if slots.get(p["slot"], {}).get("usedForOutfit")),
                    key=lambda p: order.index(p["slot"]))
    plan_pieces = []
    taken = set()

    def choose(kws, salt):
        free = [i for i in items if i not in taken]
        hit = pick_item(kws, free, key + "|" + salt) if free else None
        if hit:
            taken.add(hit)
        return hit

    for p in pieces:
        kws = garment_keywords(slots[p["slot"]], p["name"])
        colour = p.get("colour") if p.get("colour") in palette else None
        plan_pieces.append({"ours": p["name"], "slot": p["slot"], "colour": colour,
                            "keywords": kws, "item": choose(kws, p["slot"])})
    covered = {x["slot"] for x in plan_pieces if x["item"]}
    if "fullbody" in covered:
        covered |= {"top", "bottom"}
    first = next((x["colour"] for x in plan_pieces if x["colour"]), None)
    for part in ("top", "bottom"):
        if part not in covered and slots[part].get("fallback"):
            hit = choose(slots[part]["fallback"], "fallback-" + part)
            if hit:
                covered.add(part)
                plan_pieces.append({"ours": "(generic %s)" % part, "slot": part, "colour": first,
                                    "keywords": list(slots[part]["fallback"]), "item": hit})
    default = None
    if not {"top", "bottom"} <= covered and outfit_items:
        default = pick_item(sets["outfitDefault"], outfit_items, key + "|default")
    colours = [x["colour"] for x in plan_pieces if x["colour"]]
    return {
        "pieces": plan_pieces,
        "default": default,
        "primary": colours[0] if colours else None,
        "secondary": colours[1] if len(colours) > 1 else None,
        "skipped": [p["name"] for p in entry.get("outfit", []) if p not in pieces],
    }


def pick_pool(keywords, items, key: str):
    """Stable pick from every item that matches any keyword (variety across a
    family, but the same person always gets the same item)."""
    hits = sorted({i for i in items for kw in keywords if keyword_hit(kw, i)})
    return hits[stable_index(key, len(hits))] if hits else None


def hair_keywords(entry, sets):
    h = sets["grooms"]["hair"]
    if entry["age"] < h["youngUntil"]:
        return h["young"]
    by_sex = h["m" if entry["sex"] == "m" else "f"]
    if entry.get("bald", 0.0) >= h["baldFrom"]:
        return by_sex["bald"]
    if entry["age"] >= h["elderFrom"]:
        return by_sex["elder"]
    return by_sex.get(entry["metahuman"]["groom"], by_sex["straight"])


def groom_plan(entry, sets, groom_items, key):
    """groom_items: {slot: [wardrobe item paths]}. Returns {slot: {keywords, item}}."""
    g = sets["grooms"]
    sex = "m" if entry["sex"] == "m" else "f"
    want = {"Hair": hair_keywords(entry, sets), "Eyebrows": g["eyebrows"][sex], "Eyelashes": g["eyelashes"][sex]}
    rule = g["beardFrom"]
    if sex == "m" and entry["age"] >= rule["minAge"] and entry.get("beard", 0.0) >= rule["minBeard"]:
        want["Beard"] = g["beard"]
    out = {}
    for slot, kws in sorted(want.items()):
        items = list(groom_items.get(slot, []))
        out[slot] = {"keywords": list(kws), "item": pick_pool(kws, items, key + "|" + slot) if items else None}
    return out


def face_direction(preset: str, keys):
    """A fixed pseudo-random direction in our face-value space for one preset,
    one value in -1..1 per face key (sha256, so it never changes between runs)."""
    out = []
    for k in keys:
        d = hashlib.sha256(("face|%s|%s" % (preset, k)).encode("utf-8")).digest()
        out.append(int.from_bytes(d[:4], "big") / 2147483647.5 - 1.0)
    return out


def face_plan(entry, bank):
    """Which MetaHuman presets this person's face blends, and how much.

    Uses the adult face values (faceAdult; the entry's own morphs if missing),
    so one person gets one face at every age. Each preset has a fixed direction
    in face-value space; the presets the face points at most win. Similar
    genes give similar blends, so kin look alike. Presets whose sex is not the
    person's (or 'any') are never used. Returns None if the bank is empty."""
    morphs = entry.get("faceAdult") or entry.get("morphs") or {}
    if not morphs:
        return None  # no face values: keep MetaHuman's default face rather than a fake blend
    keys = sorted(morphs)
    vec = [(float(morphs[k]) - 0.5) * 2.0 for k in keys]
    pool = [p for p in bank.get("presets", []) if p["sex"] in (entry["sex"], "any")]
    if not pool:
        return None
    blend = bank["blend"]
    n = max(1, len(keys))
    scored = []
    for p in pool:
        d = face_direction(p["name"], keys)
        scored.append((sum(a * b for a, b in zip(vec, d)) / n, p["name"]))
    scored.sort(key=lambda t: (-t[0], t[1]))
    root = bank["presetRoot"].rstrip("/")
    plan = {"strength": float(blend["strength"]),
            "ranked": [[name, round(sc, 6)] for sc, name in scored]}
    plan.update(pick_presets(plan["ranked"], blend, root))
    return plan


def pick_presets(ranked, blend, root, usable=None):
    """The blend from a ranked list [[name, score]] (best first): the first
    blend.count names (only those in usable, if given), weighted by
    exp(sharpness * (score - best)), the first at least minBaseWeight.
    Returns {"base", "presets"} or {"base": None, "presets": []}."""
    cand = [(sc, name) for name, sc in ranked if usable is None or name in usable]
    top = cand[:max(1, int(blend["count"]))]
    if not top:
        return {"base": None, "presets": []}
    best = top[0][0]
    raw = [math.exp(float(blend["sharpness"]) * (sc - best)) for sc, _ in top]
    total = sum(raw)
    weights = [r / total for r in raw]
    floor = float(blend.get("minBaseWeight", 0.0))
    if weights[0] < floor and len(weights) > 1:
        rest = sum(weights[1:])
        weights = [floor] + [w * (1.0 - floor) / rest for w in weights[1:]]
    return {"base": top[0][1],
            "presets": [{"name": name, "path": "%s/%s.%s" % (root, name, name), "weight": round(w, 4)}
                        for (_, name), w in zip(top, weights)]}


def _centroid(points):
    n = float(len(points))
    return tuple(sum(p[i] for p in points) / n for i in range(3))


def landmark_deltas(current, presets, strength=1.0):
    """Per-landmark moves (x, y, z) that take the current face toward the
    weighted blend of preset landmark sets [(name, weight, [(x, y, z)])].
    The blend's centre is put on the current centre first, so the face
    changes shape without the head moving. Sets with a different landmark
    count are skipped. Returns (deltas, [[name, weight] used]) or (None, [])."""
    target = [[0.0, 0.0, 0.0] for _ in current]
    used, total = [], 0.0
    for name, w, lm in presets:
        if not lm or len(lm) != len(current) or w <= 0.0:
            continue
        for t, q in zip(target, lm):
            t[0] += w * q[0]
            t[1] += w * q[1]
            t[2] += w * q[2]
        used.append([name, w])
        total += w
    if total <= 0.0 or not current:
        return None, []
    target = [(t[0] / total, t[1] / total, t[2] / total) for t in target]
    ct, cc = _centroid(target), _centroid(current)
    k = float(strength)
    deltas = [(k * (t[0] - ct[0] + cc[0] - c[0]), k * (t[1] - ct[1] + cc[1] - c[1]),
               k * (t[2] - ct[2] + cc[2] - c[2])) for t, c in zip(target, current)]
    return deltas, used


HEADER = 10   # Epic's example reads the first patch size at index 9


def patch_layout(vec):
    """Structure indices of a UE 5.8.4 face model coefficient vector, as read
    from the 29 presets on the PC (16 Dec 2026): index 0 = number of patches P,
    then per patch 8 pose values, the patch's coefficient count n, and n
    coefficients (P = 22, 1397 values). Returns [0, size index per patch], or
    None if the vector doesn't follow that layout exactly."""
    n = len(vec)
    if n == 0:
        return None
    p = vec[0]
    if p <= 0 or not float(p).is_integer():
        return None
    i, idx = 1, [0]
    for _ in range(int(p)):
        s = i + 8
        if s >= n:
            return None
        size = vec[s]
        if size < 0 or not float(size).is_integer():
            return None
        idx.append(s)
        i = s + 1 + int(size)
    return idx if i == n else None


def coefficient_structure(vec):
    """Indices of a face coefficient vector that hold structure, not shape.
    The patch layout (patch_layout) when the vector follows it; otherwise
    index 9 and the chain of sizes after it (Epic's example reads the first
    patch size at index 9)."""
    lay = patch_layout(vec)
    if lay is not None:
        return lay
    n = len(vec)
    idx = [HEADER - 1] if n >= HEADER else []
    i = HEADER - 1
    while 0 <= i < n:
        size = vec[i]
        if size < 0 or not float(size).is_integer():
            break
        nxt = i + 1 + int(size)
        if nxt >= n or nxt == i:
            break
        idx.append(nxt)
        i = nxt
    return idx


def blend_coefficients(current, presets, strength=1.0):
    """Weighted blend of face model coefficient vectors [(name, weight, [float])].

    A preset is used only if it has the current vector's length and the same
    values at every structure index (coefficient_structure: header and patch
    sizes); those are copied from the current face exactly. Where all used
    presets hold the same value, it is taken exactly (no rounding drift).
    Elsewhere: current + strength * (weighted blend - current).
    Returns (vector, [[name, weight] used]) or (None, [])."""
    n = len(current)
    struct = coefficient_structure(current)
    use = [(name, w, v) for name, w, v in presets
           if v and len(v) == n and w > 0.0 and all(v[i] == current[i] for i in struct)]
    if not use or n == 0:
        return None, []
    fixed = set(struct)
    total = sum(w for _, w, _ in use)
    k = float(strength)
    out = []
    for i in range(n):
        if i in fixed:
            out.append(current[i])
            continue
        vals = [v[i] for _, _, v in use]
        b = vals[0] if all(x == vals[0] for x in vals) else sum(w * v[i] for _, w, v in use) / total
        out.append(b if k == 1.0 else current[i] + k * (b - current[i]))
    return out, [[name, w] for name, w, _ in use]


def plan_digest(plan) -> str:
    """Stable digest of an edit plan: a ledger entry is reused only while the
    plan (data, items found, face blend) is unchanged."""
    import json
    text = json.dumps(plan, sort_keys=True, default=str)
    return hashlib.sha256(text.encode("utf-8")).hexdigest()[:16]


def cast_batch(assets, digests, ledger, batch, max_tries=3):
    """Split the cast for one run: (to build now, done, for later runs).
    Done = saved complete from the same plan digest, or failed max_tries times
    with that digest (given up, reported). Characters never tried with this
    plan go first; failures are retried after them, so a few characters that
    always fail can't starve the rest. At most `batch` are built per run
    (Tony's PC RAM rule)."""
    fresh, retry, done = [], [], []
    for a in assets:
        rec = ledger.get(a) or {}
        same = rec.get("digest") == digests.get(a)
        if same and (rec.get("complete") or rec.get("tries", 0) >= max_tries):
            done.append(a)
        elif same:
            retry.append(a)
        else:
            fresh.append(a)
    queue = fresh + retry
    return queue[:batch], done, queue[batch:]


def plan_for(entry, sets, outfit_items=(), groom_items=None, face_bank=None):
    """Full edit plan for one cast entry. outfit_items / groom_items are what
    the asset registry holds (empty outside the editor)."""
    mh = entry["metahuman"]
    key = entry.get("faceKey") or mh.get("faceKey") or entry["name"]
    hair = {"family": mh["groom"], "melanin": mh["melanin"], "redness": mh["redness"],
            "whiteness": mh["whiteness"], "bald": entry.get("bald", 0.0)}
    return {
        "asset": asset_name(entry),
        "sex": entry["sex"],
        "age": entry["age"],
        "body": body_plan(entry),
        "skin": {"u": mh["skinTone"], "v": mh["skinUndertone"],
                 "freckles": entry.get("freckles", 0.0), "wrinkles": entry.get("wrinkles", 0.0)},
        "eyes": {"iris": mh["iris"], "left": entry.get("eyeL"), "right": entry.get("eyeR")},
        "hair": hair,
        "grooms": groom_plan(entry, sets, groom_items or {}, key),
        "outfit": outfit_plan(entry, sets, outfit_items, key),
        "faceKey": key,
        "face": face_plan(entry, face_bank) if face_bank else None,
    }
