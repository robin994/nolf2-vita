#!/usr/bin/env python3
"""Makes vita/platform/render/d3d8/d3d8_known.inc, the shaders each level is
known to ask for, from one or more shaders.txt that the game wrote (each line:
level, then the state as d3d8_gl.cpp's Describe puts it).

  python3 -I tools/shaders.py shaders.txt ...      what the file has is kept

A folder among the arguments is a shader_cache that vitaGL filled, on the Vita
or on Vita3K, which runs the same compiler: its files are gathered in
d3d8_ready.bin, which goes into the program, so that they need no compiling.
What that file has is kept too; the same shader compiled otherwise is an error.
"""
import os, re, struct, sys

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
for path in filter(os.path.isfile, sys.argv[1:]):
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

READY = os.path.join(os.path.dirname(OUT), "d3d8_ready.bin")
ready = {}		# hash of the text: the compiled file


def add_ready(h, data):
	if ready.setdefault(h, data) != data:
		raise SystemExit("%016X: two different compiled files" % h)


if os.path.exists(READY):
	old = open(READY, "rb").read()
	for i in range(struct.unpack_from("<I", old)[0]):
		h, at, n = struct.unpack_from("<QII", old, 16 + 16 * i)
		add_ready(h, old[at:at + n])
for path in filter(os.path.isdir, sys.argv[1:]):
	for folder, _, names in os.walk(path):
		for name in names:
			m = re.fullmatch(r"([0-9A-F]{16})\.gxp", name)
			data = open(os.path.join(folder, name), "rb").read()
			gxp = data.find(b"GXP\0")
			if m and gxp >= 0 and 0 <= len(data) - gxp - struct.unpack_from("<I", data, gxp + 8)[0] < 4:	# not one cut short
				add_ready(int(m[1], 16), data)
at = 16 + 16 * len(ready)
table, files = b"", b""
for h in sorted(ready):
	table += struct.pack("<QII", h, at + len(files), len(ready[h]))
	files += ready[h] + bytes(-len(ready[h]) % 16)
open(READY, "wb").write(struct.pack("<4I", len(ready), 0, 0, 0) + table + files)
print("%d shaders compiled beforehand, %d KB" % (len(ready), (at + len(files)) >> 10))
