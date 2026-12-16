#!/usr/bin/env python3
"""Build SourceArt/World/Preview/index.html from template.html + the SourceArt/World/Data contract.

The template holds marker pairs like

    <!-- @data:art_tokens --> ... <!-- @end:art_tokens -->

and everything between a pair is replaced by a <script type="application/json">
block holding the matching SourceArt/World/Data/<name>.json file, so the preview always
shows the colours, wear stages, grades and kit sizes the game reads.

Usage:  python3 SourceArt/World/Preview/build.py          (writes index.html)
        python3 SourceArt/World/Preview/build.py --check  (exit 1 if index.html is stale)
"""
import hashlib
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
DATA = HERE.parent / "Data"
TEMPLATE = HERE / "template.html"
OUT = HERE / "index.html"
NAMES = ["art_tokens", "wear_stages", "grades", "kit"]


def load(name):
    path = DATA / f"{name}.json"
    text = path.read_text(encoding="utf-8")
    obj = json.loads(text)  # fail loudly on a broken contract file
    return obj, text


def build():
    html = TEMPLATE.read_text(encoding="utf-8")
    digest = hashlib.sha256()
    for name in NAMES:
        obj, raw = load(name)
        digest.update(raw.encode("utf-8"))
        payload = json.dumps(obj, ensure_ascii=False, separators=(",", ":"))
        payload = payload.replace("</", "<\\/")  # never close the script tag early
        block = (f'<!-- @data:{name} --><script type="application/json" id="data-{name}">'
                 f"{payload}</script><!-- @end:{name} -->")
        pattern = re.compile(rf"<!-- @data:{name} -->.*?<!-- @end:{name} -->", re.S)
        html, count = pattern.subn(lambda _m: block, html)
        if count != 1:
            raise SystemExit(f"template.html must contain exactly one @data:{name} marker pair (found {count})")
    stamp = f"contract {digest.hexdigest()[:10]}"
    html, count = re.subn(r"<!-- @stamp -->.*?<!-- @end:stamp -->",
                          lambda _m: f"<!-- @stamp -->{stamp}<!-- @end:stamp -->", html, flags=re.S)
    if count != 1:
        raise SystemExit("template.html must contain one @stamp marker pair")
    return html


def main():
    html = build()
    if "--check" in sys.argv:
        current = OUT.read_text(encoding="utf-8") if OUT.exists() else ""
        if current != html:
            print("index.html is out of date: run python3 SourceArt/World/Preview/build.py")
            sys.exit(1)
        print("index.html matches template + SourceArt/World/Data")
        return
    OUT.write_text(html, encoding="utf-8")
    print(f"wrote {OUT.relative_to(HERE.parent.parent)} ({len(html) // 1024} KB)")


if __name__ == "__main__":
    main()
