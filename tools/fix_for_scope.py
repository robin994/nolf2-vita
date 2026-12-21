#!/usr/bin/env python3
"""VC6 for-scope: a variable declared in a for-init lived until the end of
the enclosing block, and the code uses it after the loop. Standard C++
ends it with the loop ("'i' was not declared in this scope").

For each such error in a census log (tools/census.py --all-errors --log),
find the for statement that declared the name, earlier in the same block,
and hoist the declaration in front of it, in a NOLF2SRC_VITA block
(tools/vitablock.py):

    for (int i = 0; i < n; i++)       ->     int i;
                                             for (i = 0; i < n; i++)

That is exactly VC6's scope: from the for statement to the end of the
enclosing block. A for statement that is the body of a braceless
if/else/while/for is not hoisted (the declaration would leave the body);
those, and errors with no matching for statement, are listed for a person.

    python3 -I tools/fix_for_scope.py LOG [--apply]

Without --apply it prints what it would do.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src")

ERR = re.compile(r"^(?P<file>[^:]+):(?P<line>\d+):\d+: error: '(?P<name>\w+)' was not declared in this scope")


def find_for(lines, err_line, name):
    """Index (0-based) and match of the for line that declares name, in the
    block of the use or in one enclosing it (VC6's scope: from the for to the
    end of its enclosing block); None if there is none before a function
    boundary. A for inside a block closed before the use is not in scope and
    is skipped."""
    decl = re.compile(r"\bfor\s*\(\s*(?:const\s+)?(?P<type>[A-Za-z_][\w:<>\s\*]*?)\s*\b" + name + r"\s*=")
    depth = 0  # blocks entered backwards (closed before the use) and not left yet
    for k in range(err_line - 1, max(-1, err_line - 600), -1):
        l = re.sub(r"//.*", "", lines[k])
        if k == err_line - 1:
            l = l[:0]  # the use's own line: its braces do not count
        # Count this line's braces right to left first: a for whose body
        # opens on its own line has that brace after the declaration.
        m = decl.search(l)
        tail = l[m.end():] if m else l
        for ch in reversed(tail):
            if ch == "}":
                depth += 1
            elif ch == "{":
                depth = max(0, depth - 1)
        if m and depth == 0 and m.group("type").strip() not in ("", "return"):
            return k, m
        if m:
            for ch in reversed(l[:m.end()]):
                if ch == "}":
                    depth += 1
                elif ch == "{":
                    depth = max(0, depth - 1)
        if depth == 0 and re.match(r"^[A-Za-z_][\w:<>,\s\*&~]*\([^;]*\)\s*(const)?\s*$", lines[k]):
            nxt = lines[k + 1].strip() if k + 1 < len(lines) else ""
            if nxt.startswith("{"):
                return None  # function header: the use's function starts here
    return None


def braceless_body(lines, k):
    """True if the for at line k is the body of a braceless control statement."""
    for j in range(k - 1, -1, -1):
        p = re.sub(r"//.*", "", lines[j]).strip()
        if not p or p.startswith("#"):
            continue
        return bool(re.search(r"(\belse|\)\s*)$", p)) and not p.endswith(";") and \
            bool(re.match(r"(if|else|while|for)\b|\}\s*else\b", p))
    return False


def main():
    log = sys.argv[1]
    apply = "--apply" in sys.argv
    todo = {}  # (file, for_line) -> (name, type)
    manual = []
    seen = set()
    for raw in open(log):
        m = ERR.match(raw.strip())
        if not m:
            continue
        f, ln, name = m.group("file"), int(m.group("line")), m.group("name")
        if f.startswith("/") or (f, ln, name) in seen:
            continue
        seen.add((f, ln, name))
        path = os.path.join(SRC, f)
        if not os.path.exists(path):
            continue
        lines = open(path, encoding="latin-1").read().replace("\r\n", "\n").split("\n")
        hit = find_for(lines, ln, name)
        if not hit:
            manual.append(f"{f}:{ln}: '{name}': no for statement found")
            continue
        k, mm = hit
        init = lines[k][mm.end():].split(";")[0]
        if re.search(r",\s*[A-Za-z_]\w*\s*=", init):
            manual.append(f"{f}:{k + 1}: '{name}': the for declares more than one variable")
            continue
        if braceless_body(lines, k):
            manual.append(f"{f}:{k + 1}: '{name}': for is a braceless body")
            continue
        todo[(f, k + 1)] = (name, mm.group("type").strip())
    # Apply bottom-up per file so line numbers stay valid.
    for (f, ln) in sorted(todo, key=lambda x: (x[0], -x[1])):
        name, typ = todo[(f, ln)]
        print(f"hoist {f}:{ln}: {typ} {name}")
        if apply:
            r = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "vitablock.py"),
                                f, str(ln), "--why",
                                f"VC6 for-scope: {name} is used after the loop, so it is declared before it",
                                "--sub", r"\bfor(\s*)\(\s*(?:const\s+)?" + re.escape(typ) + r"\s*\b" + name + r"\s*=",
                                f"{typ} {name}; for\\1({name} ="], capture_output=True, text=True)
            if r.returncode:
                manual.append(f"{f}:{ln}: '{name}': vitablock refused: {(r.stdout + r.stderr).strip()}")
    for m in manual:
        print("MANUAL", m)


if __name__ == "__main__":
    main()
