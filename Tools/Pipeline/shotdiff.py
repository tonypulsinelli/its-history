#!/usr/bin/env python3
"""Shot diff for It's History (a game by Apoth/TP). Owner: Pipeline (PIP-02).

Compares a new set of runner screenshots (shots\\, shots-packaged\\) with a baseline set, view by
view, and says which views changed. Standard library only, so it runs with Unreal's bundled
Python on Tony's PC or in any container on copied PNGs.

    python3 Tools/Pipeline/shotdiff.py BASELINE_DIR NEW_DIR [--out report_dir] [--threshold 2.0]
    python3 Tools/Pipeline/shotdiff.py --selftest

Per view (PNG file name): mean colour difference (0-255 scale) and the share of 8x8 blocks whose
mean colour moved more than --block-delta (default 12). A view is CHANGED when the changed-block
share is over --threshold percent (default 2.0), so light noise (TAA jitter, particles) passes
and a moved camera, a missing house or a black frame does not. Also MISSING / NEW views and size
changes. With --out it writes report.md, report.json and a heat map <view>.diff.png per changed view
(grey = the new shot, red = changed blocks).

Exit: 0 all views match, 2 some views changed, missing or new, 1 bad input.
"""
import argparse
import json
import os
import struct
import sys
import tempfile
import zlib

PNG_SIG = b"\x89PNG\r\n\x1a\n"
BLOCK = 8


class PngError(Exception):
    pass


def read_png(path):
    """8-bit greyscale/RGB/RGBA/grey-alpha, non-interlaced PNG -> (w, h, list of RGB rows as bytes)."""
    with open(path, "rb") as f:
        data = f.read()
    if not data.startswith(PNG_SIG):
        raise PngError(f"{path}: not a PNG")
    pos, idat, w = 8, [], None
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or interlace or ctype not in (0, 2, 4, 6):
                raise PngError(f"{path}: only 8-bit non-interlaced grey/RGB(A) PNGs are supported")
        elif kind == b"IDAT":
            idat.append(body)
        elif kind == b"IEND":
            break
    if w is None:
        raise PngError(f"{path}: no IHDR")
    bpp = {0: 1, 2: 3, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(b"".join(idat))
    stride = w * bpp
    prev = bytearray(stride)
    rows = []
    for y in range(h):
        off = y * (stride + 1)
        ft = raw[off]
        cur = bytearray(raw[off + 1:off + 1 + stride])
        if ft == 1:
            for i in range(bpp, stride):
                cur[i] = (cur[i] + cur[i - bpp]) & 255
        elif ft == 2:
            cur = bytearray((a + b) & 255 for a, b in zip(cur, prev))
        elif ft == 3:
            for i in range(stride):
                left = cur[i - bpp] if i >= bpp else 0
                cur[i] = (cur[i] + ((left + prev[i]) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = cur[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                cur[i] = (cur[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        elif ft != 0:
            raise PngError(f"{path}: bad filter {ft} on row {y}")
        prev = cur
        if bpp == 3:
            rows.append(bytes(cur))
        elif bpp == 4:
            rgb = bytearray(w * 3)
            rgb[0::3], rgb[1::3], rgb[2::3] = cur[0::4], cur[1::4], cur[2::4]
            rows.append(bytes(rgb))
        else:  # grey or grey+alpha
            g = cur[0::bpp]
            rgb = bytearray(w * 3)
            rgb[0::3] = rgb[1::3] = rgb[2::3] = g
            rows.append(bytes(rgb))
    return w, h, rows


def write_png(path, w, h, rows):
    raw = b"".join(b"\0" + r for r in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(PNG_SIG + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def block_means(w, h, rows):
    """Mean R, G, B per BLOCK x BLOCK cell: list of (bw*bh) tuples, plus grid size."""
    bw, bh = (w + BLOCK - 1) // BLOCK, (h + BLOCK - 1) // BLOCK
    sums = [[0, 0, 0, 0] for _ in range(bw * bh)]
    for y, row in enumerate(rows):
        base = (y // BLOCK) * bw
        for bx in range(bw):
            seg = row[bx * BLOCK * 3:(bx + 1) * BLOCK * 3]
            s = sums[base + bx]
            s[0] += sum(seg[0::3])
            s[1] += sum(seg[1::3])
            s[2] += sum(seg[2::3])
            s[3] += len(seg) // 3
    return [(r / n, g / n, b / n) for r, g, b, n in sums], bw, bh


def compare(a_path, b_path, block_delta):
    aw, ah, arows = read_png(a_path)
    bw_, bh_, brows = read_png(b_path)
    if (aw, ah) != (bw_, bh_):
        return {"status": "SIZE", "size_before": [aw, ah], "size_after": [bw_, bh_]}, None
    am, gw, gh = block_means(aw, ah, arows)
    bm, _, _ = block_means(bw_, bh_, brows)
    deltas = [max(abs(x[0] - y[0]), abs(x[1] - y[1]), abs(x[2] - y[2])) for x, y in zip(am, bm)]
    changed = [d > block_delta for d in deltas]
    mean = sum(sum(abs(x[k] - y[k]) for k in range(3)) / 3 for x, y in zip(am, bm)) / len(am)

    def lum(m):
        return 0.2126 * m[0] + 0.7152 * m[1] + 0.0722 * m[2]

    res = {"mean_delta": round(mean, 2), "changed_pct": round(100.0 * sum(changed) / len(changed), 2),
           "brightness_before": round(sum(map(lum, am)) / len(am), 1),
           "brightness_after": round(sum(map(lum, bm)) / len(bm), 1), "size": [aw, ah]}
    return res, (gw, gh, changed, bm)


def heatmap(path, grid, scale=4):
    gw, gh, changed, means = grid
    rows = []
    for gy in range(gh):
        row = bytearray()
        for gx in range(gw):
            i = gy * gw + gx
            v = int(0.2126 * means[i][0] + 0.7152 * means[i][1] + 0.0722 * means[i][2]) // 2 + 40
            px = bytes((255, 40, 40)) if changed[i] else bytes((v, v, v))
            row += px * scale
        rows.extend([bytes(row)] * scale)
    write_png(path, gw * scale, gh * scale, rows)


def pngs(d):
    return {f for f in os.listdir(d) if f.lower().endswith(".png") and not f.endswith(".diff.png")}


def run(base, new, out=None, threshold=2.0, block_delta=12.0):
    if not os.path.isdir(base) or not os.path.isdir(new):
        raise PngError(f"both {base} and {new} must be folders")
    a, b = pngs(base), pngs(new)
    views = []
    for name in sorted(a | b):
        v = {"view": name}
        if name not in b:
            v["status"] = "MISSING"
        elif name not in a:
            v["status"] = "NEW"
        else:
            try:
                res, grid = compare(os.path.join(base, name), os.path.join(new, name), block_delta)
            except PngError as e:
                v.update(status="UNREADABLE", error=str(e))
                views.append(v)
                continue
            v.update(res)
            if "status" not in v:
                v["status"] = "CHANGED" if res["changed_pct"] > threshold else "SAME"
            if v["status"] == "CHANGED" and out:
                os.makedirs(out, exist_ok=True)
                heatmap(os.path.join(out, name[:-4] + ".diff.png"), grid)
        views.append(v)
    summary = {k: sum(1 for v in views if v["status"] == k)
               for k in ("SAME", "CHANGED", "SIZE", "MISSING", "NEW", "UNREADABLE")}
    rep = {"baseline": base, "new": new, "threshold_pct": threshold, "block_delta": block_delta,
           "summary": summary, "views": views}
    if out:
        os.makedirs(out, exist_ok=True)
        with open(os.path.join(out, "report.json"), "w", encoding="utf-8") as f:
            json.dump(rep, f, indent=1)
        with open(os.path.join(out, "report.md"), "w", encoding="utf-8") as f:
            f.write(render(rep))
    return rep


def render(rep):
    s = rep["summary"]
    lines = ["# Shot diff (It's History, a game by Apoth/TP)", "",
             (f"Baseline `{rep['baseline']}` vs new `{rep['new']}`. A view is CHANGED when over "
              f"{rep['threshold_pct']}% of its 8x8 blocks moved more than {rep['block_delta']}."), "",
             ", ".join(f"{k.lower()} {n}" for k, n in s.items() if n), "",
             "| View | Status | Changed blocks % | Mean delta | Brightness before -> after |",
             "|---|---|---|---|---|"]
    order = {"MISSING": 0, "UNREADABLE": 1, "SIZE": 2, "CHANGED": 3, "NEW": 4, "SAME": 5}
    for v in sorted(rep["views"], key=lambda v: (order[v["status"]], -v.get("changed_pct", 0))):
        lines.append(f"| {v['view']} | {v['status']} | {v.get('changed_pct', '')} | {v.get('mean_delta', '')} | "
                     + (f"{v['brightness_before']} -> {v['brightness_after']}" if "brightness_before" in v else "")
                     + " |")
    return "\n".join(lines) + "\n"


def _img(w, h, fn):
    return [bytes(c for x in range(w) for c in fn(x, y)) for y in range(h)]


def selftest():
    with tempfile.TemporaryDirectory() as t:
        base, new, out = (os.path.join(t, d) for d in ("base", "new", "out"))
        os.makedirs(base)
        os.makedirs(new)
        w, h = 96, 64

        def scene(x, y):
            return ((x * 2) & 255, (y * 3) & 255, 90)

        write_png(os.path.join(base, "01_street.png"), w, h, _img(w, h, scene))
        # Same view with +-2 noise: SAME.
        write_png(os.path.join(new, "01_street.png"), w, h,
                  _img(w, h, lambda x, y: tuple(min(255, c + ((x + y) % 3)) for c in scene(x, y))))
        # A house gone (a 32x32 block turns sky blue): CHANGED.
        write_png(os.path.join(base, "02_house.png"), w, h, _img(w, h, scene))
        write_png(os.path.join(new, "02_house.png"), w, h,
                  _img(w, h, lambda x, y: (120, 170, 230) if 16 <= x < 48 and 16 <= y < 48 else scene(x, y)))
        write_png(os.path.join(base, "03_gone.png"), w, h, _img(w, h, scene))
        write_png(os.path.join(new, "04_new.png"), w, h, _img(w, h, scene))
        write_png(os.path.join(base, "05_size.png"), w, h, _img(w, h, scene))
        write_png(os.path.join(new, "05_size.png"), 48, 32, _img(48, 32, scene))
        rep = run(base, new, out)
        st = {v["view"]: v["status"] for v in rep["views"]}
        assert st == {"01_street.png": "SAME", "02_house.png": "CHANGED", "03_gone.png": "MISSING",
                      "04_new.png": "NEW", "05_size.png": "SIZE"}, st
        house = next(v for v in rep["views"] if v["view"] == "02_house.png")
        assert 10 < house["changed_pct"] < 25, house  # 16 of 96 blocks
        assert os.path.exists(os.path.join(out, "02_house.diff.png"))
        assert read_png(os.path.join(out, "02_house.diff.png"))[:2] == (12 * 4, 8 * 4)
        with open(os.path.join(out, "report.md"), encoding="utf-8") as f:
            assert "CHANGED" in f.read()
        # RGBA and every PNG filter type decode the same as RGB (zlib-made PNG uses filter 0 only,
        # so build one row per filter by hand).
        _filters_roundtrip(t)
    print("shotdiff selftest OK")
    return 0


def _filters_roundtrip(t):
    w, h, bpp = 5, 5, 4
    px = [[((x * 40 + y * 7) & 255, (x * 13) & 255, (y * 50) & 255, 255) for x in range(w)] for y in range(h)]
    raw_rows = [bytes(c for p in row for c in p) for row in px]
    prev = bytes(w * bpp)
    enc = b""
    for ft, cur in enumerate(raw_rows):
        ft %= 5
        out = bytearray()
        for i, v in enumerate(cur):
            a = cur[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            pred = [0, a, b, (a + b) >> 1, None][ft]
            if ft == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else b if pb <= pc else c
            out.append((v - pred) & 255)
        enc += bytes([ft]) + bytes(out)
        prev = cur
    path = os.path.join(t, "filters.png")

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(PNG_SIG + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(enc)) + chunk(b"IEND", b""))
    _, _, rows = read_png(path)
    want = [bytes(c for p in row for c in p[:3]) for row in px]
    assert rows == want, (rows, want)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("baseline", nargs="?")
    ap.add_argument("new", nargs="?")
    ap.add_argument("--out")
    ap.add_argument("--threshold", type=float, default=2.0, help="changed-block percent that marks a view CHANGED")
    ap.add_argument("--block-delta", type=float, default=12.0, help="0-255 colour move that marks a block changed")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    if not (a.baseline and a.new):
        ap.error("give BASELINE_DIR and NEW_DIR")
    try:
        rep = run(a.baseline, a.new, a.out, a.threshold, a.block_delta)
    except (PngError, OSError, zlib.error) as e:
        print(f"shotdiff: {e}", file=sys.stderr)
        return 1
    print(render(rep), end="")
    bad = sum(n for k, n in rep["summary"].items() if k != "SAME")
    print("SHOTS MATCH" if not bad else f"SHOTS DIFFER ({bad} view(s))")
    return 2 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
