#!/usr/bin/env python3
"""PIP-11 monolithic link check (It's History, a game by Apoth/TP). Owner: Pipeline.

The packaged game links every studio lib (and the sim) into ONE exe, so two libs defining the same
global symbol (e.g. ihv::dumpConfig in both Vehicles and VFX, 16 Dec) break the package link even
though each lib builds and tests fine on its own, and the editor (one DLL per module) never notices.

Reads the object files of the static-library targets in local-ci's build dirs (build-ci-Libs-<X>,
build-ci-sim-<cxx>), maps each object back to its source file (a lib that compiles another lib's or
the sim's sources is the same source, not a clash), and reports strong global symbols (nm types
T D B R) defined by two or more different source files. Weak/inline/template symbols are fine.

  symclash.py [--root REPO] BUILD_DIR...     exit 0 clean, 1 clash, 2 usage/tool error
  symclash.py --selftest
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

STRONG = set("TDBR")


def source_dir(build_dir, root):
    name = os.path.basename(os.path.normpath(build_dir))
    m = re.match(r"build-ci-(Libs|Tools)-(.+)$", name)
    if m:
        return os.path.join(root, m.group(1), m.group(2).replace("-", "/"))
    if name.startswith("build-ci-sim"):
        return root
    return None


def lib_objects(build_dir, root):
    """(object path, source path relative to root) for every object of a static-library target."""
    src = source_dir(build_dir, root)
    cm = os.path.join(build_dir, "CMakeFiles")
    if not src or not os.path.isdir(cm):
        return []
    out = []
    for t in sorted(os.listdir(cm)):
        if not t.endswith(".dir") or not os.path.exists(os.path.join(build_dir, "lib" + t[:-4] + ".a")):
            continue
        base = os.path.join(cm, t)
        for d, _, files in os.walk(base):
            for f in files:
                if not f.endswith(".o"):
                    continue
                rel = os.path.relpath(os.path.join(d, f), base)[:-2]  # Private/X.cpp, __/Build/..., home/user/...
                rel_slash = rel.replace(os.sep, "/")
                root_slash = os.path.abspath(root).replace(os.sep, "/").lstrip("/")
                if rel_slash.startswith(root_slash + "/"):
                    s = rel_slash[len(root_slash) + 1:]
                else:
                    s = os.path.relpath(os.path.normpath(os.path.join(src, rel_slash.replace("__", ".."))), root)
                out.append((os.path.join(d, f), s.replace(os.sep, "/")))
    return out


def strong_symbols(obj):
    r = subprocess.run(["nm", "--defined-only", "-P", obj], capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"nm failed on {obj}: {r.stderr.strip()}")
    syms = set()
    for line in r.stdout.splitlines():
        p = line.split()
        if len(p) >= 2 and p[1] in STRONG:
            syms.add(p[0])
    return syms


def demangle(names):
    if not shutil.which("c++filt"):
        return names
    r = subprocess.run(["c++filt"], input="\n".join(names), capture_output=True, text=True)
    out = r.stdout.splitlines()
    return out if len(out) == len(names) else names


def find_clashes(build_dirs, root):
    owners = {}  # symbol -> {source: lib build dir}
    for b in build_dirs:
        for obj, src in lib_objects(b, root):
            for s in strong_symbols(obj):
                owners.setdefault(s, {}).setdefault(src, os.path.basename(os.path.normpath(b)))
    clashes = {s: srcs for s, srcs in owners.items() if len(srcs) > 1}
    return clashes, len(owners)


def report(clashes):
    names = sorted(clashes)
    pretty = demangle(names)
    lines = []
    for raw, nice in zip(names, pretty):
        where = ", ".join(sorted(clashes[raw]))
        lines.append(f"CLASH {nice}  defined in: {where}")
    return lines


def selftest():
    if not shutil.which("g++") or not shutil.which("nm"):
        print("symclash selftest SKIPPED (needs g++ and nm)")
        return 0
    with tempfile.TemporaryDirectory() as root:
        def obj(build, target, rel, code):
            src = os.path.join(root, "src.cpp")
            with open(src, "w") as f:
                f.write(code)
            o = os.path.join(root, build, "CMakeFiles", target + ".dir", rel + ".o")
            os.makedirs(os.path.dirname(o), exist_ok=True)
            subprocess.run(["g++", "-std=c++17", "-c", src, "-o", o], check=True)
            open(os.path.join(root, build, "lib" + target + ".a"), "a").close()
        same = "namespace ihv { int unit() { return 1; } }\ninline int shared() { return 2; }\nint use() { return shared(); }\n"
        obj("build-ci-Libs-VFX", "vfx", "Private/Config.cpp", same)
        obj("build-ci-Libs-Vehicles", "veh", "Private/ConfigIO.cpp", "namespace ihv { int unit() { return 3; } }\n")
        # UI compiles Build's source: same source, not a clash.
        obj("build-ci-Libs-Build", "bld", "Private/Edit.cpp", "int buildEdit() { return 4; }\n")
        obj("build-ci-Libs-UI", "uibuild", "__/Build/Private/Edit.cpp", "int buildEdit() { return 4; }\n")
        # Test executables are not libs: ignored.
        obj("build-ci-Libs-UI", "ui_tests_exe", "Tests/T.cpp", "int buildEdit() { return 5; }\n")
        os.remove(os.path.join(root, "build-ci-Libs-UI", "libui_tests_exe.a"))
        dirs = [os.path.join(root, d) for d in ("build-ci-Libs-VFX", "build-ci-Libs-Vehicles", "build-ci-Libs-Build", "build-ci-Libs-UI")]
        clashes, n = find_clashes(dirs, root)
        lines = report(clashes)
        assert len(lines) == 1 and "ihv::unit()" in lines[0], lines
        assert "Libs/VFX/Private/Config.cpp" in lines[0] and "Libs/Vehicles/Private/ConfigIO.cpp" in lines[0], lines
        assert n >= 3, n
    print("symclash selftest OK")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=".")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("dirs", nargs="*")
    a = ap.parse_args(argv)
    if a.selftest:
        return selftest()
    if not shutil.which("nm"):
        print("symclash: nm not found (binutils); skipped")
        return 0
    try:
        clashes, n = find_clashes(a.dirs, os.path.abspath(a.root))
    except RuntimeError as e:
        print(f"symclash: {e}")
        return 2
    for line in report(clashes):
        print(line)
    print(f"{n} global symbols in {len(a.dirs)} build dirs: "
          + ("no clashes (one exe can link them all)" if not clashes else f"{len(clashes)} CLASH(ES): the packaged exe will not link"))
    return 1 if clashes else 0


if __name__ == "__main__":
    sys.exit(main())
