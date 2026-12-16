"""fetch_fonts -- download the UI fonts listed in SourceArt/UI/Fonts/fonts.json (A game by Apoth/TP).

The fonts are OFL-1.1 (free to bundle in a sold game; see SourceArt/UI/LICENSES.md).
They are not stored in git: each file is downloaded from its upstream source and
accepted only if its sha256 matches the manifest. Safe to re-run: files that are
already present with the right hash are left alone.

Run:  python SourceArt/UI/Tools/fetch_fonts.py      (prints FETCH_FONTS=OK <n> or FETCH_FONTS=FAIL <reason>)
Also called by Game/Scripts/ith_ui_widgets.py before it imports the fonts.
"""
from __future__ import annotations

import hashlib
import io
import json
import os
import sys
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
FONTS = os.path.abspath(os.path.join(HERE, "..", "Fonts"))
MANIFEST = os.path.join(FONTS, "fonts.json")


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def load_manifest(path: str = MANIFEST) -> list:
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)["files"]


def is_present(entry: dict, root: str = FONTS) -> bool:
    p = os.path.join(root, entry["path"])
    if not os.path.isfile(p):
        return False
    with open(p, "rb") as f:
        return sha256(f.read()) == entry["sha256"]


def _download(url: str) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "its-history-fetch-fonts"})
    with urllib.request.urlopen(req, timeout=120) as r:
        return r.read()


def fetch(root: str = FONTS, entries: list | None = None, download=_download) -> tuple[bool, int, str]:
    """Returns (ok, files now present, reason)."""
    entries = entries if entries is not None else load_manifest()
    cache: dict = {}
    count = 0
    for e in entries:
        if is_present(e, root):
            count += 1
            continue
        try:
            if e["url"] not in cache:
                cache[e["url"]] = download(e["url"])
            data = cache[e["url"]]
            if e.get("zip_member"):
                with zipfile.ZipFile(io.BytesIO(data)) as z:
                    data = z.read(e["zip_member"])
        except Exception as ex:  # network or archive problem: report, don't crash the editor script
            return False, count, f"{e['path']}: {ex}"
        if sha256(data) != e["sha256"]:
            return False, count, f"{e['path']}: sha256 mismatch (upstream changed?)"
        dest = os.path.join(root, e["path"])
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "wb") as f:
            f.write(data)
        count += 1
    return True, count, ""


def main() -> int:
    ok, n, reason = fetch()
    print(f"FETCH_FONTS=OK {n}" if ok else f"FETCH_FONTS=FAIL {reason}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
