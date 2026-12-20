#!/bin/sh
# Copy the source code of a nolf2src checkout into src/, at the commit it is on.
#
#   tools/import_upstream.sh /path/to/nolf2src
#
# Only text sources are taken (no game data, no binaries, no art). The
# Windows-only programs (launcher, autorun, dedicated-server GUI) and STLport
# are left out: the Vita build uses GCC's libstdc++. src/ is replaced as a
# whole, so run it on a clean tree and look at `git diff --stat` afterwards:
# our changes live in `#ifdef NOLF2SRC_VITA` blocks and must survive a re-import
# by being re-applied (git stash / rebase of the port commits on top).
set -eu
up=${1:?path to a nolf2src checkout}
here=$(cd "$(dirname "$0")/.." && pwd)
rev=$(git -C "$up" rev-parse HEAD)
git -C "$up" diff --quiet HEAD || { echo "upstream checkout has local changes" >&2; exit 1; }

rm -rf "$here/src"
mkdir -p "$here/src"
cd "$up"
git ls-files -z src | tr '\0' '\n' \
  | grep -iE '\.(h|hpp|c|cpp|inl|def|rc|rc2|dsp|dsw|txt|y|l|in|gmake|but)$|/makefile$|/bison\.(simple|hairy)$' \
  | grep -vE '^src/Game/(Launcher|Autorun|AutoRun2|ServerApp)/|^src/libs/STLPort-4.0/' \
  | while IFS= read -r f; do
      mkdir -p "$here/$(dirname "$f")"
      cp -p "$f" "$here/$f"
    done
cp docs/LICENSE_NOTES.md "$here/src/LICENSE_NOTES.md"

# The mechanical changes made on import, each giving the same program on
# MSVC and GCC: (1) #include paths written with backslashes
# ("..\zlib\zconf.h") get forward slashes; (2) token pastes that form no
# token (`kGoal_##label##,`) lose the `##` (tools/fix_token_paste.py).
# Nothing else is touched outside NOLF2SRC_VITA blocks.
grep -rlE '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"][^">]*\\' "$here/src" \
  | while IFS= read -r f; do
      perl -pi -e 's{^(\s*#\s*include\s*[<"])([^">]*)}{my ($a,$b)=($1,$2); $b =~ tr{\\}{/}; $a.$b}e' "$f"
    done

python3 -I "$here/tools/fix_token_paste.py" "$here/src"

cat > "$here/src/UPSTREAM" <<EOF
repository https://github.com/nolffan/nolf2src
commit $rev
date $(git log -1 --format=%cI)
imported-by tools/import_upstream.sh
EOF
echo "imported $(find "$here/src" -type f | wc -l | tr -d ' ') files at $rev"
