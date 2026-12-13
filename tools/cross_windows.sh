#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CXX:-g++}" -std=c++17 -O2 -DFF_WIN64 -I"$root/src" -I"$root/recomp" -I"$root/vendor" \
    "$root/tools/cross_windows.cpp" "$root/recomp/aot.cpp" "$root/src/"{image,nup}.cpp -lzstd -o "$out/cross"
"$out/cross" "${FZFR_WIN_HOST:-$root/dist/FZFr-x86_64.exe}" "$@"
