"""ith_chr_cast -- build the MetaHuman proof cast (Data/Characters/cast.json)
as MetaHumanCharacter assets driven by our genetics (card CHR-01, It's History,
a game by Apoth/TP).

*** UNTESTED IN UE until the PC runner logs a pass. Written from Epic's
*** MetaHuman Creator Python examples (UE 5.6+); run ith_chr_probe first and
*** fix the calls marked GUESS against its report.

For each cast entry, in /Game/ItsHistory/Characters/MetaHumans/Cast/<MHC_ITH_Name_Age>:
  1. creates the asset (or reuses ours; never touches assets it didn't make),
  2. body: height, chest, waist, hips from Libs/Characters (teens and adults);
     babies, toddlers and children get the smallest body with their girth
     shares, and child proportions come at runtime from body_bands.json,
  3. skin tone and undertone, 4. hair groom by curl family + melanin, redness,
     whiteness, 5. clothes from Data/Characters/wardrobe_sets.json,
  6. saves. Building the final rigged Blueprint (auto-rig needs Epic's cloud
     service and a signed-in account) is off unless ITH_CHR_BUILD=1.

Writes Game/Saved/ITH/Characters/cast.json (plans + what was applied).
Last line: ITH_CHR_CAST=<n complete>/<n planned> <report path>; an entry is
complete when it saved with its body and skin applied (see the report for the rest).
Re-running deletes and rebuilds only the assets this script made.
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_chr_common as C  # noqa: E402
import ith_chr_mapping as M  # noqa: E402

unreal = C.unreal
TAG_KEY = "ITH.Generated"   # metadata tag we put on assets we own
WARDROBE_ROOTS = ["/MetaHumanCharacter", "/MetaHuman", "/Game/MetaHumans"]


def find_items():
    """(wardrobe item paths, groom item paths) from the asset registry."""
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    items = []
    for root in WARDROBE_ROOTS:
        try:
            for a in reg.get_assets_by_path(root, recursive=True):
                cls = str(getattr(getattr(a, "asset_class_path", None), "asset_name", ""))
                if cls == "MetaHumanWardrobeItem":
                    items.append(str(a.package_name))
        except Exception as exc:  # noqa: BLE001
            C.warn("asset registry %s: %s" % (root, exc))
    items = sorted(set(items))
    grooms = [i for i in items if M.is_head_hair(i)]
    hairish = ("hair", "groom") + M.NOT_HEAD_HAIR
    clothes = [i for i in items if not any(k in M.leaf(i).lower() for k in hairish)]
    return clothes, grooms


def owned(asset) -> bool:
    try:
        return unreal.EditorAssetLibrary.get_metadata_tag(asset, TAG_KEY) == "cast"
    except Exception:  # noqa: BLE001
        return False


def create_or_load(name):
    path = C.CAST_PATH + "/" + name
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        asset = lib.load_asset(path)
        if not owned(asset):
            C.warn("%s exists and is not ours; left alone" % path)
            return None
        # Ours from an earlier run: start clean so clothes and grooms don't stack up.
        del asset
        if not lib.delete_asset(path):
            C.warn("%s: could not delete our earlier copy; left alone" % path)
            return None
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    factories = sorted(n for n in dir(unreal) if "MetaHumanCharacter" in n and "Factory" in n)
    for fname in factories + [None]:
        try:
            factory = getattr(unreal, fname)() if fname else None
            asset = tools.create_asset(name, C.CAST_PATH, unreal.MetaHumanCharacter, factory)
            if asset:
                lib.set_metadata_tag(asset, TAG_KEY, "cast")
                return asset
        except Exception as exc:  # noqa: BLE001
            C.warn("create %s with %s: %s" % (name, fname, exc))
    return None


def limits(c):
    lo = hi = None
    for a in ("min_measurement", "minimum", "min_value", "min"):
        if hasattr(c, a):
            lo = float(getattr(c, a))
            break
    for a in ("max_measurement", "maximum", "max_value", "max"):
        if hasattr(c, a):
            hi = float(getattr(c, a))
            break
    return lo, hi


def clamp(v, lo, hi):
    if lo is not None and v < lo:
        return lo
    if hi is not None and v > hi:
        return hi
    return v


def apply_body(sub, character, body, applied):
    cons = list(sub.get_body_constraints(character))
    by_name = {C.snake(c.name): c for c in cons}
    h = by_name.get("height")
    targets = dict(body["constraints"])
    if body["needsBodyBands"]:
        lo, _hi = limits(h) if h is not None else (None, None)
        height = lo if lo is not None else 150.0
        targets = {"height": height, "chest": targets["chestShare"] * height,
                   "waist": targets["waistShare"] * height, "hips": targets["hipsShare"] * height}
    for key, value in sorted(targets.items()):
        c = by_name.get(key)
        if c is None:
            C.warn("no body constraint named %s (have %s)" % (key, sorted(by_name)))
            continue
        lo, hi = limits(c)
        c.is_active = True
        c.target_measurement = clamp(float(value), lo, hi)
        applied["body." + key] = c.target_measurement
    sub.set_body_constraints(character, cons)


def apply_skin(sub, character, skin, applied):
    s = character.skin_settings
    target = getattr(s, "skin", s)            # GUESS: tone lives in .skin (u, v)
    done = False
    for u_name, v_name in (("u", "v"), ("skin_tone_u", "skin_tone_v"), ("tone_u", "tone_v")):
        if hasattr(target, u_name) and hasattr(target, v_name):
            setattr(target, u_name, float(skin["tone"]))
            setattr(target, v_name, float(skin["undertone"]))
            done = True
            break
    if not done:
        C.warn("skin tone fields not found on %s" % type(target).__name__)
        return
    if target is not s:
        s.skin = target
    sub.commit_skin_settings(character, s)
    applied["skin"] = [skin["tone"], skin["undertone"]]


def add_item(character, slots, item_path, applied, label):
    coll = character.internal_collection
    item = unreal.load_asset(item_path)
    for slot in slots:
        try:
            res = coll.try_add_item_from_wardrobe_item(slot, item)   # GUESS: returns (ok, key) or key
            key = res[-1] if isinstance(res, tuple) else res
            if not key:
                continue
            sel = unreal.MetaHumanPipelineSlotSelection(slot, key)
            coll.default_instance.try_add_slot_selection(sel)
            applied[label] = "%s -> %s" % (item_path, slot)
            return key
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: slot %s refused %s: %s" % (label, slot, item_path, exc))
    return None


def apply_hair(character, plan, sets, applied):
    hair = plan["hair"]
    if not hair.get("item"):
        C.warn("%s: no groom matched %s" % (plan["asset"], hair["keywords"]))
        return
    if not add_item(character, sets["grooms"]["metahumanSlot"], hair["item"], applied, "hair"):
        return
    try:
        params = character.internal_collection.default_instance.get_instance_parameters(hair["item"])  # GUESS
        names = sets["grooms"]["params"]
        params.set_float(names["melanin"], hair["melanin"])
        params.set_float(names["redness"], hair["redness"])
        for w in names["whiteness"]:
            try:
                params.set_float(w, hair["whiteness"])
                break
            except Exception:  # noqa: BLE001
                continue
        applied["hairColour"] = [hair["melanin"], hair["redness"], hair["whiteness"]]
    except Exception as exc:  # noqa: BLE001
        C.warn("%s: hair colour: %s" % (plan["asset"], exc))


def apply_clothes(character, plan, sets, applied):
    for i, piece in enumerate(plan["clothes"]):
        if not piece["item"]:
            continue
        try:
            slots = sets["slots"][piece["slot"]]["metahumanSlot"]
            add_item(character, slots, piece["item"], applied, "cloth%d" % i)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: %s: %s" % (plan["asset"], piece["ours"], exc))


def build_one(sub, entry, sets, clothes, grooms):
    """Returns (plan, applied, saved). Every step is guarded; whatever was
    applied is saved and the character is always released from editing."""
    plan = M.plan_for(entry, sets, clothes, grooms)
    applied = {}
    character = create_or_load(plan["asset"])
    if character is None:
        return plan, applied, False
    try:
        sub.try_add_object_to_edit(character)
        for step, fn in (("body", lambda: apply_body(sub, character, plan["body"], applied)),
                         ("skin", lambda: apply_skin(sub, character, plan["skin"], applied)),
                         ("hair", lambda: apply_hair(character, plan, sets, applied)),
                         ("clothes", lambda: apply_clothes(character, plan, sets, applied))):
            try:
                fn()
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: %s step failed: %s" % (plan["asset"], step, exc))
        if os.environ.get("ITH_CHR_BUILD") == "1":
            try:
                sub.build_meta_human(character, unreal.MetaHumanCharacterEditorBuildParameters())
                applied["built"] = True
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: build failed: %s" % (plan["asset"], exc))
    finally:
        try:
            sub.remove_object_to_edit(character)
        except Exception:  # noqa: BLE001
            pass
    ok = unreal.EditorAssetLibrary.save_loaded_asset(character, False)
    return plan, applied, bool(ok)


def complete(applied) -> bool:
    """An entry counts as built only if its body and skin really took."""
    return "body.height" in applied and "skin" in applied


def main():
    if unreal is None:
        print("ith_chr_cast needs the Unreal Editor (runner run_script).")
        return 2
    sub_cls = getattr(unreal, "MetaHumanCharacterEditorSubsystem", None)
    if sub_cls is None:
        C.warn("MetaHumanCharacterEditorSubsystem missing: enable the MetaHuman Character plugin")
        print("ITH_CHR_CAST=0/0 plugin-missing")
        return 1
    sub = unreal.get_editor_subsystem(sub_cls)
    try:
        cast = C.load_data("cast")["cast"]
        sets = C.load_data("wardrobe_sets")
    except Exception as exc:  # noqa: BLE001
        C.warn("could not read Data/Characters: %s" % exc)
        print("ITH_CHR_CAST=0/0 data-missing")
        return 1
    clothes, grooms = find_items()
    C.log("found %d clothing and %d groom wardrobe items" % (len(clothes), len(grooms)))
    results, built = [], 0
    for entry in cast:
        try:
            plan, applied, ok = build_one(sub, entry, sets, clothes, grooms)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s %s: %s" % (entry["name"], entry["age"], exc))
            plan, applied, ok = {"asset": M.asset_name(entry)}, {}, False
        whole = ok and complete(applied)
        built += 1 if whole else 0
        results.append({"plan": plan, "applied": applied, "saved": ok, "complete": whole})
        C.log("%s saved=%s complete=%s applied=%s" % (plan["asset"], ok, whole, sorted(applied)))
    path = C.write_report("cast.json", {"script": "ith_chr_cast", "results": results,
                                        "wardrobeItems": clothes, "groomItems": grooms,
                                        "problems": C.problems()})
    line = "ITH_CHR_CAST=%d/%d %s" % (built, len(cast), path)
    print(line)
    C.log(line)
    return 0 if built == len(cast) else 1


if __name__ == "__main__":
    main()
