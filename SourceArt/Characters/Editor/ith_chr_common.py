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


def out_dirs():
    """Game/Saved/ITH/Characters, plus <ITH_RUNNER_OUT>/Characters when the PC
    runner sets ITH_RUNNER_OUT (a folder Claude can read back)."""
    dirs = [SAVED_DIR]
    extra = os.environ.get("ITH_RUNNER_OUT")
    if extra:
        dirs.append(os.path.join(extra, "Characters"))
    return dirs


def write_report(name: str, doc) -> str:
    """Writes to every out_dirs() folder; returns the first path."""
    paths = []
    for d in out_dirs():
        try:
            os.makedirs(d, exist_ok=True)
            path = os.path.join(d, name)
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                json.dump(doc, f, indent=2, sort_keys=True, default=str)
                f.write("\n")
            paths.append(path)
        except OSError as exc:
            warn("write %s in %s: %s" % (name, d, exc))
    return paths[0] if paths else "<not written>"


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
    if type(obj).__name__ in ("Name", "Text", "SoftObjectPath", "TopLevelAssetPath"):
        return str(obj)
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


def memory_load():
    """Windows physical memory in use, percent (None elsewhere or on error).
    Tony's PC rule: a job stops at 75%; we don't start new work at 62%+."""
    try:
        import ctypes

        class MemStatus(ctypes.Structure):
            _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong),
                        ("ullTotalPhys", ctypes.c_ulonglong), ("ullAvailPhys", ctypes.c_ulonglong),
                        ("ullTotalPageFile", ctypes.c_ulonglong), ("ullAvailPageFile", ctypes.c_ulonglong),
                        ("ullTotalVirtual", ctypes.c_ulonglong), ("ullAvailVirtual", ctypes.c_ulonglong),
                        ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]
        st = MemStatus()
        st.dwLength = ctypes.sizeof(MemStatus)
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(st)):
            return int(st.dwMemoryLoad)
    except Exception:  # noqa: BLE001
        pass
    return None


def env_int(name, default):
    try:
        return int(os.environ.get(name, default))
    except ValueError:
        warn("%s is not a number; using %s" % (name, default))
        return int(default)


def read_json(path, default):
    try:
        with open(path, "r", encoding="utf-8") as f:
            return json.load(f)
    except Exception:  # noqa: BLE001
        return default


def write_json(path, doc):
    """Written to a temp file and swapped in, so a job killed mid-write (RAM
    guard) never leaves a truncated ledger behind."""
    try:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        tmp = path + ".tmp"
        with open(tmp, "w", encoding="utf-8", newline="\n") as f:
            json.dump(doc, f, indent=1, sort_keys=True, default=str)
        os.replace(tmp, path)
    except Exception as exc:  # noqa: BLE001
        warn("write %s: %s" % (path, exc))


def collect_garbage():
    if unreal is not None:
        try:
            unreal.SystemLibrary.collect_garbage()
        except Exception as exc:  # noqa: BLE001
            warn("collect_garbage: %s" % exc)
