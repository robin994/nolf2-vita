"""Install, start and read back the eboot on a PS Vita over the network.

The console runs VitaCompanion: FTP on port 1337, commands on port 1338
("launch <TITLEID>" starts a title). VitaCompanion cannot install a title:
the first time, install copies nolf2.vpk to the data folder and the player
installs it with VitaShell; after that it replaces eboot.bin over FTP. This tool touches only the game's data folder
(ux0:data/nolf2) and its own title (NOLF20000): other titles and their files
are never changed. It never sends destroy or reboot, and kill only for its
own title.

    python3 -I tools/vita_deploy.py [--host IP] check     # data folder, installed or not
    python3 -I tools/vita_deploy.py [--host IP] install   # eboot (first time: the vpk, for VitaShell)
    python3 -I tools/vita_deploy.py [--host IP] launch
    python3 -I tools/vita_deploy.py [--host IP] log       # ux0:data/nolf2/log.txt -> build/vita/log.txt
    python3 -I tools/vita_deploy.py [--host IP] run [--watchdog N] [--wait N] [--args "..."]
    python3 -I tools/vita_deploy.py [--host IP] data GAMEDIR [--profile FILE]

run closes the game if it is running, installs the eboot, launches it, and
waits (--wait seconds at most) for a core dump that was not there before or
for WinMain's end; then it saves log.txt and the new dump in build/vita/.
--watchdog N makes the eboot stop itself with a core dump after N seconds
(vita_main.cpp), to see where a hang is; without it the watchdog is off.
With --clean it ends the game instead, for a measurement.
--args adds to the game's command line (args.txt), such as
"+runworld Worlds\\RetailSinglePlayer\\c01s01 +FrameTimeLog 50"; the engine's
frametime.log is saved too.

data copies what the game reads from a PC install (retail, patched to 1.3)
into the data folder: the archives, autoexec.cfg and Profiles/Default.prf
(--profile names another file for it, such as 1.3's shipped one when the
install's own has been changed by play), and makes custom/ and Save/. A
file already there with the same size is skipped; each upload goes to a
.part name first and is renamed when its size checks.

The console may be shared with other work: start a title only when it is free
(launching closes whatever runs).
"""
import argparse
import ftplib
import io
import ipaddress
import os
import re
import socket
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VPK_DIR = os.path.join(ROOT, "build", "vita", "vita", "vpk")
TITLE_ID = "NOLF20000"
DATA = "ux0:data/nolf2"
APP = "ux0:app/" + TITLE_ID
DEFAULT_HOST = "192.168.1.79"


def private_ipv4(text):
    ip = ipaddress.IPv4Address(text)
    if not ip.is_private:
        raise argparse.ArgumentTypeError("use the console's private LAN address")
    return str(ip)


# A frame the vitaGL backend wrote (d3d8_gl.cpp)
CAPTURE = re.compile(r"capture_\d+\.ppm")


class Vita:
    def __init__(self, host, timeout):
        self.host, self.timeout = host, timeout
        self.ftp = ftplib.FTP()
        self.ftp.connect(host, 1337, timeout=timeout)
        self.ftp.login()

    def close(self):
        try:
            self.ftp.quit()
        except Exception:
            self.ftp.close()

    def names(self, path):
        try:
            return {p.rstrip("/").rsplit("/", 1)[-1] for p in self.ftp.nlst(path)}
        except ftplib.error_perm:
            return None

    def size(self, path):
        # In text mode, which a listing leaves on, the server counts the line
        # ends too: another number, and minutes of reading for a big file
        try:
            self.ftp.voidcmd("TYPE I")
            return self.ftp.size(path)
        except ftplib.error_perm:
            return None

    def mkdirs(self, path):
        parts = path.split("/")
        for i in range(2, len(parts) + 1):
            sub = "/".join(parts[:i])
            parent, leaf = sub.rsplit("/", 1)
            names = self.names(parent) or set()
            if leaf not in names:
                self.ftp.mkd(sub)

    def put(self, local, remote):
        with open(local, "rb") as f:
            self.ftp.storbinary("STOR " + remote, f, blocksize=64 * 1024)
        if self.size(remote) != os.path.getsize(local):
            raise RuntimeError("upload size mismatch: " + remote)
        print("uploaded", remote, os.path.getsize(local), "bytes")

    def get(self, remote):
        buf = io.BytesIO()
        self.ftp.retrbinary("RETR " + remote, buf.write)
        return buf.getvalue()

    def command(self, line):
        with socket.create_connection((self.host, 1338), timeout=self.timeout) as c:
            c.settimeout(self.timeout)
            c.sendall((line + "\n").encode("ascii"))
            c.shutdown(socket.SHUT_WR)
            out = bytearray()
            while True:
                block = c.recv(4096)
                if not block:
                    break
                out.extend(block)
        return out.decode("utf-8", "replace").strip()


# What the game reads from the PC install: the archives the command line
# (vita/platform/vita_main.cpp) and the engine (engine.rez) load, the engine's
# message strings (ltmsg.dll, read for its resources only), and the
# settings and default profile.
DATA_FILES = ["Engine.REZ", "GAME.REZ", "GAME2.REZ", "GAMEDLL.REZ", "SOUND.REZ",
              "ltmsg.dll", "autoexec.cfg"]
DATA_OPTIONAL = ["Update_v1x3.rez", "nolf2src.rez", "MapPack001.rez",
                 "MapPack002.rez", "GameL.rez", "GameP.rez", "GameP2.rez"]


def find_ci(folder, name):
    for n in os.listdir(folder):
        if n.lower() == name.lower():
            return os.path.join(folder, n)
    return None


def upload_data(v, src, profile):
    plan = []
    for name in DATA_FILES + DATA_OPTIONAL:
        local = find_ci(src, name)
        if local:
            plan.append((local, DATA + "/" + os.path.basename(local)))
        elif name in DATA_FILES:
            sys.exit("missing in " + src + ": " + name)
    if not profile:
        profiles = find_ci(src, "Profiles")
        profile = profiles and find_ci(profiles, "Default.prf")
    if not profile:
        sys.exit("no Profiles/Default.prf: pass --profile")
    plan.append((profile, DATA + "/Profiles/Default.prf"))
    for d in ("Profiles", "custom", "Save"):
        v.mkdirs(DATA + "/" + d)
    for local, remote in plan:
        if v.size(remote) == os.path.getsize(local):
            print("already there:", remote)
            continue
        part = remote + ".part"
        v.put(local, part)
        if v.size(remote) is not None:
            v.ftp.delete(remote)
        v.ftp.rename(part, remote)
    print("data ready in", DATA)


def upload_movies(v, src):
    names = [n for n in sorted(os.listdir(src)) if n.lower().endswith(".mp4")]
    if not names:
        sys.exit("no .mp4 in " + src + ": make them with tools/movies.py")
    v.mkdirs(DATA + "/Movies")
    for n in names:
        v.put(os.path.join(src, n), DATA + "/Movies/" + n)
    print("movies ready in", DATA + "/Movies:", ", ".join(names))


def check(v):
    data = v.names(DATA)
    if data is None:
        print(DATA, "does not exist: copy the game's data there first")
        return False
    lower = {n.lower() for n in data}
    print(DATA + ":", ", ".join(sorted(data)))
    if "game.rez" not in lower and "game" not in lower:
        print("missing: Game.rez")
    if "gamedll.rez" not in lower and "custom" not in lower:
        print("missing: GameDLL.rez (retail) or custom/ (upstream build)")
    apps = v.names("ux0:app") or set()
    print(TITLE_ID, "installed" if TITLE_ID in apps else "not installed")
    return True


def install(v):
    eboot = os.path.join(VPK_DIR, "eboot.bin")
    vpk = os.path.join(VPK_DIR, "nolf2.vpk")
    if not os.path.exists(eboot) or not os.path.exists(vpk):
        sys.exit("build the package first: ninja -C build/vita nolf2_vpk")
    apps = v.names("ux0:app") or set()
    if TITLE_ID in apps:
        # Installed: the eboot alone changes (same param.sfo)
        # Written only when it differs: the console's card is not to be trusted
        # with more writes than needed
        with open(eboot, "rb") as f:
            same = v.size(APP + "/eboot.bin") == os.path.getsize(eboot) and v.get(APP + "/eboot.bin") == f.read()
        if same:
            print("eboot already there")
            return
        v.put(eboot, APP + "/eboot.bin")
        return
    v.mkdirs(DATA)
    v.put(vpk, DATA + "/nolf2.vpk")
    print(TITLE_ID, "is not installed: install", DATA + "/nolf2.vpk",
          "with VitaShell, then run install again for later eboots")


def dumps(v):
    return {n for n in (v.names("ux0:data") or set()) if n.endswith(".psp2dmp")}


def save_log(v):
    try:
        data = v.get(DATA + "/log.txt")
    except ftplib.error_perm:
        data = b""
    with open(os.path.join(ROOT, "build", "vita", "log.txt"), "wb") as f:
        f.write(data)
    return data


def run(v, watchdog, wait, extra, clean=False, capture="", check_state=False, script=None):
    print("kill:", v.command("kill " + TITLE_ID))
    time.sleep(2)
    install(v)
    names = v.names(DATA) or set()
    if watchdog:
        v.ftp.storbinary("STOR " + DATA + "/watchdog.txt", io.BytesIO(b"%d%s\n" % (watchdog, b" exit" if clean else b"")))
    elif "watchdog.txt" in names:
        v.ftp.delete(DATA + "/watchdog.txt")
    if extra:
        v.ftp.storbinary("STOR " + DATA + "/args.txt", io.BytesIO(extra.encode("ascii") + b"\n"))
    elif "args.txt" in names:
        v.ftp.delete(DATA + "/args.txt")
    if capture:
        v.ftp.storbinary("STOR " + DATA + "/capture.txt", io.BytesIO(capture.replace(",", "\n").encode("ascii") + b"\n"))
    elif "capture.txt" in names:
        v.ftp.delete(DATA + "/capture.txt")
    if script:
        v.put(script, DATA + "/input.txt")
    elif "input.txt" in names:
        v.ftp.delete(DATA + "/input.txt")
    if check_state:
        v.ftp.storbinary("STOR " + DATA + "/checkstate.txt", io.BytesIO(b"1\n"))
    elif "checkstate.txt" in names:
        v.ftp.delete(DATA + "/checkstate.txt")
    for old in names:
        if old in ("log.txt", "frametime.log", "d3d8.log", "samples.bin", "samples_scene.bin") or CAPTURE.fullmatch(old):
            v.ftp.delete(DATA + "/" + old)
    before = dumps(v)
    print("launch:", v.command("launch " + TITLE_ID))
    start = time.monotonic()
    new, log = set(), b""
    while time.monotonic() - start < wait:
        time.sleep(3)
        log = save_log(v)
        new = dumps(v) - before
        if new or b"main: exit()" in log or b"WinMain returned" in log or b"end of the measurement" in log:
            break
    print("after %d s: %s" % (time.monotonic() - start,
                               "core dump" if new else "no core dump"))
    for n in sorted(new):
        # The console may still be writing it: wait for a steady size
        size = -1
        while v.size("ux0:data/" + n) != size:
            size = v.size("ux0:data/" + n)
            time.sleep(2)
        out = os.path.join(ROOT, "build", "vita", n)
        with open(out, "wb") as f:
            f.write(v.get("ux0:data/" + n))
        print("saved", out)
    names = v.names(DATA) or set()
    for name in sorted(names):
        if name in ("frametime.log", "d3d8.log", "samples.bin", "samples_scene.bin") or CAPTURE.fullmatch(name):
            out = os.path.join(ROOT, "build", "vita", name)
            with open(out, "wb") as f:
                f.write(v.get(DATA + "/" + name))
            print("saved", out)
    sys.stdout.write(save_log(v).decode("utf-8", "replace"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", type=private_ipv4, default=DEFAULT_HOST)
    ap.add_argument("--timeout", type=int, default=20)
    ap.add_argument("action", choices=["check", "install", "launch", "log", "run", "data", "movies"])
    ap.add_argument("gamedir", nargs="?", help="data: the PC game folder; movies: the folder made by tools/movies.py")
    ap.add_argument("--profile", help="data: the Default.prf to copy")
    ap.add_argument("--watchdog", type=int, default=0, help="run: seconds before a forced core dump")
    ap.add_argument("--clean", action="store_true", help="run: the watchdog ends the game, with no core dump")
    ap.add_argument("--check-state", action="store_true",
        help="run: compare the preparing thread's copy of the state at every draw (d3d8.log); not for timings")
    ap.add_argument("--capture", default="", help="run: frames to save as build/vita/capture_N.ppm, e.g. 0,60,300")
    ap.add_argument("--input", help="run: a script of the controls (vita/platform/vita_padscript.h)")
    ap.add_argument("--wait", type=int, default=60, help="run: seconds to wait for a result")
    ap.add_argument("--args", default="", help="run: arguments added to the game's command line")
    args = ap.parse_args()
    if args.action in ("data", "movies") and not args.gamedir:
        ap.error(args.action + " needs a folder")
    v = Vita(args.host, args.timeout)
    try:
        if args.action == "check":
            check(v)
        elif args.action == "install":
            install(v)
        elif args.action == "run":
            # The screen is on only while a run needs it
            print("screen on:", v.command("screen on"))
            try:
                run(v, args.watchdog, args.wait, args.args, args.clean, args.capture, args.check_state, args.input)
            finally:
                print("\nscreen off:", v.command("screen off"))
        elif args.action == "data":
            upload_data(v, args.gamedir, args.profile)
        elif args.action == "movies":
            upload_movies(v, args.gamedir)
        elif args.action == "launch":
            print("launch:", v.command("launch " + TITLE_ID))
        elif args.action == "log":
            data = v.get(DATA + "/log.txt")
            out = os.path.join(ROOT, "build", "vita", "log.txt")
            with open(out, "wb") as f:
                f.write(data)
            sys.stdout.write(data.decode("utf-8", "replace"))
            print("\n(saved to", out + ")")
    finally:
        v.close()


if __name__ == "__main__":
    main()
