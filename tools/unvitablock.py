#!/usr/bin/env python3
"""Undo NOLF2SRC_VITA blocks: put back the original branch of every block in
FILE whose "// Vita:" comment contains TEXT (the inverse of vitablock.py, for
a block made at the wrong lines).

    python3 -I tools/unvitablock.py FILE TEXT

FILE is relative to src/. Blocks with no #else (additions) are removed.
"""
import os
import sys

SRC = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src")


def main():
    path, text = os.path.join(SRC, sys.argv[1]), sys.argv[2].encode("latin-1")
    b = open(path, "rb").read()
    nl = b"\r\n" if b"\r\n" in b else b"\n"
    lines = b.split(nl)
    out, i, n = [], 0, 0
    while i < len(lines):
        if (lines[i].strip() == b"#ifdef NOLF2SRC_VITA" and i + 1 < len(lines)
                and b"// Vita:" in lines[i + 1] and text in lines[i + 1]):
            j, depth, els = i + 1, 0, None
            while True:
                t = lines[j].strip()
                if t.startswith(b"#if"):
                    depth += 1
                elif t.startswith(b"#endif"):
                    if depth == 0:
                        break
                    depth -= 1
                elif t.startswith(b"#else") and depth == 0:
                    els = j
                j += 1
            out += lines[els + 1:j] if els is not None else []
            i, n = j + 1, n + 1
            continue
        out.append(lines[i])
        i += 1
    open(path, "wb").write(nl.join(out))
    print(f"{sys.argv[1]}: {n} block(s) undone")


if __name__ == "__main__":
    main()
