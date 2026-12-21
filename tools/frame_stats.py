"""Work per frame out of the engine's frametime.log (FrameTimeLog 1 logs every
frame). Work is the frame less "limit" (the MaxFPS wait) and "other", which on
these runs holds the log's own writes to the card.

    python3 -I tools/frame_stats.py [LOG] [--skip SECONDS]
"""
import argparse
import re

ap = argparse.ArgumentParser()
ap.add_argument("log", nargs="?", default="build/vita/frametime.log")
ap.add_argument("--skip", type=float, default=0, help="seconds after the last loading frame (over 500 ms) to leave out")
a = ap.parse_args()
frames = []
for line in open(a.log, errors="replace"):
    m = re.match(r" *([\d.]+) +([\d.]+) ms:(.*)", line)
    if m:
        frames.append((float(m[1]), float(m[2]), {k: float(v) for k, v in re.findall(r"(\w+) (-?[\d.]+)", m[3])}))
last = max([i for i, f in enumerate(frames) if f[1] > 500], default=-1)
start = frames[last][0] + a.skip if last >= 0 else 0
run = [f for f in frames[last + 1:] if f[0] >= start]
work = sorted(sum(v for k, v in p.items() if k not in ("limit", "other")) for _, _, p in run)
if not work:
    raise SystemExit("no frames")
pc = lambda q: work[min(len(work) - 1, int(q * len(work)))]
print("%d frames over %.1f s; work ms: mean %.2f, p50 %.1f, p95 %.1f, p99 %.1f, max %.1f; over 16.7 ms: %d"
      % (len(work), run[-1][0] - run[0][0], sum(work) / len(work), pc(.5), pc(.95), pc(.99), work[-1],
         sum(w > 16.7 for w in work)))
for k in ("input", "net", "server", "game", "objects", "sound"):
    v = sorted(p[k] for _, _, p in run)
    print("  %-8s mean %.2f  p99 %.1f  max %.1f" % (k, sum(v) / len(v), v[int(.99 * (len(v) - 1))], v[-1]))
