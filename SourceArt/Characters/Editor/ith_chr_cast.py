"""ith_chr_cast -- build the MetaHuman proof cast (Data/Characters/cast.json)
as MetaHumanCharacter assets driven by our genetics (card CHR-01, It's History,
a game by Apoth/TP).

*** UNTESTED IN UE until the PC runner logs a pass. Written against Epic's
*** MetaHumanCharacter Python examples for UE 5.8.4 (copied by ith_chr_probe).

For each cast entry, in /Game/ItsHistory/Characters/MetaHumans/Cast/<MHC_ITH_Name_Age>:
  1. creates the asset (MetaHumanCharacterFactoryNew). An earlier copy is
     rebuilt only if it carries our metadata tag; anything else is left alone.
  2. opens it for editing and picks wardrobe items: one item per garment, layered
     in the "Outfits" slot (keyword match on our garments, from the engine's
     Optional content and anything imported under /Game, such as Epic's free
     Fab clothing set; the default garment if nothing matches), and grooms
     (Hair by curl family, Eyebrows, Eyelashes, Beard for bearded men).
  3. body: height, chest, waist, hip, sex and fat from Libs/Characters (teens, adults);
     babies, toddlers and children get the smallest body (135 cm in 5.8.4)
     with their girth shares; child proportions come at runtime from
     body_bands.json. Then commit_body_state.
  4. skin tone (u, v) and freckles via commit_skin_settings.
  5. wardrobe through the preview collection (Epic's 5.8 flow:
     get_preview_collection, on_edit_preview_collection, assemble_for_preview),
     then hair Melanin/Redness/Whiteness on every groom and our palette colours
     on the outfit's PrimaryColor*/SecondaryColor*.
  6. face (card CHR-02): sets the face to a weighted blend of a few of Epic's
     MetaHuman presets (Data/Characters/face_bank.json, picked from the
     person's adult face values): face model coefficients blended, else
     landmarks, then commit_face_state. Every preset is read once per run
     (opened directly, or from an unsaved tagged copy that is deleted after).
  7. saves. Building the rigged Blueprint is off unless ITH_CHR_BUILD=1.

Runs in batches (Tony's PC must stay under 75% RAM): ITH_CAST_BATCH characters
per run (default 6), none started at ITH_CAST_RAM_STOP% RAM or more (default 62),
each unloaded and garbage-collected after saving. A ledger
(Game/Saved/ITH/Characters/cast_ledger.json) skips characters already saved
complete from the same plan (failures are retried after new ones, up to 3
tries); ITH_CAST_REBUILD=<word> rebuilds everything once for each new word.
Without outfit items found it builds nothing (ITH_CAST_ALLOW_BARE=1 overrides). Preset face data is
cached in face_cache.json; ITH_CAST_READ_BANK=1 reads all 29 presets for the report.
Writes cast.json (all ledger results for the current plans, items found, face
bank) to Game/Saved/ITH/Characters and $ITH_RUNNER_OUT/Characters.
Last line: ITH_CHR_CAST=<n complete>/<n planned> left=<n> <report path>;
complete = saved with body and skin applied. Re-run until left=0. Only our
own assets are ever rebuilt.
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
OPTIONAL_ROOT = "/MetaHumanCharacter/Optional"


def wardrobe_items_under(path):
    """Wardrobe item object paths under a content folder. A commandlet starts
    with an unscanned asset registry, so scan the folder first."""
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    try:
        reg.scan_paths_synchronous([path], True)
    except Exception as exc:  # noqa: BLE001
        C.warn("scan %s: %s" % (path, exc))
    flt = unreal.ARFilter(package_paths=[path], recursive_paths=True,
                          class_paths=[unreal.MetaHumanWardrobeItem.static_class().get_class_path_name()])
    out = []
    for a in reg.get_assets(flt):
        out.append("%s.%s" % (a.package_name, a.asset_name))
    return sorted(out)


def find_items(sets):
    outfits = []
    for root in sets["outfitRoots"]:
        outfits += wardrobe_items_under(root)
    not_groom = sets["outfitNotGroom"]
    outfits = sorted({o for o in outfits if not any(o.startswith(x) for x in sets["outfitExclude"])
                      and not o.startswith(sets["grooms"]["root"])
                      and not (set(M.tokens(M.leaf(o))) & set(not_groom))})
    grooms = {slot: wardrobe_items_under(sets["grooms"]["root"] + "/" + folder)
              for slot, folder in sorted(sets["grooms"]["slots"].items())}
    return outfits, grooms


def owned(asset) -> bool:
    try:
        return unreal.EditorAssetLibrary.get_metadata_tag(asset, TAG_KEY) == "cast"
    except Exception:  # noqa: BLE001
        return False


def create(name):
    path = C.CAST_PATH + "/" + name
    lib = unreal.EditorAssetLibrary
    if lib.does_asset_exist(path):
        asset = lib.load_asset(path)
        if not owned(asset):
            C.warn("%s exists and is not ours; left alone" % path)
            return None
        del asset  # ours from an earlier run: start clean so items don't stack
        if not lib.delete_asset(path):
            C.warn("%s: could not delete our earlier copy; left alone" % path)
            return None
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    asset = tools.create_asset(asset_name=name, package_path=C.CAST_PATH,
                               asset_class=unreal.MetaHumanCharacter,
                               factory=unreal.new_object(type=unreal.MetaHumanCharacterFactoryNew))
    if asset:
        lib.set_metadata_tag(asset, TAG_KEY, "cast")
    return asset


def clamp(v, lo, hi):
    return lo if v < lo else hi if v > hi else v


def apply_body(sub, character, body, applied):
    cons = list(sub.get_body_constraints(character))
    by_name = {str(c.name).lower().replace(" ", "_"): c for c in cons}
    applied["bodyConstraintNames"] = sorted(by_name)
    targets = dict(body["constraints"])
    if body["needsBodyBands"]:
        h = by_name.get("height")
        height = float(h.min_measurement) if h is not None else 135.0  # 5.8.4 minimum
        targets = {"height": height, "chest": targets["chestShare"] * height,
                   "waist": targets["waistShare"] * height, "hip": targets["hipShare"] * height}
    targets.update(body.get("shape", {}))
    for key, value in sorted(targets.items()):
        c = by_name.get(key)
        if c is None:
            C.warn("no body constraint named %s" % key)
            continue
        c.is_active = True
        c.target_measurement = clamp(float(value), float(c.min_measurement), float(c.max_measurement))
        applied["body." + key] = c.target_measurement
    sub.set_body_constraints(character, cons)
    sub.commit_body_state(character)


def apply_skin(sub, character, skin, applied, textures=None):
    """Our skin tone (u, v) and freckles. textures: the skin info of the
    preset the face step leaned on most (skin_source) ({"faceTexture", "bodyTexture"}), so each person gets
    that preset's scanned skin detail instead of everyone sharing index 0
    (MetaHuman synthesises the texture from the index and our tone)."""
    s = character.skin_settings
    props = s.skin              # structs come back as copies: edit, then assign back
    props.u = float(skin["u"])
    props.v = float(skin["v"])
    if textures:
        try:
            props.face_texture_index = int(textures["faceTexture"])
            props.body_texture_index = int(textures["bodyTexture"])
            applied["skinTextures"] = [props.face_texture_index, props.body_texture_index]
        except Exception as exc:  # noqa: BLE001
            C.warn("skin textures: %s" % exc)
    s.skin = props
    if skin["freckles"] > 0.05:
        f = s.freckles
        f.density = float(min(1.0, skin["freckles"]))
        f.strength = float(min(1.0, 0.3 + 0.7 * skin["freckles"]))
        s.freckles = f
    sub.commit_skin_settings(character, s)
    applied["skin"] = [skin["u"], skin["v"], skin["freckles"]]


FACE_CACHE = {}   # preset name -> ({"coeffs": [float], "lm": [(x, y, z)]}, info)
COEFF_DUMP = {}   # "current" (a new character's coefficients) -> [float], for face_coeffs.json
BLEND = {"count": 3, "sharpness": 15.0, "minBaseWeight": 0.4}   # replaced by face_bank.json's in main()


def _xyz(v):
    return (float(v.x), float(v.y), float(v.z))


def _open_preset(sub, preset, scratch):
    """Open a preset for editing; returns the object that was opened or None.
    Tries the plugin asset itself, then a tagged copy in our scratch folder."""
    lib = unreal.EditorAssetLibrary
    package = preset["path"].split(".", 1)[0]
    asset = unreal.load_asset(preset["path"])
    if asset is not None and sub.try_add_object_to_edit(asset):
        return asset
    dest = scratch + "/FB_" + preset["name"].replace("-", "")
    if lib.does_asset_exist(dest):
        dup = lib.load_asset(dest)
        if dup is None or lib.get_metadata_tag(dup, TAG_KEY) != "facebank":
            C.warn("%s exists and is not ours; left alone" % dest)
            return None
    else:
        dup = lib.duplicate_asset(package, dest)
        if dup is None:
            C.warn("could not copy preset %s to %s" % (package, dest))
            return None
        lib.set_metadata_tag(dup, TAG_KEY, "facebank")  # never saved; deleted after reading
    if sub.try_add_object_to_edit(dup):
        return dup
    _drop_copy(dup, scratch)
    return None


def _drop_copy(obj, scratch):
    """Delete our face-bank copy of a preset (we only read its landmarks), so
    no copy of Epic's presets lands in the project or the repo."""
    try:
        path = obj.get_path_name().split(".", 1)[0]
        if path.startswith(scratch + "/"):
            unreal.EditorAssetLibrary.delete_asset(path)
    except Exception as exc:  # noqa: BLE001
        C.warn("face bank: could not delete copy: %s" % exc)


def face_cache_path():
    return os.path.join(C.SAVED_DIR, "face_cache.json")


def load_face_cache():
    """Preset face data read by earlier runs (saves opening presets again)."""
    for name, pair in C.read_json(face_cache_path(), {}).items():
        try:
            data, info = pair
            if data.get("lm"):
                data["lm"] = [tuple(p) for p in data["lm"]]
            FACE_CACHE.setdefault(name, (data, info))
        except Exception:  # noqa: BLE001
            pass


def preset_face(sub, preset, scratch):
    """Face model coefficients and landmarks of one preset (cached in memory
    and in Saved/ITH/Characters/face_cache.json), plus what we learn about it
    for the report: its body sex slider, skin tone and texture indices."""
    name = preset["name"]
    if name in FACE_CACHE:
        return FACE_CACHE[name][0]
    data, info = {"coeffs": None, "lm": None}, {}
    try:
        obj = _open_preset(sub, preset, scratch)
    except Exception as exc:  # noqa: BLE001
        C.warn("face bank %s: open: %s" % (name, exc))
        obj = None
    if obj is None:
        C.warn("face bank: could not open preset %s" % name)
    else:
        try:
            try:
                data["coeffs"] = [float(x) for x in sub.get_face_model_coefficients(character=obj)]
                info["coefficients"] = len(data["coeffs"])
            except Exception as exc:  # noqa: BLE001
                C.warn("face bank %s: coefficients: %s" % (name, exc))
            try:
                data["lm"] = [_xyz(v) for v in sub.get_face_landmarks(character=obj)]
                info["landmarks"] = len(data["lm"])
            except Exception as exc:  # noqa: BLE001
                C.warn("face bank %s: landmarks: %s" % (name, exc))
            try:
                for c in sub.get_body_constraints(obj):
                    if str(c.name).lower().replace(" ", "_") == "masculine/feminine":
                        info["sexSlider"] = float(c.target_measurement)
            except Exception as exc:  # noqa: BLE001
                C.warn("face bank %s: body: %s" % (name, exc))
            try:
                sk = obj.skin_settings.skin
                info["skin"] = {"u": float(sk.u), "v": float(sk.v),
                                "faceTexture": int(sk.face_texture_index),
                                "bodyTexture": int(sk.body_texture_index)}
            except Exception as exc:  # noqa: BLE001
                C.warn("face bank %s: skin: %s" % (name, exc))
        except Exception as exc:  # noqa: BLE001
            C.warn("face bank %s: read: %s" % (name, exc))
        finally:
            try:
                if sub.is_object_added_for_editing(obj):
                    sub.remove_object_to_edit(obj)
            except Exception:  # noqa: BLE001
                pass
            _drop_copy(obj, scratch)
    FACE_CACHE[name] = (data, info)
    if data["coeffs"] or data["lm"]:  # only presets read successfully are kept for later runs
        C.write_json(face_cache_path(), {k: [v[0], v[1]] for k, v in FACE_CACHE.items()
                                         if v[0].get("coeffs") or v[0].get("lm")})
    C.collect_garbage()
    return data


def skin_source(plan, applied=None):
    """Name of the preset whose skin texture a person takes: the heaviest preset
    the face step actually used (the ranked fallback may differ from the plan),
    else the plan's base."""
    used = (applied or {}).get("face") or []
    best = None
    for item in used:
        try:
            name, w = item[0], float(item[1])
        except (TypeError, ValueError, IndexError):
            continue
        if best is None or w > best[1]:
            best = (name, w)
    if best:
        return best[0]
    return ((plan or {}).get("face") or {}).get("base")


def base_skin(plan, applied=None):
    """Skin texture info of skin_source's preset (read during the face step)."""
    base = skin_source(plan, applied)
    if not base or base not in FACE_CACHE:
        return None
    skin = FACE_CACHE[base][1].get("skin")
    if skin is None:
        C.warn("%s: no skin texture in the face cache (old entry?); keeping the default texture" % base)
    return skin


def apply_face(sub, character, face, scratch, applied):
    """Give the character the weighted blend of the plan's preset faces.

    First choice: blend the face model coefficients (one fixed-size vector per
    face in 5.8.4, 1397 values; entries every face shares, such as the patch
    sizes, are kept exactly) and set_face_model_coefficients. Fallback: move
    the landmarks toward the presets' landmarks, centre aligned, only for
    presets with the same landmark count (5.8.4 presets carry 79-125
    landmarks, so this often can't use them). If the planned presets have no
    usable data, the next best-ranked presets that do are used instead
    (applied facePick = "ranked"). Then commit_face_state."""
    if not face:
        return
    k = float(face["strength"])
    try:
        cur = [float(x) for x in sub.get_face_model_coefficients(character=character)]
    except Exception as exc:  # noqa: BLE001
        C.warn("face coefficients: %s" % exc)
        cur = []
    if cur and "current" not in COEFF_DUMP:
        COEFF_DUMP["current"] = cur
    lm_cur = []
    try:
        lm_cur = [_xyz(v) for v in sub.get_face_landmarks(character=character)]
    except Exception as exc:  # noqa: BLE001
        C.warn("face landmarks: %s" % exc)
    root = face["presets"][0]["path"].rsplit("/", 1)[0] if face["presets"] else ""

    def ranked_alternative():
        # The planned presets may have no usable data (5.8.4 presets differ in
        # landmark count): fall back to the next best-ranked presets that do.
        # Only built when the plan fails; presets are read once (cached).
        usable = set()
        for name, _ in face.get("ranked", []):
            d = preset_face(sub, {"name": name, "path": "%s/%s.%s" % (root, name, name)}, scratch)
            if (cur and M.blend_coefficients(cur, [(name, 1.0, d["coeffs"])])[0] is not None) or \
                    (lm_cur and d["lm"] and len(d["lm"]) == len(lm_cur)):
                usable.add(name)
        return M.pick_presets(face.get("ranked", []), BLEND, root, usable)["presets"]

    for which in ("plan", "ranked"):
        if which == "plan":
            presets = face["presets"]
        elif face.get("ranked") and root:
            presets = ranked_alternative()
        else:
            presets = []
        if not presets:
            continue
        data = [(p["name"], float(p["weight"]), preset_face(sub, p, scratch)) for p in presets]
        if cur:
            blended, used = M.blend_coefficients(cur, [(n, w, d["coeffs"]) for n, w, d in data], k)
            if blended is not None:
                try:
                    sub.set_face_model_coefficients(character=character, coefficients=blended)
                    sub.commit_face_state(character=character)
                    applied.update({"face": used, "faceMethod": "coefficients", "facePick": which})
                    return
                except Exception as exc:  # noqa: BLE001
                    C.warn("face coefficients refused (%s); trying landmarks" % exc)
        if lm_cur:
            raw, used = M.landmark_deltas(lm_cur, [(n, w, d["lm"]) for n, w, d in data], k)
            if raw is not None:
                deltas = [unreal.Vector(d[0], d[1], d[2]) for d in raw]
                sub.translate_face_landmarks(character=character, landmark_indices=list(range(len(lm_cur))),
                                             deltas=deltas)
                sub.commit_face_state(character=character)
                applied.update({"face": used, "faceMethod": "landmarks", "facePick": which})
                return
    raise RuntimeError("no preset face data to blend")


def read_face_bank(sub, bank, scratch):
    """Read every preset once up front, so the report covers the whole bank
    (sex slider, skin, texture indices), not just the presets used."""
    root = bank["presetRoot"].rstrip("/")
    for p in bank.get("presets", []):
        preset_face(sub, {"name": p["name"], "path": "%s/%s.%s" % (root, p["name"], p["name"])}, scratch)


def add_item(coll, slot, item_path):
    """Add a wardrobe item to a collection (the preview collection while the
    character is open for editing) and select it in its slot."""
    item = unreal.load_asset(item_path)
    if item is None:
        raise RuntimeError("cannot load %s" % item_path)
    key = coll.try_add_item_from_wardrobe_item(slot_name=slot, wardrobe_item=item)
    if key is None:
        raise RuntimeError("slot %s would not take %s" % (slot, item_path))
    if not coll.default_instance.try_add_slot_selection(
            selection=unreal.MetaHumanPipelineSlotSelection(slot_name=slot, selected_item=key)):
        raise RuntimeError("slot %s refused %s" % (slot, item_path))
    return key


def params_for(coll, key):
    path = unreal.MetaHumanPaletteItemPath(item_key=key)
    return list(coll.default_instance.get_instance_parameters(item_path=path))


def set_hair_colour(params, hair, names):
    done = []
    for p in params:
        n = str(p.name)
        if n == names["melanin"]:
            p.set_float(value=float(hair["melanin"]))
            done.append(n)
        elif n == names["redness"]:
            p.set_float(value=float(hair["redness"]))
            done.append(n)
        elif n in names["whiteness"]:
            p.set_float(value=float(hair["whiteness"]))
            done.append(n)
    return done


def set_outfit_colours(params, primary, secondary, palette):
    done = []
    for prefix, token in (("PrimaryColor", primary), ("SecondaryColor", secondary)):
        if not token:
            continue
        r, g, b = M.srgb_to_linear(palette[token])
        for p in params:
            if str(p.name).startswith(prefix):
                p.set_color(value=unreal.LinearColor(r, g, b, 1.0))
                done.append("%s=%s" % (p.name, token))
    return done


def add_wardrobe(sub, character, plan, sets, applied):
    """Epic's 5.8 flow: edit the preview collection (exists only while the
    character is open for editing), then on_edit_preview_collection copies the
    edits back to the asset."""
    coll = sub.get_preview_collection(character)
    if coll is None:
        raise RuntimeError("no preview collection")
    keys = {}
    for slot, g in sorted(plan["grooms"].items()):
        if g["item"]:
            try:
                keys[slot] = add_item(coll, slot, g["item"])
                applied["groom." + slot] = g["item"]
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: groom %s: %s" % (plan["asset"], slot, exc))
        elif slot == "Hair":
            C.warn("%s: no hair item matched %s" % (plan["asset"], g["keywords"]))
    # One wardrobe item per piece, layered in the Outfits slot; colour per piece.
    outfit = plan["outfit"]
    wear = [(p["item"], p["colour"]) for p in outfit["pieces"] if p["item"]]
    if outfit["default"]:  # base layer when the pieces don't cover top and bottom
        wear.insert(0, (outfit["default"], outfit["primary"]))
    colours = {}
    for i, (item, colour) in enumerate(wear):
        try:
            k = "Outfits%d" % i
            keys[k] = add_item(coll, sets["outfitSlot"], item)
            applied["outfit%d" % i] = item
            nxt = wear[i + 1][1] if i + 1 < len(wear) else None
            colours[k] = (colour, nxt if nxt != colour else None)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: outfit item %s: %s" % (plan["asset"], item, exc))
    sub.on_edit_preview_collection(character)
    try:  # proof that several Outfits items layer rather than replace each other
        sel = coll.default_instance.get_slot_selection_data()
        applied["slotSelections"] = sorted(str(x.selection.slot_name) for x in sel)
    except Exception as exc:  # noqa: BLE001
        C.warn("%s: slot selections: %s" % (plan["asset"], exc))
    sub.assemble_for_preview(character=character)
    for slot, key in sorted(keys.items()):
        try:
            params = params_for(coll, key)
            applied["params." + slot] = sorted(str(p.name) for p in params)
            if slot in colours:
                primary, secondary = colours[slot]
                applied["colours." + slot] = set_outfit_colours(params, primary, secondary, sets["palette"])
            else:
                applied["hairColour." + slot] = set_hair_colour(params, plan["hair"], sets["grooms"]["params"])
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: %s colours: %s" % (plan["asset"], slot, exc))
    sub.on_edit_preview_collection(character)


def build_one(sub, entry, sets, outfits, grooms, bank=None):
    """Returns (plan, applied, saved). Every step is guarded; whatever was
    applied is saved and the character is always released from editing."""
    plan = M.plan_for(entry, sets, outfits, grooms, bank)
    scratch = (bank or {}).get("scratchPath", C.CONTENT_ROOT + "/MetaHumans/FaceBank")
    applied = {}
    character = create(plan["asset"])
    if character is None:
        return plan, applied, False
    if not sub.try_add_object_to_edit(character):
        C.warn("%s: could not open for editing" % plan["asset"])
        return plan, applied, False
    try:
        for step, fn in (("face", lambda: apply_face(sub, character, plan["face"], scratch, applied)),
                         ("body", lambda: apply_body(sub, character, plan["body"], applied)),
                         ("skin", lambda: apply_skin(sub, character, plan["skin"], applied, base_skin(plan, applied))),
                         ("wardrobe", lambda: add_wardrobe(sub, character, plan, sets, applied))):
            try:
                fn()
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: %s step failed: %s" % (plan["asset"], step, exc))
        if os.environ.get("ITH_CHR_BUILD") == "1":
            try:
                sub.build_meta_human(character=character, params=unreal.MetaHumanCharacterEditorBuildParameters())
                applied["built"] = True
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: build failed: %s" % (plan["asset"], exc))
    finally:
        try:
            if sub.is_object_added_for_editing(character):
                sub.remove_object_to_edit(character)
        except Exception:  # noqa: BLE001
            pass
    ok = unreal.EditorAssetLibrary.save_loaded_asset(character, False)
    try:  # free the character before the next one (Tony's PC RAM rule)
        unreal.EditorLoadingAndSavingUtils.unload_packages([character.get_outermost()])
    except Exception as exc:  # noqa: BLE001
        C.warn("%s: unload: %s" % (plan["asset"], exc))
    del character
    C.collect_garbage()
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
        bank = C.load_data("face_bank")
        BLEND.update(bank.get("blend", {}))
    except Exception as exc:  # noqa: BLE001
        C.warn("could not read Data/Characters: %s" % exc)
        print("ITH_CHR_CAST=0/0 data-missing")
        return 1
    try:
        outfits, grooms = find_items(sets)
    except Exception as exc:  # noqa: BLE001
        C.warn("wardrobe search failed: %s" % exc)
        outfits, grooms = [], {}
    C.log("found %d outfits and grooms %s" % (len(outfits), {k: len(v) for k, v in grooms.items()}))
    if len(outfits) <= len(sets.get("outfitDefault", [])) and os.environ.get("ITH_CAST_ALLOW_BARE") != "1":
        # The asset registry search failed or nothing is imported: building now
        # would dress everyone in the default garment and change every plan.
        C.warn("only %d outfit items found; not building (ITH_CAST_ALLOW_BARE=1 to build anyway)" % len(outfits))
        print("ITH_CHR_CAST=0/%d left=%d no-outfits" % (len(cast), len(cast)))
        return 1
    load_face_cache()
    scratch = bank.get("scratchPath", C.CONTENT_ROOT + "/MetaHumans/FaceBank")
    if os.environ.get("ITH_CAST_READ_BANK") == "1":  # read all 29 presets for the report
        try:
            read_face_bank(sub, bank, scratch)
        except Exception as exc:  # noqa: BLE001
            C.warn("face bank read failed: %s" % exc)
    batch = max(1, C.env_int("ITH_CAST_BATCH", "6"))
    ram_stop = C.env_int("ITH_CAST_RAM_STOP", "62")
    ledger_file = os.path.join(C.SAVED_DIR, "cast_ledger.json")
    ledger = C.read_json(ledger_file, {})
    # ITH_CAST_REBUILD=<any word> rebuilds everything once per word: the word is
    # part of every digest, so a run that keeps it set still finishes.
    token = os.environ.get("ITH_CAST_REBUILD", "")
    by_asset, digests = {}, {}
    for entry in cast:
        a = M.asset_name(entry)
        by_asset[a] = entry
        try:
            digests[a] = M.plan_digest([M.plan_for(entry, sets, outfits, grooms, bank), token])
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: plan: %s" % (a, exc))
            digests[a] = ""
    order = [M.asset_name(e) for e in cast]
    todo, done, later = M.cast_batch(order, digests, ledger, batch)
    C.log("cast batch %d: %d to build, %d already built, %d for later runs" % (batch, len(todo), len(done), len(later)))
    failed, built_now = 0, 0
    for a in todo:
        load = C.memory_load()
        if load is not None and load >= ram_stop:
            C.warn("RAM at %d%% (no new character at %d%%+): %s left for the next run" % (load, ram_stop, a))
            later.append(a)
            continue
        entry = by_asset[a]
        try:
            plan, applied, ok = build_one(sub, entry, sets, outfits, grooms, bank)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s %s: %s" % (entry["name"], entry["age"], exc))
            plan, applied, ok = {"asset": a}, {}, False
        whole = ok and complete(applied)
        failed += 0 if whole else 1
        built_now += 1
        prev = ledger.get(a) or {}
        tries = (prev.get("tries", 0) if prev.get("digest") == digests[a] else 0) + 1
        ledger[a] = {"digest": digests[a], "complete": whole, "tries": tries,
                     "result": {"plan": plan, "applied": applied, "saved": ok, "complete": whole},
                     "ramAfter": C.memory_load()}
        C.write_json(ledger_file, ledger)
        C.log("%s saved=%s complete=%s applied=%s" % (a, ok, whole, sorted(applied)))
    results = []
    for a in order:
        rec = ledger.get(a) or {}
        if rec.get("digest") == digests[a]:
            r = dict(rec["result"])
            r["tries"] = rec.get("tries", 1)
            results.append(r)
        else:
            results.append({"plan": {"asset": a}, "pending": True})
    built = sum(1 for r in results if r.get("complete"))
    faces = sum(1 for r in results if "face" in r.get("applied", {}))
    gave_up = [a for a in order if a in done and not (ledger.get(a) or {}).get("complete")]
    left = len(order) - built - len(gave_up)
    if gave_up:
        C.warn("gave up after 3 tries: %s" % ", ".join(gave_up))
    path = C.write_report("cast.json", {"script": "ith_chr_cast", "results": results,
                                        "batch": batch, "builtThisRun": built_now, "left": left,
                                        "gaveUp": gave_up,
                                        "outfitItems": outfits, "groomItems": grooms,
                                        "faceBank": {k: v[1] for k, v in sorted(FACE_CACHE.items())},
                                        "problems": C.problems()})
    try:  # real coefficient vectors, to check the structure rule offline
        dump = {"current": COEFF_DUMP.get("current"),
                "presets": {k: v[0]["coeffs"] for k, v in sorted(FACE_CACHE.items())}}
        C.write_report("face_coeffs.json", dump)
    except Exception as exc:  # noqa: BLE001
        C.warn("face_coeffs.json: %s" % exc)
    C.log("ITH_CHR_FACES=%d/%d" % (faces, len(cast)))
    line = "ITH_CHR_CAST=%d/%d left=%d %s" % (built, len(cast), left, path)
    print(line)
    C.log(line)
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    main()
