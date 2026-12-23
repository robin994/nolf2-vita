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
    "RegMgr": "libs/RegMgr/regmgr60.dsp",
}

# Defines of the Windows build that must not reach the Vita build.
# __D3D and __D3DREND stay: every engine project defines them (the server
# too), and they choose the D3D renderer's paths (texture loading in
# dtxmgr.cpp, debug geometry, draw primitives), which the Vita keeps: render_a
# runs on a Direct3D 8 subset over vitaGL.
DROP_DEFINES = {"WIN32", "_WIN32", "_WINDOWS", "_WINDLL", "_USRDLL", "_AFXDLL",
                "_MBCS", "_DEBUG", "_CONSOLE", "_LIB"}


def read_flags():
    """Flags from vita/flags.txt, the file vita/CMakeLists.txt reads too.

    Returns (common, c++ only, c only)."""
    common, cxx, c = ["-fsyntax-only", "-w"], [], []
    for line in open(os.path.join(VITA, "flags.txt")):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        kind, value = line.split(None, 1)
        if kind == "define":
            common.append("-D" + value)
        elif kind == "option":
            common.append(value)
        elif kind == "cxx":
            cxx.append(value)
        elif kind == "c":
            c.append(value)
        elif kind == "include":
            common += ["-I", os.path.join(ROOT, value)]
        elif kind == "force":
            common += ["-include", os.path.join(ROOT, value)]
        elif kind != "build":
            raise SystemExit(f"vita/flags.txt: unknown kind {kind!r}")
    return common, cxx, c


FLAGS, CXX_FLAGS, C_FLAGS = read_flags()
ALL_ERRORS = False


def winpath(base, p):
    p = p.strip('"').replace("\\", "/")
    return os.path.normpath(os.path.join(base, p))


# Sources the Windows build generates in a custom build step, with the same
# tools on the host: the game's animation lexer and parser (flex and bison,
# whose outputs are named .o there and #included by AnimationLex.cpp and
# AnimationParse.cpp). They go to build/gen/<project>/, an include path of
# the project. The CMake build does the same.
GENERATED = {
    "Game/ObjectDLL/ObjectShared/ObjectShared.dsp": [
        # --never-interactive: AnimationLex.l asks for it with the macro
        # YY_NEVER_INTERACTIVE, which the flex of the Windows build honoured
        # and flex 2.6 ignores (it would call isatty, which the game's empty
        # Game/Shared/unistd.h does not declare).
        ["flex", "--never-interactive", "-Pyyanimation", "-o{gen}/AnimationLex.o", "AnimationLex.l"],
        ["bison", "--defines={gen}/AnimationLexSymbols.h", "-pyyanimation",
         "-o{gen}/AnimationParse.o", "AnimationParse.y"],
    ],
}


def generate(path):
    """Run the project's generation steps; return the include path to add."""
    rel = os.path.relpath(path, SRC).replace(os.sep, "/")
    if rel not in GENERATED:
        return None
    gen = os.path.join(ROOT, "build", "gen", os.path.splitext(os.path.basename(path))[0])
    os.makedirs(gen, exist_ok=True)
    for cmd in GENERATED[rel]:
        subprocess.run([c.format(gen=gen) for c in cmd], cwd=os.path.dirname(path),
                       check=True, capture_output=True)
    return gen


def parse_dsp_full(path):
    """Read a .dsp for its Final configuration (else Release).

    Returns a dict: sources (C/C++ files the configuration builds), libs (the
    .lib files it links, as listed in the project), includes, defines,
    forced (per-source /FI headers). A file marked Exclude_From_Build for the
    configuration, or for every configuration, is left out."""
    base = os.path.dirname(path)
    lines = open(path, encoding="latin-1").read().splitlines()
    cfgs = [m.group(1) for l in lines for m in [re.search(r'"\$\(CFG\)" == "([^"]+)"', l)] if m]
    want = next((c for c in cfgs if "Final" in c), None) or next((c for c in cfgs if "Release" in c), None)
    includes, defines, sources, forced, libs, excluded = [], [], [], {}, [], set()
    cur_cfg, cur_src, cur_file = None, None, None
    for l in lines:
        m = re.search(r'"\$\(CFG\)" == "([^"]+)"', l)
        if m:
            cur_cfg = m.group(1)
        elif l.startswith("!ENDIF"):
            cur_cfg = None
        if l.startswith("SOURCE="):
            f = winpath(base, l[7:])
            cur_file = f
            cur_src = f if f.lower().endswith((".cpp", ".c")) else None
            if cur_src and cur_src not in sources:
                sources.append(cur_src)
            if f.lower().endswith(".lib") and f not in libs:
                libs.append(f)
            continue
        if l.startswith("# PROP Exclude_From_Build 1") and cur_file and (cur_cfg is None or cur_cfg == want):
            excluded.add(cur_file)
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
    gen = generate(path)
    if gen:
        includes.append(gen)
    return {"sources": [f for f in sources if f not in excluded],
            "libs": [f for f in libs if f not in excluded],
            "includes": includes, "defines": defines, "forced": forced}


def parse_dsp(path):
    """Return (sources, includes, defines, forced) for the Final/Release config."""
    d = parse_dsp_full(path)
    return d["sources"], d["includes"], d["defines"], d["forced"]


# Files under sys/win that the Vita build compiles as they are, or with
# NOLF2SRC_VITA blocks, over the Win32 functions of vita/platform/win32:
# their code is the engine's own, with little of Windows in it.
PORTED_PLATFORM = {
    "engine/runtime/kernel/src/sys/win/counter.cpp",
    "engine/runtime/kernel/src/sys/win/dutil.cpp",
    "engine/runtime/kernel/src/sys/win/timemgr.cpp",
    "engine/runtime/kernel/mem/src/sys/win/de_memory.cpp",
    "engine/runtime/kernel/src/sys/win/stringmgr.cpp",
    "engine/runtime/kernel/src/sys/win/streamsim.cpp",
    "engine/runtime/kernel/src/sys/win/lthread.cpp",
    "engine/runtime/kernel/src/sys/win/bindmgr.cpp",
    "engine/runtime/kernel/io/src/sys/win/de_file.cpp",
    "engine/runtime/shared/src/sys/win/dstreamopenqueuemgr.cpp",
    "engine/runtime/kernel/src/sys/win/interface_helpers.cpp",
    "engine/runtime/kernel/src/sys/win/load_pcx.cpp",
    "engine/runtime/kernel/src/sys/win/dsys_interface.cpp",
    "engine/runtime/client/src/sys/win/winclientde_impl.cpp",
    "engine/runtime/client/src/sys/win/winconsole_impl.cpp",
    "engine/runtime/kernel/src/sys/win/render.cpp",
    "engine/runtime/kernel/src/sys/win/musicdriver.cpp",
    "engine/runtime/kernel/src/sys/win/ltdirectmusic_impl.cpp",
    "engine/runtime/kernel/src/sys/win/ltdirectmusiccontrolfile.cpp",
    "engine/runtime/kernel/src/sys/win/ltdirectmusicloader.cpp",
    "engine/runtime/kernel/src/sys/win/videomgr.cpp",
    "engine/runtime/kernel/src/sys/win/binkvideomgrimpl.cpp",
    "engine/runtime/kernel/net/src/sys/win/udpdriver.cpp",
    "engine/runtime/kernel/src/sys/win/version_resource.cpp",
    "engine/runtime/kernel/src/sys/win/client.cpp",
    "engine/runtime/kernel/src/sys/win/input.cpp",
    "engine/runtime/kernel/src/sys/win/lt_cursor_impl.cpp",
    "engine/runtime/render_b/src/sys/d3d/d3dtexinterface.cpp",
    "engine/runtime/model/src/sys/d3d/d3d_model_load.cpp",
}


def platform_file(path):
    rel = os.path.relpath(path, SRC).replace("\\", "/").lower()
    if rel in PORTED_PLATFORM:
        return False
    # render_a runs on the port's Direct3D 8 (vita/platform/d3d8): kept.
    if rel.startswith("engine/runtime/render_a/"):
        return False
    return "/sys/win/" in rel or "/d3d" in rel or rel.endswith("d3d.cpp")


def compile_one(job, show=False):
    src, includes, defines, forced = job
    is_cxx = src.lower().endswith(".cpp")
    # The project's own include paths come first, as in the CMake build (a
    # target's include directories precede those of nolf2_flags): the game's
    # "stdafx.h" must be the project's, not libs/stdlith's.
    cmd = ["arm-vita-eabi-g++"]
    for i in includes:
        cmd += ["-I", i]
    cmd += ["-I", os.path.dirname(src)]
    cmd += FLAGS + (CXX_FLAGS if is_cxx else C_FLAGS)
    for d in defines:
        cmd.append("-D" + d)
    for f in forced:
        cmd += ["-include", f]
    cmd += ["-x", "c++" if is_cxx else "c", src]
    if not os.path.exists(src):
        return src, False, "missing source file", ([], [])
    if show:
        cmd = [c for c in cmd if c != "-w"]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        return r.stderr.replace(SRC + "/", "")
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    first, context, errs = "", [], []
    for line in r.stderr.splitlines():
        if " error: " in line or "fatal error:" in line:
            if not first:
                first = line
            errs.append(line)
            continue
        if first:
            continue
        if line.startswith(("In file included from", "                 from")):
            context.append(line)
        elif not line.startswith(" "):
            context = []
    return src, r.returncode == 0, first, (context, errs[1:] if ALL_ERRORS else [])


def normalize(err):
    msg = re.sub(r"^.*?(fatal error|error): ", "", err)
    msg = re.sub(r"'[^']*'", "'X'", msg) if "No such file" not in msg else msg
    return msg[:110]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--project", help="substring of a project name")
    ap.add_argument("-j", type=int, default=os.cpu_count())
    ap.add_argument("--out", default=os.path.join(ROOT, "docs", "census.md"))
    ap.add_argument("--log", help="also write every failing file's first error, "
                    "with its include chain, to this file")
    ap.add_argument("--show", metavar="SUBSTR",
                    help="compile only the sources whose path contains SUBSTR, with "
                    "warnings on, and print the compiler's output (the census uses -w, "
                    "which hides the cause of 'instantiating erroneous template')")
    ap.add_argument("--all-errors", action="store_true",
                    help="with --log, write every error of each file, not only the first")
    args = ap.parse_args()
    global ALL_ERRORS
    ALL_ERRORS = args.all_errors

    if args.show:
        for name, dsp in PROJECTS.items():
            if args.project and args.project.lower() not in name.lower():
                continue
            sources, inc, defs, forced = parse_dsp(os.path.join(SRC, dsp))
            for s in sources:
                if args.show in s:
                    out = compile_one((s, inc, defs, forced.get(s, [])), show=True)
                    print(f"== {name}: {os.path.relpath(s, SRC)}")
                    print(out)
                    return
        sys.exit(f"no source matches {args.show!r}")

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
            for src, ok, first, context in res:
                if not ok:
                    failures[src] = (first, context)
                    if not platform_file(src):
                        m = re.search(r"fatal error: (\S+): No such file", first)
                        if m:
                            headers[m.group(1)] += 1
                        else:
                            errors[normalize(first)] += 1
            done = sum(r[1] for r in res)
            print(f"{name}: {done}/{len(res)}", file=sys.stderr)

    out = ["# Compile census", "",
           "Generated by `tools/census.py` (`-fsyntax-only` per file, Vita flags). "
           "*Portable*: files outside `sys/win` and the D3D renderer, which are ported. "
           "*Platform*: Windows/D3D files, which are replaced by the Vita layer, not ported.", "",
           "| Project | Portable OK | Platform OK | Total OK |", "|---|---|---|---|"]
    tot = [0, 0, 0, 0]
    for name, res in results.items():
        port = [r[1] for r in res if not platform_file(r[0])]
        plat = [r[1] for r in res if platform_file(r[0])]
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
    if args.log:
        with open(args.log, "w") as f:
            for src in sorted(failures):
                first, context = failures[src]
                f.write(f"== {os.path.relpath(src, SRC)}\n")
                for line in context[0] + [first] + context[1]:
                    f.write(line.replace(SRC + "/", "") + "\n")
        print(f"wrote {args.log}", file=sys.stderr)


if __name__ == "__main__":
    main()
