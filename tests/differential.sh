#!/usr/bin/env bash
# Requires a matching Lichii source tree and local Linux build.
# LICHII=/path/to/Lichii tests/differential.sh ["/path/to/game.nup" [0]]
# With no NUP, check synthetic cases. With a NUP, use 4096 evenly spaced
# blocks per module by default. Set the last argument to 0 to check all.
set -eu
: "${LICHII:?Set LICHII to the absolute path to your Lichii checkout}"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
root=$(cd "$(dirname "$0")/.." && pwd)
flags=()
if [[ ${FF_WIN64:-0} == 1 ]]; then flags+=(-DFF_WIN64); fi
"${CXX:-g++}" "${flags[@]}" -std=c++20 -O2 -DNDEBUG -I"$root/src" -I"$root/recomp" -I"$root/vendor" \
    -I"$LICHII/src/dynarmic/src" "$root/tests/differential.cpp" "$root/recomp/aot.cpp" \
    "$root/src/nup.cpp" "$LICHII/build/src/dynarmic/src/dynarmic/libdynarmic.a" \
    "$LICHII/build/src/common/libcommon.a" -lzstd -lssl -lcrypto -lz -lfmt -pthread -o "$out/differential"
"$out/differential" "$@"
