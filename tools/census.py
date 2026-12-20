#!/usr/bin/env python3
"""Compile census: how much of the engine and the game compiles for the Vita.

Reads Monolith's .dsp projects (the files and include paths the Windows build
uses, from the Final configuration, else Release), and runs
`arm-vita-eabi-g++ -fsyntax-only` on every C++ source with the Vita build's
flags (vita/CMakeLists.txt: nolf2_flags). Writes docs/census.md: per project,
how many files compile, split into portable files and Windows/D3D files
(sys/win, d3d: those get replaced, not ported), and the most common first
errors and missing headers. Run it after a change to see the needle move:

    python3 -I tools/census.py            # all projects, -j = CPU count
    python3 -I tools/census.py --project server
"""
import argparse
import collections
import concurrent.futures
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")
VITA = os.path.join(ROOT, "vita")

PROJECTS = {
    "Lithtech (engine exe)": "Engine/runtime/winbuild/lithtech/Lithtech.dsp",
    "server (engine dll)": "Engine/runtime/winbuild/server/server.dsp",
    "render_a (D3D renderer)": "Engine/runtime/render_a/src/sys/d3d/D3DRender.dsp",
    "Lib_UI": "Engine/runtime/ui/Lib_UI.dsp",
    "Lib_ILTSound": "Engine/runtime/sound/Lib_ILTSound.dsp",
    "snddrv": "Engine/snddrv/snddrv.dsp",
    "ClientShellShared": "Game/ClientShellDLL/ClientShellShared/ClientShellShared.dsp",
    "ClientShellDLL (TO2)": "Game/ClientShellDLL/TO2/ClientShellDLL.dsp",
    "ObjectShared": "Game/ObjectDLL/ObjectShared/ObjectShared.dsp",
    "Object (TO2)": "Game/ObjectDLL/TO2/Object.dsp",
    "ClientFxDLL": "Game/ClientFxDLL/ClientFxDLL.dsp",
    "LTGUIMgr": "Game/Libs/LTGUIMgr/ltguimgr60.dsp",
}

# Defines of the Windows build that must not reach the Vita build.
DROP_DEFINES = {"WIN32", "_WIN32", "_WINDOWS", "_WINDLL", "_USRDLL", "_AFXDLL",
                "_MBCS", "_DEBUG", "_CONSOLE", "__D3D", "__D3DREND", "_LIB"}

FLAGS = [
    "-std=gnu++98", "-fsyntax-only", "-mcpu=cortex-a9", "-mfpu=neon",
    "-mfloat-abi=hard", "-fsigned-char", "-fno-strict-aliasing",
    "-fms-extensions", "-fpermissive", "-w",
    "-D__LINUX", "-D_LINUX", "-DNOLF2SRC_VITA", "-DNOLF2SRC_MODERN",
    "-D_FINAL", "-DNDEBUG",
    "-include", os.path.join(VITA, "compat", "vita_compat.h"),
    "-I", os.path.join(VITA, "compat"),
    "-I", os.path.join(SRC, "Engine", "sdk", "inc"),
    "-I", os.path.join(SRC, "libs", "stdlith"),
    "-I", os.path.join(SRC, "libs", "lith"),
]


def winpath(base, p):
    p = p.strip('"').replace("\\", "/")
    return os.path.normpath(os.path.join(base, p))


def parse_dsp(path):
    """Return (sources, includes, defines, forced) for the Final/Release config."""
    base = os.path.dirname(path)
    lines = open(path, encoding="latin-1").read().splitlines()
    cfgs = [m.group(1) for l in lines for m in [re.search(r'"\$\(CFG\)" == "([^"]+)"', l)] if m]
    want = next((c for c in cfgs if "Final" in c), None) or next((c for c in cfgs if "Release" in c), None)
    includes, defines, sources, forced = [], [], [], {}
    cur_cfg, cur_src = None, None
    for l in lines:
        m = re.search(r'"\$\(CFG\)" == "([^"]+)"', l)
        if m:
            cur_cfg = m.group(1)
        elif l.startswith("!ENDIF"):
            cur_cfg = None
        if l.startswith("SOURCE="):
            f = winpath(base, l[7:])
            cur_src = f if f.lower().endswith((".cpp", ".c")) else None
            if cur_src and cur_src not in sources:
                sources.append(cur_src)
            continue
        if l.startswith("# ADD CPP"):
            in_cfg = cur_cfg is None or cur_cfg == want
            if not in_cfg:
                continue
            for fi in re.findall(r'/FI\s*"?([^"\s]+)"?', l):
                if cur_src:
                    forced.setdefault(cur_src, []).append(fi)
            if cur_src is None:
                includes += [winpath(base, i) for i in re.findall(r'/I\s*("[^"]+"|\S+)', l)]
                defines += [d.strip('"') for d in re.findall(r'/D\s*("[^"]+"|\S+)', l)]
    defines = [d for d in dict.fromkeys(defines) if d.split("=")[0] not in DROP_DEFINES]
    includes = [i for i in dict.fromkeys(includes) if "stlport" not in i.lower()]
    return sources, includes, defines, forced


def platform_file(path):
    rel = os.path.relpath(path, SRC).replace("\\", "/").lower()
    return "/sys/win/" in rel or "/d3d" in rel or rel.endswith("d3d.cpp")


def compile_one(job):
    src, includes, defines, forced = job
    cmd = ["arm-vita-eabi-g++"] + FLAGS
    for i in includes:
        cmd += ["-I", i]
    cmd += ["-I", os.path.dirname(src)]
    for d in defines:
        cmd.append("-D" + d)
    for f in forced:
        cmd += ["-include", f]
    cmd += ["-x", "c++" if src.endswith(".cpp") else "c", src]
    if not os.path.exists(src):
        return src, False, "missing source file"
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    first = ""
    for line in r.stderr.splitlines():
        if " error: " in line or "fatal error:" in line:
            first = line
            break
    return src, r.returncode == 0, first


def normalize(err):
    msg = re.sub(r"^.*?(fatal error|error): ", "", err)
    msg = re.sub(r"'[^']*'", "'X'", msg) if "No such file" not in msg else msg
    return msg[:110]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--project", help="substring of a project name")
    ap.add_argument("-j", type=int, default=os.cpu_count())
    ap.add_argument("--out", default=os.path.join(ROOT, "docs", "census.md"))
    args = ap.parse_args()

    results = {}
    errors = collections.Counter()
    headers = collections.Counter()
    failures = {}
    with concurrent.futures.ThreadPoolExecutor(args.j) as pool:
        for name, dsp in PROJECTS.items():
            if args.project and args.project.lower() not in name.lower():
                continue
            sources, inc, defs, forced = parse_dsp(os.path.join(SRC, dsp))
            jobs = [(s, inc, defs, forced.get(s, [])) for s in sources]
            res = list(pool.map(compile_one, jobs))
            results[name] = res
            for src, ok, first in res:
                if not ok:
                    failures[src] = first
                    if not platform_file(src):
                        m = re.search(r"fatal error: (\S+): No such file", first)
                        if m:
                            headers[m.group(1)] += 1
                        else:
                            errors[normalize(first)] += 1
            done = sum(ok for _, ok, _ in res)
            print(f"{name}: {done}/{len(res)}", file=sys.stderr)

    out = ["# Compile census", "",
           "Generated by `tools/census.py` (`-fsyntax-only` per file, Vita flags). "
           "*Portable*: files outside `sys/win` and the D3D renderer, which are ported. "
           "*Platform*: Windows/D3D files, which are replaced by the Vita layer, not ported.", "",
           "| Project | Portable OK | Platform OK | Total OK |", "|---|---|---|---|"]
    tot = [0, 0, 0, 0]
    for name, res in results.items():
        port = [ok for s, ok, _ in res if not platform_file(s)]
        plat = [ok for s, ok, _ in res if platform_file(s)]
        tot[0] += sum(port); tot[1] += len(port); tot[2] += sum(plat); tot[3] += len(plat)
        out.append(f"| {name} | {sum(port)}/{len(port)} | {sum(plat)}/{len(plat)} | "
                   f"{sum(port) + sum(plat)}/{len(res)} |")
    out.append(f"| **all** | **{tot[0]}/{tot[1]}** | **{tot[2]}/{tot[3]}** | "
               f"**{tot[0] + tot[2]}/{tot[1] + tot[3]}** |")
    out += ["", "## Missing headers (portable files, first error)", "", "| Files | Header |", "|---|---|"]
    out += [f"| {n} | `{h}` |" for h, n in headers.most_common(25)]
    out += ["", "## Most common first errors (portable files)", "", "| Files | Error |", "|---|---|"]
    out += [f"| {n} | {e.replace('|', '/')} |" for e, n in errors.most_common(25)]
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    open(args.out, "w").write("\n".join(out) + "\n")
    print(f"wrote {os.path.relpath(args.out, ROOT)}", file=sys.stderr)


if __name__ == "__main__":
    main()
