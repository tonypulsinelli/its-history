#!/usr/bin/env python3
"""Asset and licence validator for It's History (a game by Apoth/TP). Owner: Pipeline (PIP-01).

Reads the git index (what would be committed), never the network. Standard library only.

    python3 Tools/Pipeline/validate_assets.py            # check the repo, exit 1 on any error
    python3 Tools/Pipeline/validate_assets.py --json out.json
    python3 Tools/Pipeline/validate_assets.py --root some/other/checkout

Checks (ids appear in every finding):
  LIC-BANNED   a licence in use (a LICENSES.md table row) is GPL, AGPL, LGPL, NC, SA or ND, or
               "personal use" / "editorial" only. Rows under a "Rejected" / "Not allowed" heading,
               and rows whose cells say "Not allowed" / "Rejected", are the lists of what we refuse
               and are skipped.
  LIC-MISSING  a third-party-looking file (art, audio, font, mesh) under SourceArt/<Studio>/ or
               Game/Content/ItsHistory/<Studio>/ is not named in SourceArt/<Studio>/LICENSES.md
               (its file name, its stem, or its folder written as `Folder/`), or the studio has no
               LICENSES.md. .uasset/.umap are exempt (their sources are logged instead).
  LFS-NOT-POINTER  a file that .gitattributes sends to Git LFS was committed as a raw blob.
  BLOB-TOO-BIG     a non-LFS blob is over --max-blob-mb (default 5).
  LFS-QUOTA        total LFS size is over 80% (warning) or 100% (error) of the free 1 GiB quota
                   (Tony's GitHub budget is $0: going over blocks pushes, it is not billed).
  JUNK         committed Unreal or IDE build output (Binaries/, Intermediate/, Saved/,
               DerivedDataCache/, .vs/), Python caches (__pycache__/, .pyc) or executables
               (.exe .dll .pdb .lib .so .dylib).
  UE-PATH      a .uasset/.umap outside Game/Content/ItsHistory/<Studio>/, or a .umap outside
               Slice's Core/ or Slice/ or a studio's Levels/ folder (STUDIOS.md: maps belong to Slice).
  DATA-PARSE   a JSON file under Data/ or Config/ does not parse, or a CSV under Data/ has rows
               with a different column count from its header (lines starting with # are comments).
  CREDIT       README.md does not carry the creator credit "Apoth/TP".
"""
import argparse
import csv
import io
import json
import os
import re
import subprocess
import sys

STUDIOS = ["Animation", "Audio", "Build", "Characters", "Gameplay", "Narrative", "NPC", "QA",
           "Slice", "Town", "UI", "World", "Pipeline", "Core"]
# Files that are almost always made by someone else (or exported from a tool) and need a source.
THIRD_PARTY_EXT = {
    ".fbx", ".obj", ".glb", ".gltf", ".abc", ".blend", ".usd", ".usda", ".usdz",
    ".png", ".jpg", ".jpeg", ".tga", ".exr", ".hdr", ".tif", ".tiff", ".psd", ".kra", ".dds",
    ".wav", ".ogg", ".mp3", ".flac", ".aif", ".aiff",
    ".ttf", ".otf", ".woff", ".woff2",
    ".mp4", ".mov", ".bvh",
}
JUNK_DIRS = {"Binaries", "Intermediate", "Saved", "DerivedDataCache", ".vs", "__pycache__"}
JUNK_EXT = {".exe", ".dll", ".pdb", ".lib", ".so", ".dylib", ".pyc", ".pyo"}
LFS_FREE_BYTES = 1 << 30
LFS_SIGNATURE = b"version https://git-lfs.github.com/spec/v1"

# A licence cell is checked word by word. "CC BY-SA", "BY-NC-ND", "GPL-3.0", "LGPLv2" all match.
BANNED = [
    (re.compile(r"(?<![A-Za-z])A?GPL", re.IGNORECASE), "GPL family"),
    (re.compile(r"(?<![A-Za-z])LGPL", re.IGNORECASE), "LGPL"),
    (re.compile(r"(?<![A-Za-z])NC(?![A-Za-z])"), "non-commercial (NC)"),
    (re.compile(r"non[- ]?commercial", re.IGNORECASE), "non-commercial"),
    (re.compile(r"(?<![A-Za-z])SA(?![A-Za-z])"), "share-alike (SA)"),
    (re.compile(r"share[- ]?alike", re.IGNORECASE), "share-alike"),
    (re.compile(r"(?<![A-Za-z])ND(?![A-Za-z])"), "no-derivatives (ND)"),
    (re.compile(r"no[- ]?derivative", re.IGNORECASE), "no-derivatives"),
    (re.compile(r"personal use only|for personal use|editorial use", re.IGNORECASE), "personal/editorial use only"),
]
REJECT_SECTION = re.compile(r"reject|not allowed|do not use|refused|banned", re.IGNORECASE)
REJECT_ROW = re.compile(r"\bnot allowed\b|\brejected\b|\brefused\b", re.IGNORECASE)
LICENCE_HEADER = re.compile(r"^licen[cs]e", re.IGNORECASE)


class Report:
    def __init__(self):
        self.findings = []

    def add(self, level, check, path, msg):
        self.findings.append({"level": level, "check": check, "path": path, "message": msg})

    def errors(self):
        return [f for f in self.findings if f["level"] == "error"]


def git(root, *args, binary=False):
    out = subprocess.run(["git", "-C", root] + list(args), capture_output=True,
                         check=True).stdout
    return out if binary else out.decode("utf-8", "replace")


def index_entries(root):
    """(path, blob sha) for every file in the git index."""
    out = git(root, "ls-files", "-s", "-z", binary=True).decode("utf-8", "replace")
    entries = []
    for rec in out.split("\0"):
        if not rec:
            continue
        meta, path = rec.split("\t", 1)
        mode, sha, _stage = meta.split()
        if mode == "160000":  # submodule
            continue
        entries.append((path, sha))
    return entries


def blob_info(root, shas):
    """sha -> (size, first 200 bytes) via one git cat-file --batch."""
    if not shas:
        return {}
    p = subprocess.Popen(["git", "-C", root, "cat-file", "--batch"], stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE)
    out, _ = p.communicate(("\n".join(shas) + "\n").encode())
    info, pos = {}, 0
    for sha in shas:
        nl = out.index(b"\n", pos)
        header = out[pos:nl].split()
        size = int(header[2])
        body = out[nl + 1: nl + 1 + size]
        info[sha] = (size, body[:200])
        pos = nl + 1 + size + 1
    return info


def lfs_attr(root, paths):
    """Set of paths whose .gitattributes filter is lfs."""
    if not paths:
        return set()
    p = subprocess.run(["git", "-C", root, "check-attr", "-z", "--stdin", "filter"],
                       input=("\0".join(paths) + "\0").encode(), stdout=subprocess.PIPE, check=True)
    parts = p.stdout.decode("utf-8", "replace").split("\0")
    return {parts[i] for i in range(0, len(parts) - 2, 3) if parts[i + 2] == "lfs"}


def parse_md_tables(text):
    """Yield (section heading, header cells, row cells, line number) for each markdown table row."""
    section, header, line_no = "", None, 0
    for line_no, line in enumerate(text.splitlines(), 1):
        s = line.strip()
        if s.startswith("#"):
            section, header = s.lstrip("#").strip(), None
            continue
        if not s.startswith("|"):
            header = None
            continue
        cells = [c.strip() for c in s.strip("|").split("|")]
        if header is None:
            header = cells
        elif all(re.fullmatch(r":?-{2,}:?", c) for c in cells if c):
            continue
        else:
            yield section, header, cells, line_no


def check_licences(root, entries, rep):
    texts = {}
    for path, _ in entries:
        m = re.fullmatch(r"SourceArt/([^/]+)/LICENSES\.md", path)
        if not m:
            continue
        with open(os.path.join(root, path), encoding="utf-8", errors="replace") as f:
            text = f.read()
        texts[m.group(1)] = text
        for section, header, cells, line_no in parse_md_tables(text):
            cols = [i for i, h in enumerate(header) if LICENCE_HEADER.match(h)]
            if not cols or REJECT_SECTION.search(section) or REJECT_ROW.search(" ".join(cells)):
                continue
            for i in cols:
                if i >= len(cells) or not cells[i]:
                    continue
                for rx, why in BANNED:
                    if rx.search(cells[i]):
                        rep.add("error", "LIC-BANNED", f"{path}:{line_no}",
                                f"licence '{cells[i][:80]}' is {why}; we only ship licences that "
                                "allow a sold game (STUDIOS.md)")
                        break
    return texts


def covered(text, studio_rel):
    name = os.path.basename(studio_rel)
    stem = os.path.splitext(name)[0]
    if name in text or (len(stem) >= 4 and stem in text):
        return True
    parts = studio_rel.split("/")[:-1]
    for i in range(1, len(parts) + 1):
        if "/".join(parts[:i]) + "/" in text:
            return True
    return False


def check_files(root, entries, licence_texts, rep, max_blob_mb):
    paths = [p for p, _ in entries]
    lfs = lfs_attr(root, paths)
    info = blob_info(root, sorted({s for _, s in entries}))
    lfs_total = 0
    for path, sha in entries:
        size, head = info[sha]
        ext = os.path.splitext(path)[1].lower()
        parts = path.split("/")
        is_pointer = head.startswith(LFS_SIGNATURE)
        if is_pointer:
            m = re.search(rb"\nsize (\d+)", head)
            lfs_total += int(m.group(1)) if m else 0
        if path in lfs and not is_pointer:
            rep.add("error", "LFS-NOT-POINTER", path,
                    f"{size} bytes committed raw; .gitattributes sends this type to Git LFS "
                    "(run `git lfs install`, then `git rm --cached` and re-add it)")
        elif not is_pointer and size > max_blob_mb * 1024 * 1024:
            rep.add("error", "BLOB-TOO-BIG", path,
                    f"{size / 1048576:.1f} MB raw blob (limit {max_blob_mb} MB); add its type to "
                    "Git LFS in .gitattributes (Ops) or keep it out of the repo")
        if JUNK_DIRS.intersection(parts[:-1]) or ext in JUNK_EXT:
            rep.add("error", "JUNK", path, "build output or executable; delete it and add it to .gitignore")

        if ext in (".uasset", ".umap"):
            if len(parts) < 5 or parts[:3] != ["Game", "Content", "ItsHistory"] or parts[3] not in STUDIOS:
                rep.add("error", "UE-PATH", path,
                        "Unreal assets live in Game/Content/ItsHistory/<Studio>/ (STUDIOS.md)")
            elif ext == ".umap" and parts[3] not in ("Core", "Slice") and "Levels" not in parts[4:-1]:
                rep.add("error", "UE-PATH", path,
                        "maps belong to Slice; a studio's sub-levels go in <Studio>/Levels/")
            continue

        if ext in THIRD_PARTY_EXT:
            studio, rel = None, None
            if len(parts) >= 3 and parts[0] == "SourceArt":
                studio, rel = parts[1], "/".join(parts[2:])
            elif len(parts) >= 5 and parts[:3] == ["Game", "Content", "ItsHistory"]:
                studio, rel = parts[3], "/".join(parts[4:])
            if studio is None:
                continue
            text = licence_texts.get(studio)
            if text is None:
                rep.add("error", "LIC-MISSING", path, f"SourceArt/{studio}/LICENSES.md does not exist")
            elif not covered(text, rel):
                rep.add("error", "LIC-MISSING", path,
                        f"not named in SourceArt/{studio}/LICENSES.md (add a row with its source and "
                        "licence, or name its folder as `Folder/` if our own tools generate it)")

    pct = 100.0 * lfs_total / LFS_FREE_BYTES
    if pct >= 100:
        rep.add("error", "LFS-QUOTA", ".", f"LFS content {lfs_total / 1048576:.0f} MB is over the free 1 GiB")
    elif pct >= 80:
        rep.add("warning", "LFS-QUOTA", ".", f"LFS content {lfs_total / 1048576:.0f} MB is {pct:.0f}% of the free 1 GiB")
    return lfs_total


def check_data(root, entries, rep):
    for path, _ in entries:
        top = path.split("/")[0]
        if top not in ("Data", "Config"):
            continue
        full = os.path.join(root, path)
        if path.endswith(".json"):
            try:
                with open(full, encoding="utf-8") as f:
                    # The sim's config reader allows whole-line // comments; so do we.
                    json.loads("\n".join("" if l.lstrip().startswith("//") else l
                                         for l in f.read().splitlines()))
            except (ValueError, UnicodeDecodeError) as e:
                rep.add("error", "DATA-PARSE", path, f"JSON does not parse: {e}")
        elif path.endswith(".csv") and top == "Data":
            with open(full, encoding="utf-8", errors="replace", newline="") as f:
                lines = [l for l in f.read().splitlines() if l.strip() and not l.lstrip().startswith("#")]
            rows = list(csv.reader(io.StringIO("\n".join(lines))))
            if not rows:
                continue
            width = len(rows[0])
            bad = [i + 1 for i, r in enumerate(rows) if len(r) != width]
            if bad:
                rep.add("error", "DATA-PARSE", path,
                        f"{len(bad)} row(s) do not have the header's {width} columns, first at data row {bad[0]}")


def check_credit(root, rep):
    readme = os.path.join(root, "README.md")
    try:
        with open(readme, encoding="utf-8") as f:
            ok = "Apoth/TP" in f.read()
    except OSError:
        ok = False
    if not ok:
        rep.add("error", "CREDIT", "README.md", 'the creator credit must read exactly "Apoth/TP"')


def run(root, max_blob_mb=5):
    rep = Report()
    entries = index_entries(root)
    texts = check_licences(root, entries, rep)
    lfs_total = check_files(root, entries, texts, rep, max_blob_mb)
    check_data(root, entries, rep)
    check_credit(root, rep)
    return rep, {"files": len(entries), "lfs_bytes": lfs_total, "licence_files": len(texts)}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=None, help="repo root (default: this checkout)")
    ap.add_argument("--json", help="also write findings as JSON here")
    ap.add_argument("--max-blob-mb", type=float, default=5)
    a = ap.parse_args(argv)
    root = a.root or git(os.path.dirname(os.path.abspath(__file__)), "rev-parse", "--show-toplevel").strip()
    rep, stats = run(root, a.max_blob_mb)
    for f in rep.findings:
        print(f"{f['level'].upper():7} {f['check']:15} {f['path']}: {f['message']}")
    errs = len(rep.errors())
    warns = len(rep.findings) - errs
    print(f"assets: {stats['files']} files, {stats['licence_files']} LICENSES.md, "
          f"LFS {stats['lfs_bytes'] / 1048576:.1f} MB of 1024 MB free; {errs} error(s), {warns} warning(s)")
    if a.json:
        with open(a.json, "w", encoding="utf-8") as f:
            json.dump({"stats": stats, "findings": rep.findings}, f, indent=1)
    print("ASSET CHECK PASSED" if errs == 0 else "ASSET CHECK FAILED")
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
