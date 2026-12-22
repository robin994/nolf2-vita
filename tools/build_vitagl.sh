#!/bin/sh
# Builds the port's own vitaGL, at a pinned commit and with known options,
# into build/vitagl: the SDK's installed copy may be any version, and its
# shader cache directory is shared with other titles.
#   tools/build_vitagl.sh [local clone to fetch from]
set -e
COMMIT=0346b5fb3c2dbaef4cc8ab55073a4bf8dbdd2c9c
# HAVE_UNFLIPPED_FBOS: a render target is stored top row first, as Direct3D's.
# No speed hack: BUFFERS_ and TEXTURES_SPEEDHACK drop the in-flight checks.
OPTIONS="HAVE_SHADER_CACHE=1 HAVE_UNFLIPPED_FBOS=1 NO_SPLASHSCREEN=1 LOG_ERRORS=${VGL_LOG:-0}"
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIR="$ROOT/build/vitagl"
[ -d "$DIR/.git" ] || git clone -q "${1:-https://github.com/Rinnegatamante/vitaGL}" "$DIR"
cd "$DIR"
git checkout -q "$COMMIT"
if [ "$(cat options.txt 2>/dev/null)" != "$COMMIT $OPTIONS" ]; then
  make clean >/dev/null
fi
# vglSetShaderAssociationPath wants a newer vitaShaRK than the SDK's; the port
# never calls it
make -j6 CC="arm-vita-eabi-gcc '-Dshark_set_shader_association_path(p)=((void)(p))'" $OPTIONS >build.log 2>&1 || { tail -30 build.log; exit 1; }
echo "$COMMIT $OPTIONS" >options.txt
ls -la libvitaGL.a
