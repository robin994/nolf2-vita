#!/usr/bin/env python3
"""Lists what a level holds, from the game's archives: every object with its
class, name, position and commands. For writing tests that play a level.

usage: world_objects.py GAMEDIR levels
       world_objects.py GAMEDIR LEVEL [WORD...]     objects with every word
       world_objects.py GAMEDIR extract PATH OUT    one file of the archives
"""
import os
import struct
import sys


class Rez:
    def __init__(self, path):
        self.f = open(path, "rb")
        h = self.f.read(200)
        # 2+60+2+60+2+1 bytes of text, then the format's numbers
        self.version, self.root, self.size = struct.unpack_from("<3I", h, 127)
        self.files = {}
        self.walk(self.root, self.size, "")

    def walk(self, pos, size, prefix):
        self.f.seek(pos)
        d = self.f.read(size)
        p = 0

        def text(p):
            e = d.index(b"\0", p)
            return d[p:e].decode("latin-1"), e + 1

        dirs = []
        while p + 4 <= len(d):
            kind, = struct.unpack_from("<I", d, p)
            p += 4
            if kind == 1:
                at, n, _ = struct.unpack_from("<3I", d, p)
                name, p = text(p + 12)
                dirs.append((at, n, prefix + name + "/"))
            else:
                at, n, _, _, ext, keys = struct.unpack_from("<6I", d, p)
                name, p = text(p + 24)
                _, p = text(p)
                p += 4 * keys
                ext = struct.pack(">I", ext).strip(b"\0").decode("latin-1")
                self.files[(prefix + name + "." + ext).lower()] = (at, n)
        for a in dirs:
            if a[1]:
                self.walk(*a)

    def read(self, name):
        at, n = self.files[name]
        self.f.seek(at)
        return self.f.read(n)


def archives(game):
    out = []
    for n in sorted(os.listdir(game)):
        if n.lower().endswith(".rez"):
            out.append(Rez(os.path.join(game, n)))
    return out


def find(rezs, name):
    for r in reversed(rezs):
        if name.lower() in r.files:
            return r.read(name.lower())
    sys.exit("not found: " + name)


def objects(d):
    """The world file's objects: [(class, {property: value})]."""
    p, = struct.unpack_from("<I", d, 4)
    n, = struct.unpack_from("<I", d, p)
    p += 4
    out = []

    def text(p):
        k, = struct.unpack_from("<H", d, p)
        return d[p + 2:p + 2 + k].decode("latin-1"), p + 2 + k

    for _ in range(n):
        end = struct.unpack_from("<H", d, p)[0]
        cls, q = text(p + 2)
        count, = struct.unpack_from("<I", d, q)
        q += 4
        props = {}
        for _ in range(count):
            name, q = text(q)
            code, _, size = struct.unpack_from("<BIH", d, q)
            q += 7
            if code == 0:
                props[name] = text(q)[0]
            elif code in (1, 2):
                props[name] = struct.unpack_from("<3f", d, q)
            elif code in (3, 6):
                props[name] = struct.unpack_from("<f", d, q)[0]
            elif code == 5:
                props[name] = d[q] != 0
            elif code == 7:
                props[name] = struct.unpack_from("<4f", d, q)
            else:
                props[name] = d[q:q + size].hex()
            q += size
        out.append((cls, props))
        p = p + 2 + end if p + 2 + end == q else q
    return out


def line(cls, props):
    def show(v):
        if isinstance(v, tuple):
            return "(" + " ".join("%.0f" % x if abs(x) >= 10 else "%.2g" % x for x in v) + ")"
        return "%g" % v if isinstance(v, float) else str(v)
    rest = [k + "=" + show(v) for k, v in props.items()
            if k not in ("Name", "Pos") and v not in ("", 0.0, False) and (isinstance(v, str) and not k.lower().endswith("sound") or k == "Dims")]
    return "%s %s %s | %s" % (cls, props.get("Name", "-"), show(props.get("Pos", "")), " ; ".join(rest))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    rezs = archives(sys.argv[1])
    what = sys.argv[2]
    if what == "levels":
        for r in rezs:
            for n in sorted(r.files):
                if n.startswith("worlds/") and n.endswith(".dat"):
                    print(n)
    elif what == "extract":
        with open(sys.argv[4], "wb") as f:
            f.write(find(rezs, sys.argv[3]))
    else:
        words = [w.lower() for w in sys.argv[3:]]
        for o in objects(find(rezs, "worlds/retailsingleplayer/%s.dat" % what)):
            s = line(*o)
            if all(w in s.lower() for w in words):
                print(s)


if __name__ == "__main__":
    main()
