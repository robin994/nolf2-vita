#!/usr/bin/env python3
"""Makes vita/platform/render/d3d8/d3d8_known.inc, the shaders each level is
known to ask for, from one or more shaders.txt that the game wrote (each line:
level, then the state as d3d8_gl.cpp's Describe puts it).

  python3 -I tools/shaders.py shaders.txt ...      what the file has is kept
"""
import os, re, sys

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../vita/platform/render/d3d8/d3d8_known.inc")
levels = {}		# name: {"hash blend": state}


def add(level, state):
	levels.setdefault(level, {}).setdefault(" ".join(state.split()[:2]), state)


if os.path.exists(OUT):
	text = open(OUT).read()
	known = re.findall(r'^\t"([0-9a-f ]+)",$', text, re.M)
	for name, places in re.findall(r'^\t\{ "([^"]+)", "([0-9 ]*)" \},$', text, re.M):
		for n in places.split():
			add(name, known[int(n)])
for path in sys.argv[1:]:
	for line in open(path):
		level, _, state = line.strip().partition(" ")
		if re.fullmatch(r"[0-9a-f ]{40,}", state):
			add(level, state)

states = {k: s for l in levels.values() for k, s in l.items()}
order = sorted(states)
place = {k: i for i, k in enumerate(order)}
with open(OUT, "w") as f:
	f.write("// Made by tools/shaders.py from the shaders.txt of runs of the levels\n\n")
	f.write("const char* const k_aKnown[] = {\n" + "".join('\t"%s",\n' % states[k] for k in order) + "\tNULL\n};\n\n")
	f.write("const KnownLevel k_aKnownLevels[] = {\n")
	for name in sorted(levels):
		f.write('\t{ "%s", "%s" },\n' % (name, " ".join(str(place[k]) for k in sorted(levels[name]))))
	f.write('\t{ "", "" }\n};\n')
print("%d states, %d levels, at most %d in one" % (len(order), len(levels), max(map(len, levels.values()), default=0)))
