"""PIP-04 asset audit, runner entry (Pipeline studio, It's History, a game by Apoth/TP).

Reads the Unreal asset registry only: never loads, saves or dirties an asset, so it is safe in the
commandlet (run_script / job_script) and light on RAM. Rules live in Tools/Pipeline/Editor/asset_audit.py.
Writes <ITH_RUNNER_OUT>/Pipeline/asset-audit.json and .md (else <Project>/Saved/Pipeline/).
Material compiles are NOT checked (that needs the full editor and loads every material).

*** UNTESTED IN UE until the PC runner logs a pass.
"""
import os
import sys

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CORE = os.path.join(REPO, "Tools", "Pipeline", "Editor")
if CORE not in sys.path:
    sys.path.insert(0, CORE)
import importlib  # noqa: E402

import asset_audit  # noqa: E402

importlib.reload(asset_audit)

TAGS = ("Dimensions", "Triangles", "NaniteEnabled", "bNaniteEnabled")


def tag(ad, name):
    try:
        v = ad.get_tag_value(name)
    except Exception:  # noqa: BLE001 - API shape differs across versions; a missing tag is just unknown
        return None
    if isinstance(v, tuple):  # (found, value) on some versions
        return v[1] if v and v[0] else None
    return str(v) if v not in (None, "") else None


def main():
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    ar.search_all_assets(True)
    opts = unreal.AssetRegistryDependencyOptions(
        include_soft_package_references=False, include_hard_package_references=True,
        include_searchable_names=False, include_soft_management_references=False,
        include_hard_management_references=False)
    by_pkg = {}
    for ad in ar.get_assets_by_path("/Game", recursive=True) or []:
        pkg = str(ad.package_name)
        if pkg in by_pkg:
            continue
        try:
            cls = str(ad.asset_class_path.asset_name)
        except AttributeError:
            cls = str(getattr(ad, "asset_class", ""))
        tags = {}
        for t in TAGS:
            v = tag(ad, t)
            if v is not None:
                tags[t] = v
        deps = [str(d) for d in (ar.get_dependencies(ad.package_name, opts) or [])]
        by_pkg[pkg] = {"package": pkg, "cls": cls, "tags": tags, "deps": deps}
    rep = asset_audit.audit(list(by_pkg.values()))
    out = os.environ.get("ITH_RUNNER_OUT")
    out = os.path.join(out, "Pipeline") if out else os.path.join(unreal.Paths.project_saved_dir(), "Pipeline")
    os.makedirs(out, exist_ok=True)
    asset_audit.write(rep, os.path.join(out, "asset-audit.json"), os.path.join(out, "asset-audit.md"))
    counts = {}
    for f in rep["findings"]:
        counts[f["code"]] = counts.get(f["code"], 0) + 1
    unreal.log(f"ITH_PIPELINE_AUDIT assets={rep['assets']} findings={counts} unknown={rep['unknown']} out={out}")


main()
