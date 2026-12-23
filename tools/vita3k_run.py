"""Run the built eboot in Vita3K, in a private folder, and collect its results.

Everything is in build/vita3k/NAME (ignored by git): its own Vita file system
and configuration, so the user's Vita3K and other projects' runs aren't
touched, and several names can run at once. The game's files are cloned from
the PC install (copy on write). Times measured here say nothing about the
console's.

    python3 -I tools/vita3k_run.py NAME --game GAMEDIR [--shacccg FILE]
        [--watchdog N] [--args "..."] [--capture 0,60] [--input FILE] [--keep]

--shacccg names a libshacccg.suprx (vitaGL's shader compiler), needed the
first time. --watchdog ends the game after N seconds (60). --input is a
script of the controls (vita/platform/vita_padscript.h). --keep leaves
Save/ and Profiles/ as the previous run of this name left them.
"""
import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TITLE_ID = "NOLF20000"
VITA3K = "/Applications/Vita3K.app/Contents/MacOS/Vita3K"
USER_CONFIG = os.path.expanduser("~/Library/Application Support/Vita3K/Vita3K/config.yml")
FILES = ["engine.rez", "game.rez", "game2.rez", "gamedll.rez", "sound.rez", "ltmsg.dll",
         "autoexec.cfg", "update_v1x3.rez", "nolf2src.rez", "mappack001.rez",
         "mappack002.rez", "gamel.rez", "gamep.rez", "gamep2.rez"]


def clone(src, dst):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    subprocess.run(["cp", "-c", src, dst], check=True)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("name")
    ap.add_argument("--game", required=True)
    ap.add_argument("--shacccg")
    ap.add_argument("--watchdog", type=int, default=60)
    ap.add_argument("--args", default="")
    ap.add_argument("--capture", default="")
    ap.add_argument("--input")
    ap.add_argument("--movies", help="a folder made by tools/movies.py")
    ap.add_argument("--set", action="append", default=[], metavar="KEY=VALUE", help="another setting of Vita3K")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--eboot", default=os.path.join(ROOT, "build/vita/vita/vpk/eboot.bin"))
    ap.add_argument("--vita3k", default=VITA3K, help="another copy of the emulator's executable")
    a = ap.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_-]+", a.name):
        sys.exit("a plain name, please")

    run = os.path.join(ROOT, "build", "vita3k", a.name)
    fs = os.path.join(run, "fs")
    data = os.path.join(fs, "ux0/data/nolf2")
    app = os.path.join(fs, "ux0/app", TITLE_ID)
    os.makedirs(data, exist_ok=True)

    clone(a.eboot, app + "/eboot.bin")
    clone(os.path.join(os.path.dirname(a.eboot), "param.sfo"), app + "/sce_sys/param.sfo")
    shacccg = os.path.join(fs, "ur0/data/external/libshacccg.suprx")
    if a.shacccg:
        clone(a.shacccg, shacccg)
    elif not os.path.exists(shacccg):
        sys.exit("--shacccg is needed the first time")

    for n in os.listdir(a.game):
        if n.lower() in FILES and not os.path.exists(os.path.join(data, n)):
            clone(os.path.join(a.game, n), os.path.join(data, n))
    if not a.keep:
        for d in ("Save", "Profiles"):
            shutil.rmtree(os.path.join(data, d), ignore_errors=True)
    shutil.rmtree(data + "/Movies", ignore_errors=True)
    if a.movies:
        for n in os.listdir(a.movies):
            if n.lower().endswith(".mp4"):
                clone(os.path.join(a.movies, n), os.path.join(data, "Movies", n))
    for d in ("Save", "Profiles", "custom"):
        os.makedirs(os.path.join(data, d), exist_ok=True)
    if not os.path.exists(os.path.join(data, "Profiles/Default.prf")):
        clone(os.path.join(a.game, "Profiles/Default.prf"), os.path.join(data, "Profiles/Default.prf"))

    for n in os.listdir(data):
        if n in ("log.txt", "frametime.log", "d3d8.log", "args.txt", "capture.txt", "input.txt") \
                or re.fullmatch(r"capture_\d+\.ppm", n):
            os.remove(os.path.join(data, n))
    write(data + "/watchdog.txt", "%d exit\n" % a.watchdog)
    if a.args:
        write(data + "/args.txt", a.args + "\n")
    if a.capture:
        write(data + "/capture.txt", a.capture.replace(",", "\n") + "\n")
    if a.input:
        shutil.copyfile(a.input, data + "/input.txt")

    with open(USER_CONFIG) as f:
        cfg = f.read()
    for k, v in {"pref-path": fs + "/", "show-welcome": "false", "check-for-updates-mode": "0",
                 "discord-rich-presence": "false", "log-level": "2", "initial-setup": "true",
                 "warn-missing-firmware": "false", "disable-surface-sync": "false",
                 "audio-volume": "0", **dict(x.split("=", 1) for x in a.set)}.items():
        cfg = re.sub(r"(?m)^%s:.*$" % k, "%s: %s" % (k, v), cfg)
    write(run + "/config.yml", cfg)

    start = time.monotonic()
    with open(run + "/emu.log", "wb") as out:
        p = subprocess.Popen([a.vita3k, "--frontend", "sdl", "-c", run + "/config.yml", "-r", TITLE_ID],
                             stdout=out, stderr=subprocess.STDOUT)
        try:
            end = ""
            while p.poll() is None and time.monotonic() - start < a.watchdog + 30:
                time.sleep(1)
                try:
                    with open(data + "/log.txt", "rb") as f:
                        log = f.read()
                except OSError:
                    log = b""
                if b"end of the measurement" in log or b"main: exit()" in log:
                    end = "ended by itself"
                    time.sleep(3)
                    break
        finally:
            if p.poll() is None:
                p.send_signal(signal.SIGTERM)
                try:
                    p.wait(5)
                except subprocess.TimeoutExpired:
                    p.kill()
                    p.wait()
            else:
                end = end or "Vita3K left with %d" % p.returncode
    print("%s: %s after %d s" % (a.name, end or "no end: stopped", time.monotonic() - start))
    print("results in", data, "and", run + "/emu.log")


if __name__ == "__main__":
    main()
