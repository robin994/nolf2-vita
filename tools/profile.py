#!/usr/bin/env python3
"""Turns runs of the counting build into vita/profile/ (-DNOLF2_PROFILE=use).

usage: profile.py BUILD profile.bin...

BUILD is the build directory of the eboot that wrote them, configured with
-DNOLF2_PROFILE=generate (vita/platform/profile_dump.c). vita/profile/ is
replaced. A source changed since then keeps the counts of its functions that
did not change; the others are built as without a profile.
"""
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(os.environ.get("VITASDK", "/usr/local/vitasdk"), "bin/arm-vita-eabi-gcov-tool")


def counts(build):
    for d, _, names in os.walk(build):
        for n in names:
            if n.endswith(".gcda"):
                yield os.path.join(d, n)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    build = os.path.realpath(sys.argv[1])
    for p in list(counts(build)):
        os.remove(p)
    for run in sys.argv[2:]:
        # The names in the file are those the build gave: next to the objects
        subprocess.run([TOOL, "merge-stream", run], check=True)
    files = list(counts(build))
    if not files:
        sys.exit("no counts for %s: is it the build that ran?" % build)
    out = os.path.join(ROOT, "vita/profile")
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    for p in files:
        # -fprofile-prefix-path's names: from the build directory, / as #
        shutil.copyfile(p, os.path.join(out, os.path.relpath(p, build).replace("/", "#")))
    print("%d files, %d KB" % (len(files), sum(os.path.getsize(p) for p in files) >> 10))


if __name__ == "__main__":
    main()
