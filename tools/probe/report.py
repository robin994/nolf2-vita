import csv
import math
import sys

with open(sys.argv[1], newline="") as stream:
    rows = list(csv.DictReader(stream))
if not rows:
    sys.exit("No samples after warmup")
submit = [int(r["submit_us"]) for r in rows]
swap = [int(r["swap_us"]) for r in rows]
total = [a + b for a, b in zip(submit, swap)]
print("frames", len(rows), "complete", len(rows) == 3600,
      "core3", int(rows[0]["affinity"]) == 0x80000)
print("loop_hz", round(1e6 * len(rows) / sum(total), 3),
      "intervals_over_one_vblank", sum(int(r["vblanks"]) > 1 for r in rows))
for name, series in (("submit", submit), ("swap", swap), ("total", total)):
    series.sort()
    print(name, "us p50 p95 p99 max",
          *(series[math.ceil(p * len(series) / 100) - 1] for p in (50, 95, 99, 100)))
