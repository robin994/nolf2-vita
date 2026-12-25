"""One script of the whole story, from tools/play's chapters: c01s01 to the credits.

    python3 -I tools/play_all.py OUT.txt [FIRST]

FIRST is the chapter or level to begin at (c01s01_exit when missing). A chapter ends on
the next one's first level: that level's section is written once.
"""
import os
import re
import sys

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "play")
ORDER = "c01s01_exit c01s02 c02s01 c02s02 c03 c04 c05 c06 c07 c08 c09 c12 c13 c14 c15".split()
CHEAT = re.compile(r"([\d.]+)\s+\S+\s+con cheat (god|poltergeist)\s*$")

AGAIN = [6, 14] + list(range(20, 600, 30))


def sections(name):
    out = []
    for line in open(os.path.join(HERE, name + ".txt")):
        line = line.split("#")[0].rstrip()
        if line.startswith("@"):
            out.append([line, []])
        elif line and out:      # the lines before the first section only ask for the state
            out[-1][1].append(line)
    return out


def aids(part):
    """A chapter's switches, off at its start, as the script's own "con god" and "con ghost 1 or 0":
    that state, whatever it was, again every 30 s. A scene takes god away, and a switch lost or
    doubled stays on the wrong side for the whole story. God stays on from its first use."""
    god = ghost = False
    for head, lines in part:
        found = sorted((float(m[1]), m[2]) for m in map(CHEAT.match, lines) if m)
        lines[:] = [l for l in lines if not CHEAT.match(l)]
        gods = [t for t, cheat in found if cheat == "god"]
        if gods or god:
            god = True
            lines += ["%.1f 0 con god" % t for t in gods + AGAIN]
        turns = [(0, ghost)]            # the state from each time on
        for t, cheat in found:
            if cheat == "poltergeist":
                ghost = not ghost
                turns.append((t, ghost))
        lines += ["%.1f 0 con ghost %d" % (t, [on for at, on in turns if at <= t][-1])
            for t in [t for t, _ in turns[1:]] + AGAIN]


def patient(part):
    """A section that ends pressing cross waits for a scene or a loading, longer on the Vita: it goes on."""
    for head, lines in part:
        last = max(lines, key=lambda l: float(l.split()[0]), default="")
        if last.endswith(" cross"):
            lines += ["%.1f .2 cross" % t for t in range(int(float(last.split()[0])) + 10, 900, 10)]


def main():
    first = sys.argv[2] if len(sys.argv) > 2 else ORDER[0]
    level = None
    if first not in ORDER:      # a level: the first chapter that has it
        level = "@level " + first
        first = next(n for n in ORDER if any(s[0] == level for s in sections(n)))
    result = []
    for name in ORDER[ORDER.index(first):]:
        part = sections(name)
        patient(part)
        aids(part)
        if result and result[-1][0].startswith("@level") and result[-1][0] == part[0][0]:
            result.pop()
        result += part
    if level:
        result = result[next(i for i, s in enumerate(result) if s[0] == level):]
    with open(sys.argv[1], "w") as f:
        f.write("0 36000 state\n")
        for head, lines in result:
            f.write("\n".join([head] + lines) + "\n")
    count = sum(len(s[1]) for s in result)
    print("%d sections, %d lines" % (len(result), count))
    if count >= 8192:
        sys.exit("more lines than vita_padscript.h reads (8192)")


main()
