#!/usr/bin/env python3
"""Remove token pastes that do not form a token: `kGoal_##label##,`.

MSVC 6 lets `##` "paste" an identifier with punctuation and simply leaves two
tokens; GCC rejects it ("pasting X and , does not give a valid preprocessing
token"). Dropping such a `##` gives the same two tokens on both compilers, so
this is applied mechanically on import (tools/import_upstream.sh), like the
backslash include paths.

A `##` is dropped when the character next to it, on either side (spaces
skipped), is not part of an identifier or a number: punctuation, a line start
or a line end. One difference remains in principle: an operand of `##` is not
macro-expanded, a plain operand is. It matters only if a macro argument is
itself a macro name; the census and the build would show it.

    python3 -I tools/fix_token_paste.py src/        # rewrites in place
"""
import os
import re
import sys

IDENT = re.compile(r"[A-Za-z0-9_]")


def fix_line(line):
    out, i, changed = [], 0, False
    while i < len(line):
        if line.startswith("##", i):
            j = i - 1
            while j >= 0 and line[j] in " \t":
                j -= 1
            k = i + 2
            while k < len(line) and line[k] in " \t":
                k += 1
            left_ok = j >= 0 and IDENT.match(line[j])
            right_ok = k < len(line) and IDENT.match(line[k])
            # A stringizing or pasting neighbour ("#x", "a ## ## b") is left alone.
            if (j >= 0 and line[j] == "#") or (k < len(line) and line[k] == "#"):
                left_ok = right_ok = True
            if not (left_ok and right_ok):
                i += 2
                changed = True
                continue
        out.append(line[i])
        i += 1
    return "".join(out), changed


def fix_file(path):
    with open(path, encoding="latin-1", newline="") as f:
        lines = f.read().split("\n")
    in_macro, changed = False, False
    for n, line in enumerate(lines):
        starts = re.match(r"\s*#\s*define\b", line)
        if (starts or in_macro) and "##" in line:
            lines[n], c = fix_line(line)
            changed |= c
        in_macro = (starts or in_macro) and line.rstrip("\r").endswith("\\")
    if changed:
        with open(path, "w", encoding="latin-1", newline="") as f:
            f.write("\n".join(lines))
    return changed


def main():
    count = 0
    for root in sys.argv[1:]:
        for dirpath, _, files in os.walk(root):
            for name in files:
                if name.lower().endswith((".h", ".hpp", ".cpp", ".c", ".inl")):
                    count += fix_file(os.path.join(dirpath, name))
    print(f"token pastes fixed in {count} files")


if __name__ == "__main__":
    main()
