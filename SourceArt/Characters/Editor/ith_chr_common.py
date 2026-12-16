"""ith_chr_common -- shared helpers for the Characters studio's Unreal Editor
scripts (It's History, a game by Apoth/TP).

*** UNTESTED IN UE until the PC runner logs a pass (see SourceArt/Characters/README.md).

Works with or without `unreal` so the pure parts are unit-tested outside the
editor. Repo root: $ITH_REPO_ROOT, else three folders up from this file.
"""
from __future__ import annotations

import json
import os
import sys

try:  # inside the editor
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.environ.get("ITH_REPO_ROOT") or os.path.join(HERE, "..", "..", ".."))
DATA_DIR = os.path.join(REPO_ROOT, "Data", "Characters")
# Reports land in the UE project's Saved folder so the runner's loggrep/sync leave them alone.
SAVED_DIR = os.path.join(REPO_ROOT, "Game", "Saved", "ITH", "Characters")

CONTENT_ROOT = "/Game/ItsHistory/Characters"
CAST_PATH = CONTENT_ROOT + "/MetaHumans/Cast"

_problems = []


def log(msg: str) -> None:
    if unreal is not None:
        unreal.log("[ITH-CHR] " + msg)
    else:
        print("[ITH-CHR] " + msg)


def warn(msg: str) -> None:
    _problems.append(msg)
    if unreal is not None:
        unreal.log_warning("[ITH-CHR] " + msg)
    else:
        print("[ITH-CHR] WARNING: " + msg)


def problems():
    return list(_problems)


def reset_problems():
    del _problems[:]


def load_data(name: str):
    if not name.endswith(".json"):
        name += ".json"
    with open(os.path.join(DATA_DIR, name), "r", encoding="utf-8") as f:
        return json.load(f)


def write_report(name: str, doc) -> str:
    os.makedirs(SAVED_DIR, exist_ok=True)
    path = os.path.join(SAVED_DIR, name)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(doc, f, indent=2, sort_keys=True, default=str)
        f.write("\n")
    return path


def snake(name) -> str:
    """'Body Height' / 'BodyHeight' / 'body_height' -> 'body_height'."""
    s = str(name).strip()
    out = []
    for i, ch in enumerate(s):
        if ch in " -.":
            out.append("_")
        elif ch.isupper() and i > 0 and (s[i - 1].islower() or s[i - 1].isdigit()):
            out.append("_" + ch.lower())
        else:
            out.append(ch.lower())
    text = "".join(out)
    while "__" in text:
        text = text.replace("__", "_")
    return text.strip("_")


def describe(obj, depth: int = 2, _seen=None):
    """Plain-data dump of an unreal struct/object's editor properties for probe
    reports: public attributes that read without error, recursing into structs."""
    if _seen is None:
        _seen = set()
    if obj is None or isinstance(obj, (bool, int, float, str)):
        return obj
    if isinstance(obj, (list, tuple)):
        return [describe(x, depth - 1, _seen) for x in list(obj)[:40]] if depth > 0 else "[%d items]" % len(obj)
    if id(obj) in _seen or depth < 0:
        return repr(obj)[:200]
    _seen.add(id(obj))
    out = {"__type__": type(obj).__name__}
    if depth == 0:
        out["__repr__"] = repr(obj)[:200]
        return out
    for name in sorted(dir(obj)):
        if name.startswith("_") or name in ("static_struct", "static_class", "cast", "copy"):
            continue
        try:
            value = getattr(obj, name)
        except Exception as exc:  # noqa: BLE001 - probing
            out[name] = "<error %s>" % type(exc).__name__
            continue
        if callable(value):
            continue
        out[name] = describe(value, depth - 1, _seen)
    return out


def methods(obj):
    return sorted(n for n in dir(obj) if not n.startswith("_") and callable(getattr(obj, n, None)))
