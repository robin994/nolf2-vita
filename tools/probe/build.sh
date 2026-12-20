#!/bin/sh
set -eu
cd "$(dirname "$0")"
case ${1:-release} in
  profile) mode=ON ;;
  release) mode=OFF ;;
  *) exit 2 ;;
esac
out=build/${1:-release}
cmake -S . -B "$out" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" -DPROFILE="$mode"
cmake --build "$out"
cd "$out"
unzip -t *.vpk
unzip -p *.vpk eboot.bin | cmp - eboot.bin
if [ "$mode" = ON ]; then
  arm-vita-eabi-readelf -SW probe | grep .debug_info
  arm-vita-eabi-readelf -SW probe | grep -E '\.(debug|eh)_frame '
fi
shasum -a 256 probe eboot.bin *.vpk > SHA256SUMS
