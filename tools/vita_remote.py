"""Asks a diagnostics eboot (cmake -DNOLF2_REMOTE=ON, vita/platform/remote.cpp)
what its threads do, over the network and without the card.

    python3 -I tools/vita_remote.py [--host IP] [--elf build/release/vita/nolf2] [--depth N]

For each thread: its state (1 running, 2 ready, 8 waiting), what it waits for
and who holds it, and the return addresses on its stack, innermost first. As in
vita_core.py they are candidates: stale words of earlier calls are among them.
"""
import argparse
import os
import re
import socket
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vita_core


class Remote:
    def __init__(self, host, timeout=20):
        self.s = socket.create_connection((host, 1400), timeout=timeout)

    def read(self, n):
        out = bytearray()
        while len(out) < n:
            block = self.s.recv(n - len(out))
            if not block:
                raise ConnectionError("the game closed the connection")
            out.extend(block)
        return bytes(out)

    def ask(self, letter):
        self.s.sendall(letter)
        return self.read(struct.unpack("<I", self.read(4))[0])

    def close(self):
        self.s.close()


def show(text, elf, depth):
    eboot = vita_core.Eboot(elf)
    lines = text.splitlines()
    print(lines[0])
    base = int(re.search(r"text 0x([0-9a-f]+)", lines[0])[1], 16)
    out, all_ = [], set()
    for line in lines[1:]:
        if line.startswith("thread "):
            out.append("\n" + line)
            continue
        found = []
        for word in line.split():
            at, address = (int(x, 16) for x in word.split(":"))
            if eboot.is_return(address - base):
                found.append((at, (address - base & ~1) - 2))
        found = found[:depth] if depth else found
        out += found
        all_.update(off for _, off in found)
    names = eboot.names(sorted(all_))  # once for all: the ELF is big
    for x in out:
        print(x if isinstance(x, str) else "  %6x  %s" % (x[0], names[x[1]][:150]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--host", default="192.168.1.79")
    ap.add_argument("--elf", default=os.path.join(vita_core.ROOT, "build", "release", "vita", "nolf2"))
    ap.add_argument("--depth", type=int, default=0)
    ap.add_argument("--saved", help="a file with the answer, instead of asking")
    a = ap.parse_args()
    if a.saved:
        text = open(a.saved).read()
    else:
        r = Remote(a.host)
        text = r.ask(b"t").decode("latin1")
        r.close()
    show(text, a.elf, a.depth)


if __name__ == "__main__":
    main()
