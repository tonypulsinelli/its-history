"""ith_loc_gather -- run the UE localization pipeline for target "Game" (Localization studio, LOC).
It's History, a game by Apoth/TP.

DRAFT runner entry. The lead proposes it to Slice as Game/Scripts/ith_loc_gather.py (Slice reviews every
runner entry). Until then it lives in Tools/Localization/UE/. It finds the repo from either place.
*** UNTESTED IN UE until the PC runner logs a pass.

What it does, in order (each step can be picked with --steps):
  sync     copy Data/Localization/StringTables/*.csv to
           Game/Content/ItsHistory/Core/Data/Localization/StringTables/ (the same gitignored NonUFS mirror
           ItsHistory.Build.cs writes for Narrative/Town/Gameplay/Build), so LOCTABLE_FROMFILE_GAME tables
           are readable by the gather step without a fresh build. Only *.csv, only that folder.
  gather   UnrealEditor-Cmd <uproject> -run=GatherText -config=Config/Localization/Game_Gather.ini
  export   ... Game_Export.ini   -> Content/Localization/Game/<culture>/Game.po
  pseudo   fill Content/Localization/Game/en-XA/Game.po with LOC's deterministic pseudo-localization of each
           msgid (Tools/Localization/loc.py pseudo(); contract in /Data/Localization/pseudo_vectors.json).
           Skipped, with a note in the summary, if that function isn't found.
  import   ... Game_Import.ini   (reads the .po files back into the archives)
  compile  ... Game_Compile.ini  -> Content/Localization/Game/<culture>/Game.locres
  reports  ... Game_GenerateReports.ini (word counts, conflicts)
The dialogue steps (Game_ExportDialogueScript/ImportDialogueScript/ImportDialogue.ini) exist but aren't run
by default: there is no Dialogue Wave asset yet. Name them in --steps to run them.

Summary: a JSON log (default Game/Saved/Localization/ith_loc_gather.json, or $ITH_RUNNER_LOGS/ith_loc_gather.json)
with per-step exit code, seconds, warning/error counts, the commandlet's own log path, and the conflict
report's entry count. Last line printed:
    IH_LOC_GATHER=OK <n> steps
 or IH_LOC_GATHER=FAIL <step>: <reason>

Run it
  PC runner: run_script step with ith_loc_gather (inside the editor's Python; the commandlet runs as a child
             process, as the Localization Dashboard itself does).
  Anywhere with an engine:  python ith_loc_gather.py --engine "C:/Program Files/Epic Games/UE_5.8"
  Containers / review:      python3 ith_loc_gather.py --dry-run   (prints the command lines, runs nothing)
Options: --steps gather,export  --uproject PATH  --engine DIR  --log PATH  --dry-run
"""
from __future__ import annotations

import argparse
import glob
import importlib
import json
import os
import re
import shutil
import subprocess
import sys
import time

try:
    import unreal  # type: ignore
except ImportError:  # plain Python (dry runs, tests, command line)
    unreal = None

HERE = os.path.dirname(os.path.abspath(__file__))

TARGET = "Game"
PSEUDO_CULTURE = "en-XA"
GATHER_STEPS = {  # step -> config file name in Game/Config/Localization/
    "gather": "Game_Gather.ini",
    "export": "Game_Export.ini",
    "import": "Game_Import.ini",
    "compile": "Game_Compile.ini",
    "reports": "Game_GenerateReports.ini",
    "export_dialogue_script": "Game_ExportDialogueScript.ini",
    "import_dialogue_script": "Game_ImportDialogueScript.ini",
    "import_dialogue": "Game_ImportDialogue.ini",
}
DEFAULT_STEPS = ["sync", "gather", "export", "pseudo", "import", "compile", "reports"]
# Flags the Localization Dashboard passes to its own GatherText runs.
# UNVERIFIED: the exact Dashboard set in 5.8; -run=GatherText -config= are verified (Epic forum, UE 5.5).
COMMANDLET_FLAGS = ["-SCCProvider=None", "-Unattended", "-LogLocalizationConflicts", "-NoShaderCompile", "-nullrhi"]
STEP_TIMEOUT_S = 60 * 60
CREDIT = "Apoth/TP"


def find_repo() -> str:
    """The repo root, from Game/Scripts/ or from Tools/Localization/UE/."""
    env = os.environ.get("ITH_REPO_ROOT")
    if env and os.path.isdir(os.path.join(env, "Game")):
        return os.path.abspath(env)
    d = HERE
    for _ in range(5):
        if os.path.isfile(os.path.join(d, "Game", "ItsHistory.uproject")):
            return d
        d = os.path.dirname(d)
    return os.path.abspath(os.path.join(HERE, "..", ".."))


def find_engine(arg: str | None) -> str | None:
    if arg:
        return arg
    if unreal is not None:
        try:
            return os.path.abspath(os.path.join(unreal.Paths.engine_dir(), ".."))
        except Exception:  # noqa: BLE001
            pass
    for key in ("UE_ROOT", "UE_ENGINE_ROOT", "UNREAL_ENGINE_ROOT"):
        if os.environ.get(key):
            return os.environ[key]
    return None


def editor_cmd(engine_root: str | None) -> str:
    """UnrealEditor-Cmd for this host. engine_root may be the install folder or its Engine/ folder."""
    if not engine_root:
        return "UnrealEditor-Cmd"
    eng = engine_root if os.path.basename(os.path.normpath(engine_root)) == "Engine" else os.path.join(engine_root, "Engine")
    if sys.platform.startswith("win"):
        return os.path.join(eng, "Binaries", "Win64", "UnrealEditor-Cmd.exe")
    if sys.platform == "darwin":
        return os.path.join(eng, "Binaries", "Mac", "UnrealEditor-Cmd")
    return os.path.join(eng, "Binaries", "Linux", "UnrealEditor-Cmd")


def count_log(path: str) -> dict:
    out = {"warnings": 0, "errors": 0, "conflicts": 0, "first_errors": []}
    if not os.path.isfile(path):
        return out
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if re.search(r"\bError:", line):
                out["errors"] += 1
                if len(out["first_errors"]) < 10:
                    out["first_errors"].append(line.strip()[:300])
            elif re.search(r"\bWarning:", line):
                out["warnings"] += 1
            if "conflict" in line.lower():
                out["conflicts"] += 1
    return out


def sync_tables(repo: str, project_dir: str, dry: bool) -> dict:
    src = os.path.join(repo, "Data", "Localization", "StringTables")
    dst = os.path.join(project_dir, "Content", "ItsHistory", "Core", "Data", "Localization", "StringTables")
    files = sorted(glob.glob(os.path.join(src, "*.csv")))
    if not dry and files:
        os.makedirs(dst, exist_ok=True)
        for f in files:
            shutil.copyfile(f, os.path.join(dst, os.path.basename(f)))
    return {"exit": 0, "copied": len(files), "from": src, "to": dst,
            "note": "" if files else "no string-table CSVs yet (Tools/Localization extraction not run)"}


def find_pseudo(repo: str):
    """LOC's Python pseudo-localizer. Looks for a callable pseudo(text) -> text in Tools/Localization.
    UNVERIFIED name: the extraction tool is being written in parallel; the lead wires the final module name."""
    tools = os.path.join(repo, "Tools", "Localization")
    for p in (tools, os.path.join(tools, "lib"), os.path.join(tools, "ith_loc")):
        if os.path.isdir(p) and p not in sys.path:
            sys.path.insert(0, p)
    # Tools/Localization/loc.py (LOC extraction tool, written in parallel): pseudo(s, cmap) with the map from
    # Data/Localization/pseudo_vectors.json via load_pseudo_map(Paths(repo)).
    try:
        loc = importlib.import_module("loc")
        cmap = loc.load_pseudo_map(loc.Paths(repo))
        return (lambda s: loc.pseudo(s, cmap)), "loc.pseudo"
    except Exception:  # noqa: BLE001
        pass
    for mod_name in ("pseudo", "loc_pseudo", "ith_loc_pseudo", "ith_loc.pseudo"):
        try:
            mod = importlib.import_module(mod_name)
        except Exception:  # noqa: BLE001
            continue
        for fn in ("pseudo", "pseudolocalize", "pseudo_localize"):
            if callable(getattr(mod, fn, None)):
                return getattr(mod, fn), f"{mod_name}.{fn}"
    return None, ""


_PO_STR = re.compile(r'^(msgid|msgstr|msgctxt) "(.*)"$')


def _po_unescape(s: str) -> str:
    return s.replace('\\"', '"').replace("\\n", "\n").replace("\\t", "\t").replace("\\\\", "\\")


def _po_escape(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t")


def pseudo_po(path: str, fn) -> int:
    """Rewrites every msgstr of a .po file as fn(msgid). Handles multi-line strings. Returns entries filled."""
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    out, i, filled = [], 0, 0
    msgid = None
    while i < len(lines):
        line = lines[i]
        m = _PO_STR.match(line)
        if m and m.group(1) == "msgid":
            parts = [m.group(2)]
            out.append(line)
            i += 1
            while i < len(lines) and lines[i].startswith('"'):
                parts.append(lines[i][1:-1])
                out.append(lines[i])
                i += 1
            msgid = _po_unescape("".join(parts))
            continue
        if m and m.group(1) == "msgstr" and msgid is not None:
            i += 1
            start = i
            while i < len(lines) and lines[i].startswith('"'):
                i += 1  # the old continuation lines
            if msgid == "":  # the PO header entry stays as it is
                out.append(line)
                out.extend(lines[start:i])
            else:
                text = msgid if CREDIT == msgid.strip() else fn(msgid)
                out.append('msgstr "' + _po_escape(text) + '"')
                filled += 1
            msgid = None
            continue
        out.append(line)
        i += 1
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
    return filled


def run_commandlet(step: str, exe: str, uproject: str, project_dir: str, logs_dir: str, dry: bool) -> dict:
    cfg = os.path.join(project_dir, "Config", "Localization", GATHER_STEPS[step])
    log = os.path.join(logs_dir, f"ith_loc_{step}.log")
    cmd = [exe, uproject, "-run=GatherText", f"-config={cfg}", *COMMANDLET_FLAGS, f"-abslog={log}"]
    res = {"cmd": cmd, "config": cfg, "log": log}
    if dry:
        res["exit"] = 0
        res["dry_run"] = True
        return res
    if not os.path.isfile(cfg):
        res["exit"] = 2
        res["reason"] = f"missing {cfg} (copy Tools/Localization/UE/Config/Localization/ into Game/Config/Localization/)"
        return res
    t0 = time.time()
    try:
        p = subprocess.run(cmd, cwd=project_dir, timeout=STEP_TIMEOUT_S, capture_output=True, text=True, errors="replace")
        res["exit"] = p.returncode
        if not os.path.isfile(log):  # older engines ignore -abslog: keep stdout instead
            with open(log, "w", encoding="utf-8") as f:
                f.write(p.stdout or "")
                f.write(p.stderr or "")
    except subprocess.TimeoutExpired:
        res["exit"] = 124
        res["reason"] = f"timed out after {STEP_TIMEOUT_S} s"
    except OSError as e:
        res["exit"] = 127
        res["reason"] = f"could not start {exe}: {e}"
    res["seconds"] = round(time.time() - t0, 1)
    res.update(count_log(log))
    return res


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--steps", default=",".join(DEFAULT_STEPS))
    ap.add_argument("--uproject")
    ap.add_argument("--engine")
    ap.add_argument("--log")
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args(argv if argv is not None else ([] if unreal is not None else None))

    repo = find_repo()
    uproject = os.path.abspath(a.uproject or os.path.join(repo, "Game", "ItsHistory.uproject"))
    project_dir = os.path.dirname(uproject)
    exe = editor_cmd(find_engine(a.engine))
    logs_dir = os.environ.get("ITH_RUNNER_LOGS") or os.path.join(project_dir, "Saved", "Localization")
    summary_path = a.log or os.path.join(logs_dir, "ith_loc_gather.json")
    if not a.dry_run:
        os.makedirs(logs_dir, exist_ok=True)

    steps = [s.strip() for s in a.steps.split(",") if s.strip()]
    unknown = [s for s in steps if s not in GATHER_STEPS and s not in ("sync", "pseudo")]
    summary = {"tool": "ith_loc_gather", "credit": "A game by " + CREDIT, "target": TARGET,
               "uproject": uproject, "editor_cmd": exe, "dry_run": a.dry_run, "steps": [], "ok": False}
    if unknown:
        print(f"IH_LOC_GATHER=FAIL args: unknown step(s) {unknown}")
        return 2

    failed = None
    for step in steps:
        print(f"IH_LOC_STEP {step} ...", flush=True)
        if step == "sync":
            r = sync_tables(repo, project_dir, a.dry_run)
        elif step == "pseudo":
            po = os.path.join(project_dir, "Content", "Localization", TARGET, PSEUDO_CULTURE, f"{TARGET}.po")
            fn, name = find_pseudo(repo)
            if fn is None:
                r = {"exit": 0, "skipped": True, "note": "pseudo function not found in Tools/Localization"}
            elif a.dry_run or not os.path.isfile(po):
                r = {"exit": 0, "skipped": True, "with": name, "po": po,
                     "note": "dry run" if a.dry_run else "no en-XA Game.po (run export first)"}
            else:
                r = {"exit": 0, "with": name, "po": po, "filled": pseudo_po(po, fn)}
        else:
            r = run_commandlet(step, exe, uproject, project_dir, logs_dir, a.dry_run)
            if a.dry_run:
                print("  " + " ".join(f'"{c}"' if " " in c else c for c in r["cmd"]))
        r["step"] = step
        summary["steps"].append(r)
        if r.get("exit", 1) != 0:
            failed = r
            break

    conflicts = os.path.join(project_dir, "Content", "Localization", TARGET, f"{TARGET}_Conflicts.txt")
    if os.path.isfile(conflicts):
        with open(conflicts, encoding="utf-8", errors="replace") as f:
            summary["conflict_report"] = {"path": conflicts, "lines": sum(1 for _ in f)}
    summary["ok"] = failed is None
    if not a.dry_run:
        with open(summary_path, "w", encoding="utf-8", newline="\n") as f:
            json.dump(summary, f, indent=2, sort_keys=True)
            f.write("\n")
    if failed:
        print(f"IH_LOC_GATHER=FAIL {failed['step']}: {failed.get('reason') or 'exit ' + str(failed.get('exit'))}"
              f" (summary {summary_path})")
        return 1
    print(f"IH_LOC_GATHER=OK {len(summary['steps'])} steps (summary {summary_path if not a.dry_run else 'not written: dry run'})")
    return 0


if __name__ == "__main__":
    code = main()
    if unreal is None:
        sys.exit(code)
