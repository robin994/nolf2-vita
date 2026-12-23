#!/usr/bin/env python3
"""Names the functions in a samples.bin (vita/platform/sampler.cpp).

usage: samples.py samples.bin ELF [N]
"""
import bisect
import collections
import os
import struct
import subprocess
import sys

NM = os.path.join(os.environ.get("VITASDK", "/usr/local/vitasdk"), "bin/arm-vita-eabi-nm")


def main():
    d = open(sys.argv[1], "rb").read()
    v = struct.unpack("<%dI" % (len(d) // 4), d)
    t = []
    for l in subprocess.run([NM, "-nC", sys.argv[2]], capture_output=True, text=True, check=True).stdout.splitlines():
        p = l.split(" ", 2)
        if len(p) == 3 and p[0] and p[1] in "tTwW" and not p[2].startswith("$"):
            t.append((int(p[0], 16) & ~1, p[2]))
    move = (v[0] & ~1) - next(a for a, n in t if n.startswith("nolf2_start_sampler("))
    at = [a for a, _ in t]

    def name(x):
        x = (x & ~1) - move
        i = bisect.bisect_right(at, x) - 1
        return t[i][1][:100] if i >= 0 and x < at[-1] + 4096 else "(outside)"

    own, pairs = collections.Counter(), collections.Counter()
    n = 0
    for pc, lr in zip(v[1::2], v[2::2]):
        n += 1
        a = name(pc)
        own[a] += 1
        pairs[(a, name(lr))] += 1
    print(n, "samples")
    top = int(sys.argv[3]) if len(sys.argv) > 3 else 60
    for a, c in own.most_common(top):
        who = ", ".join("%s %.1f" % (l[:50], 100 * k / n) for (b, l), k in pairs.most_common(4000) if b == a and k > c * .15 and l != a)
        print("%5.1f%%  %s   <- %s" % (100 * c / n, a, who))


if __name__ == "__main__":
    main()
