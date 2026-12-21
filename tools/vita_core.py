"""Where each thread was in a PS Vita core dump of the eboot.

    python3 tools/vita_core.py [DUMP] [--elf build/vita/vita/nolf2] [--all] [--depth N]

DUMP defaults to the newest .psp2dmp in build/vita/. For each thread it
prints the program counter, and for the ones that crashed and the main thread
(--all: every one) the registers and a call stack. The stack is a scan: the
eboot has no frame pointers, so every stack word that is the return address
of a call in the eboot's code is listed, innermost first. Stale words of
earlier calls show up among the real ones; read it as candidates.

The ELF must be the build that crashed. Needs pyelftools and the VitaSDK's
addr2line.
"""
import argparse
import glob
import gzip
import os
import shutil
import struct
import subprocess
import sys

from elftools.elf.elffile import ELFFile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "vita")
STATUS = {1: "running", 2: "ready", 4: "standby", 8: "waiting", 16: "dormant",
          32: "deleted", 64: "dead", 128: "stagnant", 256: "suspended"}
STOP = {0x30002: "undefined instruction", 0x30003: "prefetch abort",
        0x30004: "data abort", 0x60080: "division by zero"}


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def cstr(b, o, n=32):
    return b[o:o + n].split(b"\0")[0].decode("ascii", "replace")


class Core:
    def __init__(self, path):
        raw = open(path, "rb").read()
        if raw[:2] == b"\x1f\x8b":
            raw = gzip.decompress(raw)
        phoff, phentsize, phnum = u32(raw, 28), *struct.unpack_from("<HH", raw, 42)
        self.mem, notes = [], {}
        for i in range(phnum):
            kind, off, vaddr, _, filesz = struct.unpack_from("<5I", raw, phoff + i * phentsize)
            data = raw[off:off + filesz]
            if kind == 1:
                self.mem.append((vaddr, data))
            elif kind == 4 and len(data) > 12:
                namesz, descsz, _ = struct.unpack_from("<3I", data, 0)
                name = cstr(data, 12, namesz)
                start = 12 + (namesz + 3 & ~3)
                notes[name] = data[start:start + descsz]
        self.modules = []
        d, o = notes["MODULE_INFO"], 8
        for _ in range(u32(d, 4)):
            nseg, name = u32(d, o + 0x4C), cstr(d, o + 0x24)
            o += 0x50
            self.modules.append((name, [(u32(d, o + s * 20 + 8), u32(d, o + s * 20 + 12))
                                        for s in range(nseg)]))
            o += nseg * 20 + 16
        regs = {}
        d, o = notes["THREAD_REG_INFO"], 8
        for _ in range(u32(d, 4)):
            regs[u32(d, o + 4)] = struct.unpack_from("<16I", d, o + 8)
            o += u32(d, o)
        self.threads = []
        d, o = notes["THREAD_INFO"], 8
        for _ in range(u32(d, 4)):
            uid = u32(d, o + 4)
            self.threads.append({"uid": uid, "name": cstr(d, o + 8), "stop": u32(d, o + 0x74),
                                 "status": struct.unpack_from("<H", d, o + 0x30)[0],
                                 "pc": u32(d, o + 0x9C), "regs": regs.get(uid)})
            o += u32(d, o)

    def locate(self, a):
        for name, segs in self.modules:
            for i, (start, size) in enumerate(segs):
                if start <= a < start + size:
                    return name, i, a - start
        return None

    def read(self, a, n):
        for start, data in self.mem:
            if start <= a < start + len(data):
                return data[a - start:a - start + n]
        return b""


class Eboot:
    def __init__(self, path):
        self.path = path
        with open(path, "rb") as f:
            seg = next(s for s in ELFFile(f).iter_segments() if s["p_type"] == "PT_LOAD")
            self.base, self.text = seg["p_vaddr"], seg.data()
        self.tool = shutil.which("arm-vita-eabi-addr2line") or os.path.join(
            os.environ.get("VITASDK", "/usr/local/vitasdk"), "bin", "arm-vita-eabi-addr2line")

    def is_return(self, off):
        """Does a call end just before this offset (bit 0: Thumb)?"""
        t, thumb, off = self.text, off & 1, off & ~1
        if off < 4 or off > len(t):
            return False
        if not thumb:
            w = u32(t, off - 4) if off % 4 == 0 else 0
            return w & 0x0F000000 == 0x0B000000 or w & 0xFE000000 == 0xFA000000 \
                or w & 0x0FFFFFF0 == 0x012FFF30
        a, b = struct.unpack_from("<HH", t, off - 4)
        return (a & 0xF800 == 0xF000 and b & 0xC000 == 0xC000) or b & 0xFF87 == 0x4780

    def names(self, offs):
        if not offs:
            return {}
        out = subprocess.run([self.tool, "-e", self.path, "-f", "-C"],
                             input="".join("0x%x\n" % (self.base + o) for o in offs),
                             capture_output=True, text=True, check=True).stdout.splitlines()
        res = {}
        for i, o in enumerate(offs):
            fn, line = out[2 * i], out[2 * i + 1]
            res[o] = fn + "  " + line.replace(ROOT + "/", "").split(" (disc")[0]
        return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dump", nargs="?")
    ap.add_argument("--elf", default=os.path.join(BUILD, "vita", "nolf2"))
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--depth", type=int, default=30)
    args = ap.parse_args()
    path = args.dump or max(glob.glob(os.path.join(BUILD, "*.psp2dmp")),
                            key=os.path.getmtime, default=None)
    if not path:
        sys.exit("no dump in " + BUILD)
    core, elf = Core(path), Eboot(args.elf)
    print(path)
    # The eboot is the module whose first segment is the ELF's in size
    main_mod = min(core.modules, key=lambda m: abs(m[1][0][1] - len(elf.text)) if m[1] else 1 << 32)[0]

    def eboot_off(a):
        loc = core.locate(a)
        return loc[2] if loc and loc[0] == main_mod and loc[1] == 0 else None

    want, stacks = set(), {}
    for i, t in enumerate(core.threads):
        off = eboot_off(t["pc"])
        if off is not None:
            want.add(off & ~1)
        if not t["regs"] or not (t["stop"] or i == 0 or args.all):
            continue
        frames = []
        lr = eboot_off(t["regs"][14])
        if lr is not None:
            frames.append((None, (lr & ~1) - 2))
        sp = t["regs"][13]
        data = core.read(sp, 0x40000)
        for o in range(0, len(data) - 3, 4):
            r = eboot_off(u32(data, o))
            if r is not None and elf.is_return(r):
                frames.append((o, (r & ~1) - 2))
                if len(frames) >= args.depth:
                    break
        stacks[t["uid"]] = frames
        want.update(f[1] for f in frames)
    names = elf.names(sorted(want))

    def where(a):
        loc = core.locate(a)
        if not loc:
            return "0x%08x" % a
        off = eboot_off(a)
        return names[off & ~1] if off is not None else "%s@%d+0x%x" % (loc[0], loc[1] + 1, loc[2])

    for t in core.threads:
        print("\n%s <0x%x> %s%s\n  pc %s" % (
            t["name"], t["uid"], STATUS.get(t["status"], hex(t["status"])),
            ", STOPPED: " + STOP.get(t["stop"], hex(t["stop"])) if t["stop"] else "", where(t["pc"])))
        if t["uid"] in stacks:
            r = t["regs"]
            print("  " + " ".join("r%d=%x" % (n, r[n]) for n in range(13)))
            print("  sp=%x lr=%s" % (r[13], where(r[14]) if eboot_off(r[14]) is None else "(first below)"))
            for o, f in stacks[t["uid"]]:
                print("  %s %s" % ("lr    " if o is None else "+%05x" % o, names[f]))


if __name__ == "__main__":
    main()
