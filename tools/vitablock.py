#!/usr/bin/env python3
"""Wrap lines of a src/ file in a NOLF2SRC_VITA block (docs/PORT_PLAN.md,
convention 1): the port's lines in the #ifdef branch, the original lines,
untouched, in the #else.

    python3 -I tools/vitablock.py FILE START[-END] --why "VC6 for-scope" \\
        --new "    int i;" --new "    for (i = 0; i < n; i++)"

    # Or a substitution on the original lines (Python regex):
    python3 -I tools/vitablock.py FILE 50 --why "..." --sub 'eDataType::' ''

FILE is relative to src/ or absolute. Lines are 1-based, as compiler errors
give them. The file's line endings (CRLF or LF) are kept. The new lines are
indented like the first original line when they are given without
indentation. It refuses lines that are already inside a NOLF2SRC_VITA
block (a fix is never applied twice) and a range with an unbalanced
#if/#endif.
"""
import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file")
    ap.add_argument("lines", help="START or START-END (1-based, inclusive)")
    ap.add_argument("--why", required=True, help="the reason, one line")
    ap.add_argument("--new", action="append", default=[], help="a replacement line")
    ap.add_argument("--sub", nargs=2, action="append", default=[],
                    metavar=("PATTERN", "REPL"), help="regex substitution on the original lines")
    ap.add_argument("--expect", help="text the original lines must contain")
    ap.add_argument("--first", action="store_true",
                    help="line START is an #if/#ifdef/#ifndef: put a NOLF2SRC_VITA branch in "
                    "front of it (#if defined(NOLF2SRC_VITA) ... #elif <its condition>), with "
                    "the --new lines, or with a copy of its first branch if --new is not given")
    ap.add_argument("--big", action="store_true",
                    help="allow a range of more than 300 lines (a guard against a wrong "
                    "line number turning half a file into one block)")
    ap.add_argument("--add", action="store_true",
                    help="insert the --new lines after line START as a block with no "
                    "#else (the original has nothing there); --expect checks line START")
    args = ap.parse_args()

    path = args.file if os.path.isabs(args.file) else os.path.join(SRC, args.file)
    data = open(path, "rb").read()
    nl = b"\r\n" if b"\r\n" in data else b"\n"
    text = data.decode("latin-1")
    lines = text.split(nl.decode())

    if "-" in args.lines:
        a, b = (int(x) for x in args.lines.split("-"))
    else:
        a = b = int(args.lines)
    if not (1 <= a <= b <= len(lines)):
        sys.exit(f"{args.file}: lines {a}-{b} out of range (1-{len(lines)})")
    orig = lines[a - 1:b]

    if args.expect and args.expect not in "\n".join(orig):
        sys.exit(f"{args.file}:{a}: does not contain {args.expect!r}:\n" + "\n".join(orig))

    # Refuse a range that opens or closes a conditional without the other
    # half: wrapping it would change which code the preprocessor keeps.
    bal = 0
    for l in orig:
        s = l.strip()
        if re.match(r"#\s*if", s):
            bal += 1
        elif re.match(r"#\s*endif", s):
            bal -= 1
            if bal < 0:
                break
    if bal != 0 and not (args.first or args.add):
        sys.exit(f"{args.file}:{a}-{b}: unbalanced #if/#endif in the range")

    # Refuse to nest inside an existing NOLF2SRC_VITA block.
    depth = 0
    for l in lines[:a - 1]:
        s = l.strip()
        if re.match(r"#\s*if(def)?\b.*NOLF2SRC_VITA", s):
            depth += 1
        elif depth and re.match(r"#\s*endif", s):
            depth -= 1
    if depth:
        sys.exit(f"{args.file}:{a}: already inside a NOLF2SRC_VITA block")

    if b - a + 1 > 300 and not args.big:
        sys.exit(f"{args.file}:{a}-{b}: {b - a + 1} lines; check the range, or pass --big")

    if args.first:
        m = re.match(r"\s*#\s*(ifdef|ifndef|if)\s+(.*?)\s*(//.*|/\*.*)?$", orig[0])
        if not m or b != a:
            sys.exit(f"{args.file}:{a}: --first needs one #if/#ifdef/#ifndef line")
        kind, cond = m.group(1), m.group(2)
        cond = {"ifdef": f"defined({cond})", "ifndef": f"!defined({cond})"}.get(kind, cond)
        body, depth = [], 0
        for l in lines[a:]:
            t = l.strip()
            if re.match(r"#\s*if", t):
                depth += 1
            elif re.match(r"#\s*endif", t) or (depth == 0 and re.match(r"#\s*(else|elif)", t)):
                if depth == 0:
                    break
                if re.match(r"#\s*endif", t):
                    depth -= 1
            body.append(l)
        new = args.new or body
        block = ["#if defined(NOLF2SRC_VITA)", f"// Vita: {args.why}"] + new + [f"#elif {cond}"]
        lines[a - 1:a] = block
        open(path, "wb").write(nl.decode().join(lines).encode("latin-1"))
        print(f"{os.path.relpath(path, SRC)}:{a}: Vita branch in front of #{kind} ({len(new)} lines)")
        return

    if args.add:
        if not args.new or b != a:
            sys.exit("--add takes one line number and --new lines")
        indent = re.match(r"[ \t]*", orig[0]).group(0) if orig[0].strip() else ""
        block = ["#ifdef NOLF2SRC_VITA", f"{indent}// Vita: {args.why}"] + args.new + ["#endif"]
        lines[a:a] = block
        open(path, "wb").write(nl.decode().join(lines).encode("latin-1"))
        print(f"{os.path.relpath(path, SRC)}:{a}: added {len(args.new)} lines after it")
        return

    if args.new and args.sub:
        sys.exit("give --new or --sub, not both")
    if args.sub:
        new = []
        for l in orig:
            for pat, repl in args.sub:
                l = re.sub(pat, repl, l)
            new.append(l)
        if new == orig:
            sys.exit(f"{args.file}:{a}: --sub changed nothing")
    elif args.new:
        indent = re.match(r"[ \t]*", orig[0]).group(0)
        new = [l if l[:1] in (" ", "\t") or not l else indent + l for l in args.new]
    else:
        sys.exit("give --new or --sub")

    indent = re.match(r"[ \t]*", orig[0]).group(0)
    block = (["#ifdef NOLF2SRC_VITA", f"{indent}// Vita: {args.why}"] + new +
             ["#else"] + orig + ["#endif"])
    lines[a - 1:b] = block
    open(path, "wb").write(nl.decode().join(lines).encode("latin-1"))
    print(f"{os.path.relpath(path, SRC)}:{a}-{b}: wrapped ({len(orig)} -> {len(new)} lines)")


if __name__ == "__main__":
    main()
