#!/usr/bin/env python3
"""Put one of the game's DLLs together as a relocatable object for the eboot.

On Windows CShell.dll, Object.lto and ClientFx.fxd are separate modules:
each has its own copy of the static libraries it links (ButeMgr, lith, ...)
and shows the engine only the names it exports. The Vita has no dynamic
loading, so the eboot links them all; to keep them apart as on Windows each
module is first linked on its own (ld -r) and then closed (objcopy):

  - the module's objects all go in (--whole-archive), its libraries only for
    what the module uses, as a DLL link takes them;
  - --force-group-allocation dissolves the COMDAT groups (inline functions,
    template instances), which the eboot's link would otherwise merge with
    the other modules' of the same name;
  - each exported name gets the module's prefix (nolf2_<module>_<name>),
    which the platform layer's GetProcAddress looks up, and every other
    symbol the module defines becomes local.

What the module still needs from outside (C and C++ runtime, the Win32
functions of vita/compat, the Vita SDK) stays undefined; the list is
written next to the object. A module that needs a name the engine's
libraries define (--engine) would bind to the engine's copy in the eboot,
where on Windows it would not have linked: that is an error, unless the name
is in --allow (one the Vita platform layer provides in place of a DLL).

    link_module.py --name cshell --out cshell.o \
        --whole libgame_clientshell_to2.a --libs libgame_clientshellshared.a ... \
        --export SetMasterDatabase --engine liblt_engine.a ...
"""
import argparse
import os
import subprocess
import sys


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(" ".join(cmd) + "\n" + r.stdout + r.stderr)
        sys.exit(r.returncode)
    return r.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--whole", nargs="+", required=True)
    ap.add_argument("--libs", nargs="*", default=[])
    ap.add_argument("--export", nargs="*", default=[])
    # names kept global as they are: the program's entry point (main)
    ap.add_argument("--keep", nargs="*", default=[])
    ap.add_argument("--engine", nargs="*", default=[])
    ap.add_argument("--allow", nargs="*", default=[])
    # The module's variables and constructors in sections of their own
    # (nolf2_<name>_data, _bss, _init), its destructors under its own handle
    # (nolf2_<name>_dso): the loader renews them, as Windows does with a DLL
    # unloaded and loaded again (win32_module.cpp)
    ap.add_argument("--reload", action="store_true")
    ap.add_argument("--ld", default="arm-vita-eabi-ld")
    ap.add_argument("--objcopy", default="arm-vita-eabi-objcopy")
    ap.add_argument("--nm", default="arm-vita-eabi-nm")
    ap.add_argument("--objdump", default="arm-vita-eabi-objdump")
    a = ap.parse_args()

    tmp = a.out + ".r.o"
    run([a.ld, "-r", "--force-group-allocation", "-o", tmp,
         "--whole-archive"] + a.whole + ["--no-whole-archive", "--start-group"] + a.libs + ["--end-group"])

    defined = set(run([a.nm, "--defined-only", "-g", "--format=just-symbols", tmp]).split())
    if not a.export and not a.keep:
        sys.exit(f"{a.name}: nothing exported")
    missing = [e for e in a.export + a.keep if e not in defined]
    if missing:
        sys.exit(f"{a.name}: exports not defined: {' '.join(missing)}")

    renamed = [f"nolf2_{a.name}_{e}" for e in a.export]
    if renamed:
        cmd = [a.objcopy]
        for e, r in zip(a.export, renamed):
            cmd += ["--redefine-sym", f"{e}={r}"]
        run(cmd + [tmp, tmp])
    if a.reload:
        kinds = {".data": "data", ".bss": "bss", ".init_array": "init"}
        cmd = [a.objcopy, "--redefine-sym", f"__dso_handle=nolf2_{a.name}_dso"]
        for line in run([a.objdump, "-h", "-w", tmp]).splitlines():
            f = line.split()
            if len(f) < 7 or not f[0].isdigit():
                continue
            kind = next((k for k in kinds if f[1] == k or f[1].startswith(k + ".")), None)
            if kind:
                cmd += ["--rename-section", f"{f[1]}=nolf2_{a.name}_{kinds[kind]}"]
            elif "ALLOC" in line and "READONLY" not in line:
                sys.exit(f"{a.name}: --reload does not know the section {f[1]}")
        run(cmd + [tmp, tmp])
    cmd = [a.objcopy]
    for r in renamed + a.keep:
        cmd += ["--keep-global-symbol", r]
    run(cmd + [tmp, a.out])
    os.remove(tmp)

    undefined = sorted(set(run([a.nm, "-u", "--format=just-symbols", a.out]).split()))
    with open(a.out + ".undefined.txt", "w") as f:
        f.write("\n".join(undefined) + "\n")

    if a.engine:
        engine = set(run([a.nm, "--defined-only", "-g", "--format=just-symbols"] + a.engine).split())
        crossing = [u for u in undefined if u in engine and u not in a.allow]
        if crossing:
            cxxfilt = a.nm[:-2] + "c++filt" if a.nm.endswith("nm") else "c++filt"
            names = run([cxxfilt] + crossing)
            os.remove(a.out)
            sys.exit(f"{a.name}: uses names the engine defines (on Windows a link error):\n" + names)


if __name__ == "__main__":
    main()
