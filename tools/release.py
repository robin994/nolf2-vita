#!/usr/bin/env python3
"""The files of a public release (robin994/nolf2-vita), in build/public/VERSION: VPK, movie tool, relink kit, guide, notes.

    python3 tools/release.py v0.1.0-beta.3

Links the program from the objects of build/release, without compiling and without their debug sections: the linker puts
its thumb veneers in another order without them, so the public program is the kit's, not build/release's own (same code,
same addresses). relink.py --verify-stock, run here at the end on the kit as downloaded, says whether they match. Refuses a build with the diagnostics (NOLF2_REMOTE), game data,
or a path or name of this computer. The texts and licences are in docs/release. Same scheme as i-ninja-recomp's."""
import hashlib
import importlib.util
import io
import json
import os
import pathlib
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import zipfile

TOP = pathlib.Path(__file__).resolve().parent.parent
SDK = pathlib.Path(os.environ.get("VITASDK", "/usr/local/vitasdk"))
os.environ["VITASDK"] = str(SDK)
os.environ["PATH"] = f"{SDK / 'bin'}:{os.environ['PATH']}"
VGL, BUILD, TEXTS = TOP / "build/vitagl", TOP / "build/release", TOP / "docs/release"
HUB = "https://github.com/robin994/PSVita-Releases"
REPO = "https://github.com/robin994/nolf2-vita"
SLUG = "no-one-lives-forever-2"
LGPL = ("-lvitashark", "-lSceShaccCgExt", "-lpthread")
PRIVATE = re.compile(rb"/Users/(?!runner/)[^\0]*|/private/tmp[^\0]*|192\.168\.\d+\.\d+|" + re.escape(pathlib.Path.home().name.encode()))
FILES = {"sce_sys/param.sfo", "eboot.bin", "sce_sys/icon0.png", "sce_sys/pic0.png", "sce_sys/livearea/contents/bg0.png",
         "sce_sys/livearea/contents/frame1.png", "sce_sys/livearea/contents/template.xml"}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def zipped(folder, out):
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in sorted(p for p in folder.rglob("*") if p.is_file()):
            info = zipfile.ZipInfo(f"{folder.name}/{f.relative_to(folder)}", (2026, 1, 1, 0, 0, 0))
            info.external_attr = (0o100755 if f.suffix == ".sh" else 0o100644) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, f.read_bytes())


def private(name, data):
    if m := PRIVATE.search(data.replace(b"robin994/PSVita-Releases", b"").replace(b"robin994/nolf2-vita", b"")):
        sys.exit(f"private data in {name}: {m[0][:120]}")


def filled(name, fill):
    text = (TEXTS / name).read_text(encoding="utf-8")
    for key, value in fill.items():
        text = text.replace(f"@{key}@", value)
    left = re.search(r"@[A-Z]+\d*@", text)
    assert not left, (name, left)
    return text


def kit(folder, vpk, fill):
    (folder / "objects").mkdir(parents=True)
    (folder / "libs").mkdir()
    ninja = (BUILD / "build.ninja").read_text().replace("$\n", "")
    inputs, body = re.search(r"^build vita/nolf2: CXX_EXECUTABLE_LINKER\S* ([^|]*)[^\n]*\n((?:  .*\n)+)", ninja, re.M).groups()
    var = dict(re.findall(r"^  (\w+) = (.*)$", body, re.M))
    link = [*shlex.split(var["FLAGS"]), *(x for x in shlex.split(var["LINK_FLAGS"]) if "-Map=" not in x)]

    def ours(path):
        name = pathlib.Path(path).name.removesuffix(".obj").replace(".cpp", "").replace(".c", "")
        name = name if name.endswith((".o", ".a")) else name + ".o"
        out = folder / "objects" / name
        assert not out.exists(), name
        subprocess.run(["arm-vita-eabi-strip", "--strip-debug", "-o", out, BUILD / path], check=True)
        link.append(f"objects/{name}")

    for obj in inputs.split():
        ours(obj)
    for x in shlex.split(var["LINK_LIBRARIES"]):
        if x.endswith("libvitaGL.a"):
            # Kept with its debug sections (the linker would merge the strings in another order), this computer's path covered
            here = str(VGL).encode()
            (folder / "libs/libvitaGL.a").write_bytes(pathlib.Path(x).read_bytes().replace(here, b"vitaGL".rjust(len(here), b"/")))
            link.append("@lib/libvitaGL.a")
        elif x.endswith(".a"):
            ours(x)
        elif x in LGPL:
            name = f"lib{x[2:]}.a"
            shutil.copyfile(SDK / "arm-vita-eabi/lib" / name, folder / "libs" / name)
            link.append(f"@lib/{name}")
        else:
            link.append(x)
    # vitaGL: only the sources of the commit, its name written in the Makefile because there is no .git here
    tar = subprocess.run(["git", "-C", VGL, "archive", "--prefix=vitaGL/", "HEAD"], check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(folder)
    shutil.rmtree(folder / "vitaGL/samples", ignore_errors=True)
    make = folder / "vitaGL/Makefile"
    text, n = make.read_text(), "$(shell git rev-parse --short HEAD)"
    assert n in text
    make.write_text(text.replace(n, fill["VGL7"]))
    shutil.copytree(TEXTS / "LICENSES", folder / "LICENSES")
    for name in ("relink.py", "build-vitagl.sh"):
        shutil.copy(TEXTS / name, folder / name)
    data = {"vpk": vpk.name, "vpk_sha256": "", "link": link, "segments": []}
    (folder / "kit.json").write_text(json.dumps(data))
    spec = importlib.util.spec_from_file_location("relink", folder / "relink.py")
    relink = importlib.util.module_from_spec(spec)
    sys.dont_write_bytecode = True
    spec.loader.exec_module(relink)
    # The public program and its VPK
    with tempfile.TemporaryDirectory() as work:
        velf = relink.link({p.name: p for p in (folder / "libs").glob("*.a")}, pathlib.Path(work).resolve())
        data["segments"] = relink.segments(velf)
        code, (at,), (size, count) = velf.read_bytes(), struct.unpack_from("<I", velf.read_bytes(), 28), struct.unpack_from("<HH", velf.read_bytes(), 42)
        for i in range(count):                                               # the eboot is compressed: the segments it holds
            start, _, _, length = struct.unpack_from("<4I", code, at + i * size + 4)
            private("the program", code[start:start + length])
        with zipfile.ZipFile(BUILD / "vita/vpk/nolf2.vpk") as src, zipfile.ZipFile(vpk, "w") as dst:
            if set(src.namelist()) != FILES:
                sys.exit(f"unexpected files in the VPK: {set(src.namelist()) ^ FILES}")
            for info in src.infolist():
                part = (velf.parent / "eboot.bin").read_bytes() if info.filename == "eboot.bin" else src.read(info)
                private(f"{vpk.name}/{info.filename}", part)
                dst.writestr(info, part)
    data["vpk_sha256"] = fill["SHA"] = sha(vpk)
    (folder / "kit.json").write_text(json.dumps(data, indent=1))
    (folder / "README.md").write_text(filled("RELINK.md", fill))


def main():
    version = sys.argv[1]
    if "NOLF2_REMOTE:BOOL=OFF" not in (BUILD / "CMakeCache.txt").read_text():
        sys.exit("build/release has the diagnostics: cmake -DNOLF2_REMOTE=OFF build/release, then build again")
    out = TOP / "build/public" / version
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    base = f"{SLUG}-{version}"
    vpk, tools, relink, setup = (out / n for n in (f"{base}.vpk", f"{SLUG}-movie-tool-{version}.zip", f"{base}-relink.zip", "SETUP.md"))
    commit = subprocess.run(["git", "-C", VGL, "rev-parse", "HEAD"], check=True, capture_output=True, text=True).stdout.strip()
    fill = {"VERSION": version, "VPK": vpk.name, "TOOLS": tools.name, "KIT": relink.name, "VGL": commit, "VGL7": commit[:7],
            "REL": f"{REPO}/releases/tag/{version}", "DL": f"{REPO}/releases/download/{version}", "HUB": f"{HUB}#game-ports"}
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        t = tmp / tools.stem
        t.mkdir()
        shutil.copy(TOP / "tools/movies.py", t / "movies.py")
        zipped(t, tools)
        kit(tmp / relink.stem, vpk, fill)
        zipped(tmp / relink.stem, relink)
        for f in tmp.rglob("*"):
            if f.is_file():
                private(f.name, f.read_bytes())
    setup.write_text(filled("SETUP.md", fill), encoding="utf-8")
    files = [vpk, tools, relink, setup]
    sums = "\n".join(f"{sha(f)}  {f.name}" for f in files)
    (out / "SHA256SUMS.txt").write_text(sums + "\n")
    (out / "notes.md").write_text(filled("NOTES.md", {**fill, "SUMS": sums}), encoding="utf-8")
    with tempfile.TemporaryDirectory() as tmp:                               # the zip as whoever downloads it gets it
        zipfile.ZipFile(relink).extractall(tmp)
        subprocess.run([sys.executable, f"{tmp}/{relink.stem}/relink.py", vpk, "--verify-stock", "--output", f"{tmp}/stock.vpk"],
                       check=True, stderr=subprocess.DEVNULL)
    for f in sorted(out.iterdir()):
        print(f"{f.stat().st_size:>9}  {f.name}")


if __name__ == "__main__":
    main()
