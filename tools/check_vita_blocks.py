#!/usr/bin/env python3
"""Check convention 1 of docs/PORT_PLAN.md: every change the port makes to
src/ is inside a NOLF2SRC_VITA block, with the original code kept.

For every file under src/ that differs from the upstream import (the last
commit that changed src/UPSTREAM), take the working-tree file, keep the
non-Vita branch of each NOLF2SRC_VITA block, and compare with the imported
file. They must be identical.

    python3 -I tools/check_vita_blocks.py

Block forms understood:

    #ifdef NOLF2SRC_VITA / #if defined(NOLF2SRC_VITA)
        ...port...
    #else
        ...original...
    #endif

    #ifndef NOLF2SRC_VITA
        ...original, left out on the Vita...
    #endif

    #ifdef NOLF2SRC_VITA
        ...added on the Vita (the original has nothing here)...
    #endif

    #if defined(NOLF2SRC_VITA)          the original was "#if X" / "#ifdef X"
        ...port...                      (or "#ifndef X"), rewritten as an
    #elif X                             #elif so the port's branch comes first
        ...original...
    [#else ... ] #endif

The #elif form cannot be undone to the exact original directive, so those
lines are reported as "rewritten directive" for a person to read, not as
failures.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

IF_VITA = re.compile(r"\s*#\s*(ifdef\s+NOLF2SRC_VITA|if\s+defined\s*\(\s*NOLF2SRC_VITA\s*\))\s*(//.*)?$")
IFNDEF_VITA = re.compile(r"\s*#\s*(ifndef\s+NOLF2SRC_VITA|if\s+!\s*defined\s*\(\s*NOLF2SRC_VITA\s*\))\s*(//.*)?$")
IF_ANY = re.compile(r"\s*#\s*if")
ELIF = re.compile(r"\s*#\s*elif\b(.*)$")
ELSE = re.compile(r"\s*#\s*else\b")
ENDIF = re.compile(r"\s*#\s*endif\b")


def git(*args):
    return subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True,
                          check=True).stdout


def strip_vita(lines):
    """Return (original lines, notes)."""
    out, notes = [], []
    i = 0
    while i < len(lines):
        l = lines[i]
        m_if, m_ifn = IF_VITA.match(l), IFNDEF_VITA.match(l)
        if not (m_if or m_ifn):
            out.append(l)
            i += 1
            continue
        # Walk the block at depth 1, splitting it at its own #elif/#else.
        depth, j = 1, i + 1
        parts, cur, seps = [], [], []
        while j < len(lines):
            s = lines[j]
            if IF_ANY.match(s):
                depth += 1
            elif ENDIF.match(s):
                depth -= 1
                if depth == 0:
                    break
            elif depth == 1 and (ELSE.match(s) or ELIF.match(s)):
                parts.append(cur)
                seps.append(s)
                cur = []
                j += 1
                continue
            cur.append(s)
            j += 1
        parts.append(cur)
        if j >= len(lines):
            raise ValueError(f"line {i + 1}: unterminated NOLF2SRC_VITA block")
        if m_ifn:
            # #ifndef NOLF2SRC_VITA: original inside, nothing for the Vita.
            if seps:
                raise ValueError(f"line {i + 1}: #ifndef NOLF2SRC_VITA with #else")
            out.extend(strip_vita(parts[0])[0])
        elif seps and ELIF.match(seps[0]):
            # Rewritten directive: the original was "#if <cond>" + the rest.
            cond = ELIF.match(seps[0]).group(1).strip()
            notes.append(f"line {i + 1}: rewritten directive, original condition: {cond}")
            out.append(("#if " + cond).rstrip())
            rest = parts[1:]
            out.extend(strip_vita(rest[0])[0])
            for sep, part in zip(seps[1:], rest[1:]):
                out.append(sep)
                out.extend(strip_vita(part)[0])
            out.append(lines[j])
        elif len(parts) == 1:
            # #ifdef NOLF2SRC_VITA ... #endif with no #else: an addition, the
            # original has nothing here.
            pass
        else:
            if len(parts) != 2:
                raise ValueError(f"line {i + 1}: NOLF2SRC_VITA block with more than one #else")
            out.extend(strip_vita(parts[1])[0])
        i = j + 1
    return out, notes


def main():
    base = git("log", "-1", "--format=%H", "--", "src/UPSTREAM").decode().strip()
    changed = git("diff", "--name-only", base, "--", "src").decode().split()
    changed += git("ls-files", "--others", "--exclude-standard", "--", "src").decode().split()
    bad = 0
    for path in sorted(set(changed)):
        try:
            orig = git("show", f"{base}:{path}").decode("latin-1")
        except subprocess.CalledProcessError:
            print(f"NEW   {path}: not in the upstream import")
            bad += 1
            continue
        cur = open(os.path.join(ROOT, path), "rb").read().decode("latin-1")
        nl = "\r\n" if "\r\n" in orig else "\n"
        try:
            got, notes = strip_vita(cur.split(nl))
        except ValueError as e:
            print(f"BAD   {path}: {e}")
            bad += 1
            continue
        want = orig.split(nl)
        if got == want:
            print(f"ok    {path}")
            continue
        # A rewritten directive differs from the original only on its line.
        diffs = [k for k in range(max(len(got), len(want)))
                 if k >= len(got) or k >= len(want) or got[k] != want[k]]
        if notes and len(got) == len(want) and all(got[k].startswith("#if ") for k in diffs):
            for k in diffs:
                print(f"read  {path}:{k + 1}: was {want[k]!r}, now #if-first form")
            continue
        k = diffs[0]
        print(f"DIFF  {path}:{k + 1}: original {want[k] if k < len(want) else '<eof>'!r}, "
              f"stripped {got[k] if k < len(got) else '<eof>'!r}")
        bad += 1
    print(f"{len(set(changed))} files, {bad} problems")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
