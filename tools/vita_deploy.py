"""Install, start and read back the eboot on a PS Vita over the network.

The console runs VitaCompanion: FTP on port 1337, commands on port 1338
("promote <dir>" installs an unpacked application folder, "launch <TITLEID>"
starts a title). This tool touches only the game's data folder
(ux0:data/nolf2) and its own title (NOLF20000): other titles and their files
are never read or changed, and it sends no kill, destroy or reboot command.

    python3 -I tools/vita_deploy.py [--host IP] check     # data folder, installed or not
    python3 -I tools/vita_deploy.py [--host IP] install   # eboot (first time: promote)
    python3 -I tools/vita_deploy.py [--host IP] launch
    python3 -I tools/vita_deploy.py [--host IP] log       # ux0:data/nolf2/log.txt -> build/vita/log.txt
    python3 -I tools/vita_deploy.py [--host IP] data GAMEDIR [--profile FILE]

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
import hashlib
import io
import ipaddress
import os
import socket
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VPK_DIR = os.path.join(ROOT, "build", "vita", "vita", "vpk")
TITLE_ID = "NOLF20000"
DATA = "ux0:data/nolf2"
APP = "ux0:app/" + TITLE_ID
STAGE = DATA + "/install"
DEFAULT_HOST = "192.168.1.79"


def private_ipv4(text):
    ip = ipaddress.IPv4Address(text)
    if not ip.is_private:
        raise argparse.ArgumentTypeError("use the console's private LAN address")
    return str(ip)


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
        try:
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
# (vita/platform/vita_main.cpp) and the engine (engine.rez) load, and the
# settings and default profile.
DATA_FILES = ["Engine.REZ", "GAME.REZ", "GAME2.REZ", "GAMEDLL.REZ", "SOUND.REZ",
              "autoexec.cfg"]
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
    sfo = os.path.join(VPK_DIR, "param.sfo")
    if not os.path.exists(eboot) or not os.path.exists(sfo):
        sys.exit("build the package first: ninja -C build/vita nolf2_vpk")
    apps = v.names("ux0:app") or set()
    if TITLE_ID in apps:
        # Installed: the eboot alone changes (same param.sfo)
        v.put(eboot, APP + "/eboot.bin")
        return
    digest = hashlib.sha256(open(eboot, "rb").read()).hexdigest()[:16]
    stage = STAGE + "/" + digest
    v.mkdirs(stage + "/sce_sys")
    v.put(eboot, stage + "/eboot.bin")
    v.put(sfo, stage + "/sce_sys/param.sfo")
    print("promote:", v.command("promote " + stage))
    if TITLE_ID not in (v.names("ux0:app") or set()):
        sys.exit("promote did not install " + TITLE_ID)
    print("installed", TITLE_ID)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", type=private_ipv4, default=DEFAULT_HOST)
    ap.add_argument("--timeout", type=int, default=20)
    ap.add_argument("action", choices=["check", "install", "launch", "log", "data"])
    ap.add_argument("gamedir", nargs="?", help="data: the PC game folder")
    ap.add_argument("--profile", help="data: the Default.prf to copy")
    args = ap.parse_args()
    if args.action == "data" and not args.gamedir:
        ap.error("data needs the PC game folder")
    v = Vita(args.host, args.timeout)
    try:
        if args.action == "check":
            check(v)
        elif args.action == "install":
            install(v)
        elif args.action == "data":
            upload_data(v, args.gamedir, args.profile)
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
