#!/usr/bin/env python3
"""Bakes the light script into the look-dev page.

    its_history_lighting_proto --script > /tmp/script.json
    python3 SourceArt/Lighting/LookDev/build.py /tmp/script.json
"""
import json, pathlib, sys

here = pathlib.Path(__file__).resolve().parent
data = json.loads(pathlib.Path(sys.argv[1]).read_text())
page = (here / "template.html").read_text().replace("__DATA__", json.dumps(data, separators=(",", ":")))
(here / "index.html").write_text(page)
print(f"wrote {here / 'index.html'} ({len(page)} bytes)")
