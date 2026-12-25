"""One script of the whole story, from tools/play's chapters: c01s01 to the credits.

    python3 -I tools/play_all.py OUT.txt [FIRST]

FIRST is the chapter or level to begin at (c01s01_exit when missing). A chapter ends on
the next one's first level, and god and poltergeist are switches each chapter
expects off: that level's section is written once, and the switches are put
back before the chapter's own first use. God is given again every 10 s.
"""
import os
import re
import sys

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "play")
ORDER = "c01s01_exit c01s02 c02s01 c02s02 c03 c04 c05 c06 c07 c08 c09 c12 c13 c14 c15".split()
CHEAT = re.compile(r"([\d.]+)\s+\S+\s+con cheat (god|poltergeist)\s*$")


def sections(name):
    out = []
    for line in open(os.path.join(HERE, name + ".txt")):
        line = line.split("#")[0].rstrip()
        if line.startswith("@"):
            out.append([line, []])
        elif line and out:      # the lines before the first section only ask for the state
            out[-1][1].append(line)
    return out


def refresh(result):
    """God by the script's own "con god" (on, whatever it was) from its first use, again and again:
    a scene takes it away, and the game's cheat is a switch that a level's end can leave half done."""
    god = False
    for head, lines in result:
        times = [float(m[1]) for m in map(CHEAT.match, lines) if m and m[2] == "god"]
        lines[:] = [l for l in lines if not (CHEAT.match(l) and CHEAT.match(l)[2] == "god")]
        if times or god:
            god = True
            lines += ["%.1f 0 con god" % t for t in sorted(times + [6, 14] + list(range(20, 600, 10)))]


def main():
    first = sys.argv[2] if len(sys.argv) > 2 else ORDER[0]
    level = None
    if first not in ORDER:      # a level: the first chapter that has it
        level = "@level " + first
        first = next(n for n in ORDER if any(s[0] == level for s in sections(n)))
    result = []
    on = {"god": False, "poltergeist": False}
    for name in ORDER[ORDER.index(first):]:
        part = sections(name)
        if result and result[-1][0].startswith("@level") and result[-1][0] == part[0][0]:
            result.pop()
        for cheat in on:
            if on[cheat]:
                times = [float(m[1]) for _, lines in part[:1] for m in map(CHEAT.match, lines) if m and m[2] == cheat]
                part[0][1].insert(0, "%.1f 0 con cheat %s" % (min(times) - 0.3 if times else 8.0, cheat))
                on[cheat] = False
        for _, lines in part:
            for m in filter(None, map(CHEAT.match, lines)):
                on[m[2]] = not on[m[2]]
        result += part
    if level:
        cut = next(i for i, s in enumerate(result) if s[0] == level)
        for cheat in on:        # the switches stand where the sections before left them
            if sum(1 for s in result[:cut] for m in map(CHEAT.match, s[1]) if m and m[2] == cheat) % 2:
                result[cut][1].insert(0, "7.0 0 con cheat " + cheat)
        result = result[cut:]
    refresh(result)
    with open(sys.argv[1], "w") as f:
        f.write("0 36000 state\n")
        for head, lines in result:
            f.write("\n".join([head] + lines) + "\n")
    print("%d sections, %d lines" % (len(result), sum(len(s[1]) for s in result)))


main()
