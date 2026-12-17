"""ith_loc_pipeline -- run the UE localization pipeline for target "Game" (Localization studio, LOC).
It's History, a game by Apoth/TP.

Runner entry (LOC-06, Slice reviews every runner entry). ith_loc_<step>.py next to it run one step each.
*** UNTESTED IN UE until the PC runner logs a pass. Docs: Docs/Studios/localization-unreal.md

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
  placeholder  fill every EMPTY msgstr of Content/Localization/Game/es/Game.po with "[ES] " + msgid
           (PLACEHOLDER_CULTURES; never machine translation; real translations are never overwritten).
  import   ... Game_Import.ini   (reads the .po files back into the archives)
  compile  ... Game_Compile.ini  -> Content/Localization/Game/<culture>/Game.locres
  reports  ... Game_GenerateReports.ini (word counts, conflicts)
The dialogue steps (Game_ExportDialogueScript/ImportDialogueScript/ImportDialogue.ini) exist but aren't run
by default: there is no Dialogue Wave asset yet. Name them in --steps to run them.

Summary: a JSON log (Game/Saved/Localization or $ITH_RUNNER_OUT: ith_loc_gather.json for several steps, ith_loc_<step>.json for one)
with per-step exit code, seconds, warning/error counts, the commandlet's own log path, and the conflict
report's entry count. Last line printed:
    IH_LOC_GATHER=OK <n> steps
 or IH_LOC_GATHER=FAIL <step>: <reason>

Run it
  PC runner: a job_script job listing ith_loc_sync ... ith_loc_reports (one wrapper per step, inside the
             editor's Python; each commandlet runs as a child process, as the Localization Dashboard does).
             A failed step raises RuntimeError inside the editor, so the runner records exit != 0.
  Anywhere with an engine:  python ith_loc_pipeline.py --engine "C:/Program Files/Epic Games/UE_5.8"
  Containers / review:      python3 ith_loc_pipeline.py --dry-run   (prints the command lines, runs nothing)
  (The ith_loc_<step>.py wrappers take no arguments.)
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
# Placeholder cultures (LOC-06): every EMPTY msgstr becomes "[ES] " + the English, never a machine
# translation. It proves culture switching, staging and fonts before real translators start. A real
# translation (non-empty msgstr) is never overwritten. Drop a culture from here once it is translated.
PLACEHOLDER_CULTURES = {"es": "[ES] "}
DEFAULT_STEPS = ["sync", "gather", "export", "pseudo", "placeholder", "import", "compile", "reports"]
# Flags the Localization Dashboard passes to its own GatherText runs.
# UNVERIFIED: the exact Dashboard set in 5.8; -run=GatherText -config= are verified (Epic forum, UE 5.5).
COMMANDLET_FLAGS = ["-SCCProvider=None", "-Unattended", "-LogLocalizationConflicts", "-NoShaderCompile", "-nullrhi"]
STEP_TIMEOUT_S = 60 * 60
CREDIT = "Apoth/TP"


def find_repo() -> str:
    """The repo root, from Game/Scripts/."""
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
            return os.path.abspath(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.engine_dir()), ".."))
        except Exception:  # noqa: BLE001
            pass
    for key in ("UEROOT", "UE_ROOT", "UE_ENGINE_ROOT", "UNREAL_ENGINE_ROOT"):  # UEROOT: the PC runner's _env.bat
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
    """LOC's pseudo-localizer: Tools/Localization/loc.py pseudo(s, cmap), the same code that writes
    Data/Localization/Pseudo/ (and that Libs/Localization matches byte for byte)."""
    tools = os.path.join(repo, "Tools", "Localization")
    if tools not in sys.path:
        sys.path.insert(0, tools)
    try:
        loc = importlib.import_module("loc")
        cmap = loc.load_pseudo_map(loc.Paths(repo))
        return (lambda s: loc.pseudo(s, cmap)), "loc.pseudo"
    except Exception:  # noqa: BLE001
        return None, ""


_PO_STR = re.compile(r'^(msgid|msgstr|msgctxt) "(.*)"$')


_PO_UNESC = {"n": "\n", "t": "\t", "r": "\r", '"': '"', "\\": "\\"}
_PO_ESC_RE = re.compile(r'\\(.)')


def _po_unescape(s: str) -> str:
    """One pass, so a literal backslash before n/t/r/quote survives ("C:\\\\new" stays C:\\new)."""
    return _PO_ESC_RE.sub(lambda m: _PO_UNESC.get(m.group(1), "\\" + m.group(1)), s)


def _po_escape(s: str) -> str:
    return (s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")
             .replace("\t", "\\t").replace("\r", "\\r"))


def pseudo_po(path: str, fn, only_empty: bool = False) -> int:
    """Rewrites every msgstr of a .po file as fn(msgid). Handles multi-line strings. Returns entries filled.
    only_empty: leave any msgstr that already holds text (a real translation) untouched."""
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
            old = _po_unescape(m.group(2) + "".join(l[1:-1] for l in lines[start:i]))
            if msgid == "" or (only_empty and old != ""):  # PO header, or a real translation: keep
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
        res["reason"] = f"missing {cfg} "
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
    # ITH_RUNNER_OUT = the PC runner's per-job folder (Tools/Pipeline/Runner/steps/job_script.bat).
    logs_dir = (os.environ.get("ITH_RUNNER_OUT") or os.environ.get("ITH_RUNNER_LOGS")
                or os.path.join(project_dir, "Saved", "Localization"))
    one = a.steps.strip() if "," not in a.steps else ""
    summary_path = a.log or os.path.join(logs_dir, f"ith_loc_{one}.json" if one else "ith_loc_gather.json")
    if not a.dry_run:
        os.makedirs(logs_dir, exist_ok=True)

    steps = [s.strip() for s in a.steps.split(",") if s.strip()]
    unknown = [s for s in steps if s not in GATHER_STEPS and s not in ("sync", "pseudo", "placeholder")]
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
        elif step == "placeholder":
            r = {"exit": 0, "cultures": {}}
            for culture, prefix in sorted(PLACEHOLDER_CULTURES.items()):
                po = os.path.join(project_dir, "Content", "Localization", TARGET, culture, f"{TARGET}.po")
                if a.dry_run or not os.path.isfile(po):
                    r["cultures"][culture] = {"skipped": True, "po": po,
                                              "note": "dry run" if a.dry_run else "no Game.po (run export first)"}
                else:
                    r["cultures"][culture] = {"po": po, "filled": pseudo_po(po, lambda t, p=prefix: p + t, only_empty=True)}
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
