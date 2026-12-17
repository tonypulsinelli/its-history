"""ith_chr_texcap -- cap character textures at 4K in the assets themselves
(SLC-18, per-asset side; Characters studio, It's History, a game by Apoth/TP).

The free Epic MetaHuman outfits (/Game/Fab/MetaHumans, CHR-06) ship 8192 px
textures. Slice's DefaultDeviceProfiles.ini caps the Character/World LOD groups
at 4096 for Windows (#185); this sets each texture's own Maximum Texture Size
to 4096 as well, so the cap holds whatever LOD group a texture uses and the
editor and cook never build the 8K mips.

*** UNTESTED IN UE until the PC runner logs a pass. Commandlet is fine
*** (runner step run_script); no Slate needed.

Roots: $ITH_TEXCAP_ROOTS (';'-separated) or /Game/Fab/MetaHumans and
/Game/ItsHistory/Characters. Cap: $ITH_TEXCAP (default 4096). Only textures
larger than the cap whose max size isn't already at or under it are changed;
re-running changes nothing. ITH_TEXCAP_BATCH (default 40) saves per run; RAM is
checked before every load and the run stops at ITH_TEXCAP_RAM_STOP% (default
62); garbage is collected after each save and every 20 loads; once the batch is
done nothing more is loaded (left counts what wasn't looked at). ITH_TEXCAP_DRY=1 reports without saving. Report texcap.json; last
line: ITH_CHR_TEXCAP=<capped>/<over the cap> left=<for later runs> <report path>.
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import ith_chr_common as C  # noqa: E402

unreal = C.unreal
DEFAULT_ROOTS = ["/Game/Fab/MetaHumans", "/Game/ItsHistory/Characters"]
GC_EVERY = 20   # loads between garbage collections


def roots(env_value):
    if not env_value:
        return list(DEFAULT_ROOTS)
    out = []
    for p in env_value.split(";"):
        p = p.strip().rstrip("/")
        if p and p not in out:
            out.append(p)
    return out


def needs_cap(size_x, size_y, current_max, cap):
    """True when the texture is bigger than cap and its own max size doesn't
    already hold it there (0 = no per-asset limit)."""
    if max(int(size_x or 0), int(size_y or 0)) <= cap:
        return False
    return int(current_max or 0) == 0 or int(current_max) > cap


def texture_paths(root):
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    flt = unreal.ARFilter(package_paths=[root], recursive_paths=True,
                          class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "Texture2D")])
    out = []
    for a in reg.get_assets(flt):
        out.append(str(a.package_name) + "." + str(a.asset_name))
    return sorted(out)


def source_size(tex):
    """The texture's size in the editor (device-profile caps don't strip editor
    mips, so this is the imported size). 0 when it can't be read."""
    try:
        return int(tex.blueprint_get_size_x()), int(tex.blueprint_get_size_y())
    except Exception:  # noqa: BLE001
        return 0, 0


def main():
    if unreal is None:
        print("ith_chr_texcap needs the Unreal Editor (runner run_script).")
        return 2
    cap = C.env_int("ITH_TEXCAP", "4096")
    batch = max(1, C.env_int("ITH_TEXCAP_BATCH", "40"))
    ram_stop = C.env_int("ITH_TEXCAP_RAM_STOP", "62")
    dry = os.environ.get("ITH_TEXCAP_DRY") == "1"
    over, capped, failed, zero = [], [], [], []
    checked = unchecked = 0
    stopped = None
    for root in roots(os.environ.get("ITH_TEXCAP_ROOTS")):
        try:
            paths = texture_paths(root)
        except Exception as exc:  # noqa: BLE001
            C.warn("%s: %s" % (root, exc))
            continue
        for path in paths:
            # Stop loading once this run's work is done: loading the rest of the
            # 8K textures only to count them would break the RAM rule.
            if stopped or (not dry and len(capped) + len(failed) >= batch):
                unchecked += 1
                continue
            if checked and checked % GC_EVERY == 0:
                C.collect_garbage()
            load = C.memory_load()
            if load is not None and load >= ram_stop:
                C.warn("RAM at %d%%: stopping; re-run for the rest" % load)
                stopped = load
                unchecked += 1
                continue
            tex = unreal.load_asset(path)
            if tex is None:
                continue
            checked += 1
            sx, sy = source_size(tex)
            if max(sx, sy) <= 0:
                zero.append(path)   # still compiling or unreadable: retried next run
                continue
            try:
                cur = int(tex.get_editor_property("max_texture_size"))
            except Exception:  # noqa: BLE001
                cur = 0
            if not needs_cap(sx, sy, cur, cap):
                continue
            over.append({"path": path, "size": [sx, sy], "max": cur})
            if dry:
                continue
            try:
                tex.set_editor_property("max_texture_size", cap)
                if unreal.EditorAssetLibrary.save_loaded_asset(tex, False):
                    capped.append(path)
                else:
                    failed.append(path)
            except Exception as exc:  # noqa: BLE001
                C.warn("%s: %s" % (path, exc))
                failed.append(path)
            C.collect_garbage()
    C.collect_garbage()
    # left = textures this run didn't look at (re-run until 0), plus ones it couldn't read or save.
    left = unchecked + len(zero) + len(failed)
    report = C.write_report("texcap.json", {"script": "ith_chr_texcap", "cap": cap, "dry": dry,
                                            "checked": checked, "over": over, "capped": capped,
                                            "failed": failed, "zeroSize": zero, "unchecked": unchecked,
                                            "left": left, "ramStop": stopped,
                                            "problems": C.problems()})
    line = "ITH_CHR_TEXCAP=%d/%d left=%d %s" % (len(capped), len(over), left, report)
    print(line)
    C.log(line)
    return 0


if __name__ == "__main__":
    main()
