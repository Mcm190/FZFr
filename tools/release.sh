#!/usr/bin/env bash
# Offline x86-64 builds. See tools/README.md for toolchain requirements.
set -euo pipefail
export LC_ALL=C TZ=UTC
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-1704067200}
root=$(cd "$(dirname "$0")/.." && pwd)
zig=$(realpath "$(command -v "${ZIG:-zig}")")
zigdir=$(dirname "$zig")
zstd=$(realpath "${ZSTD_SRC:?Set ZSTD_SRC to the zstd source tree}")
appimagetool=$(realpath "${APPIMAGETOOL:?Set APPIMAGETOOL to the x86_64 appimagetool AppImage}")
if [[ -n "${FZFR_HOST:-}" ]]; then
    host=$(realpath "$FZFR_HOST")
    [[ -f "$host" && -x "$host" ]] || { echo "Invalid FZFR_HOST" >&2; exit 1; }
fi
out="$root/dist"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

# Only compile the decoder needed to read the archive. Using the same Zig
# distribution for all objects avoids dependencies on host C/C++ libraries.
build() {
    local system=$1 target=$2 prefix="$work/$1/deps"
    mkdir -p "$prefix"/{include,lib}
    cp "$zstd"/lib/{zstd.h,zstd_errors.h} "$prefix/include/"
    (
        cd "$prefix/lib"
        printf '%s\0' "$zstd"/lib/{common,decompress}/*.c |
            xargs -0 -n 1 -P 4 "$zig" cc -target "$target" -O2 -g0 \
                -DZSTD_DISABLE_ASM -DZSTD_LEGACY_SUPPORT=0 -c
        "$zig" ar rcs libzstd.a ./*.o*
    )
    cmake -S "$root" -B "$work/$system" -G Ninja \
        -DCMAKE_SYSTEM_NAME="$system" -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
        -DCMAKE_CXX_COMPILER="$zig;c++;-target;$target" \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O2 -g0 -DNDEBUG" \
        -DCMAKE_EXE_LINKER_FLAGS=-s -DCMAKE_PREFIX_PATH="$prefix"
    cmake --build "$work/$system" --target fzfr
}

build Linux x86_64-linux-musl
build Windows x86_64-windows-gnu
objdump -f Windows/fzfr.exe | grep -F 'file format pei-x86-64'
objdump -p Windows/fzfr.exe | grep 'DLL Name'
mkdir AppDir
install -m755 Linux/fzfr AppDir/AppRun
if [[ -n "${FZFR_HOST:-}" ]]; then install -m755 "$host" AppDir/fzfr-host; fi
cat >AppDir/fzfr.desktop <<'DESKTOP'
[Desktop Entry]
Name=FZFr
Type=Application
Exec=fzfr %f
Terminal=true
Icon=fzfr
Categories=Development;
DESKTOP
cp "$root/tools/fzfr.svg" AppDir/
{
    if [[ -f "$root/vendor/xbyak/COPYRIGHT" ]]; then
        echo "===== Xbyak ====="
        cat "$root/vendor/xbyak/COPYRIGHT"
    fi
    echo "===== zstd ====="
    cat "$zstd/LICENSE"
    for license in "$zigdir/LICENSE" \
        "$zigdir"/lib/{libcxx,libcxxabi,libunwind}/LICENSE.TXT \
        "$zigdir"/lib/libc/{musl/COPYRIGHT,mingw/COPYING}; do
        echo "===== Zig/${license#"$zigdir"/} ====="
        cat "$license"
        echo
    done
    "$appimagetool" --appimage-version 2>&1
    "$appimagetool" --appimage-help 2>&1 | sed -n '/^License:/,$p'
} >AppDir/THIRD_PARTY_NOTICES.txt

# Reuse the type-2 runtime from the chosen packaging tool for an offline build.
head -c "$("$appimagetool" --appimage-offset)" "$appimagetool" >runtime
find AppDir -exec touch -d "@$SOURCE_DATE_EPOCH" {} +
image=FZFr-x86_64.AppImage
if [[ -n "${FZFR_HOST:-}" ]]; then image=FZFr-with-host-x86_64.AppImage; fi
ARCH=x86_64 "$appimagetool" --appimage-extract-and-run --no-appstream \
    --runtime-file "$work/runtime" --mksquashfs-opt=-no-xattrs AppDir "$image"
./"$image" --appimage-extract-and-run --self-test
mkdir -p "$out"
install -m755 "$image" "$out/"
install -m755 Windows/fzfr.exe "$out/FZFr-x86_64.exe"
install -m644 AppDir/THIRD_PARTY_NOTICES.txt "$out/"
cd "$out"
checksums=SHA256SUMS
if [[ -n "${FZFR_HOST:-}" ]]; then checksums=SHA256SUMS-with-host; fi
sha256sum "$image" FZFr-x86_64.exe THIRD_PARTY_NOTICES.txt >"$checksums"
cat "$checksums"
