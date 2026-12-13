#!/usr/bin/env python3
"""Draws FZFr's icon by code: "FZF" in slanted bars on a dark rounded square with an orange trail, our own, nothing from
the game. The letters' numbers are the setup window's (runtime/ui/launcher/fzf_logo.h), read from that file.
tools/build/build.py --target windows calls it before the resource (runtime/platform/fzfr.rc names "fzfr.ico"), and
tools/build/release.py for the AppImage's. By the output's name: .ico with PNG images of 256, 48, 32 and 16 pixels; .png
one 256-pixel image; .svg the same drawing as vector shapes (the README's logo); .c the source of
app_icon_set(SDL_Window *), which gives the window a 128-pixel copy.

Usage: python tools/build/icon.py OUT.ico | OUT.png | OUT.svg | OUT.c
"""

import re
import struct
import sys
import zlib
from pathlib import Path

BG_TOP, BG_BOTTOM = (27, 32, 52), (9, 11, 20)
INK_TOP, INK_BOTTOM = (255, 255, 255), (206, 222, 246)
TRAIL = ((255, 122, 26), (255, 62, 72))  # the nearest copy behind the letters, then the furthest
RADIUS = 0.2
HEADER = Path(__file__).resolve().parents[2] / "runtime/ui/launcher/fzf_logo.h"


def letters() -> tuple[list[list[tuple[float, float]]], float]:
    """fzf_logo.h's quads, slanted and placed in a line of height 1, and the line's width."""
    text = HEADER.read_text(encoding="utf-8")
    num = {k: float(v) for k, v in re.findall(r"#define FZF_(W|T|GAP|SLANT) ([0-9.]+)f", text)}

    def value(expr: str) -> float:
        expr = re.sub(r"FZF_(\w+)", lambda m: repr(num[m[1]]), expr)
        return float(eval(re.sub(r"(?<=[0-9.])f\b", "", expr), {"__builtins__": {}}))  # our own header's arithmetic

    quads = []
    for at, xs, ys in re.findall(r"\{(\d), \{([^}]*)\}, \{([^}]*)\}\}", text):
        x, y = [value(e) for e in xs.split(",")], [value(e) for e in ys.split(",")]
        left = int(at) * (num["W"] + num["GAP"])
        quads.append([(left + a + num["SLANT"] * (1 - b), b) for a, b in zip(x, y)])
    return quads, 3 * num["W"] + 2 * num["GAP"] + num["SLANT"]


QUADS, WIDTH = letters()
SCALE = 0.74 / WIDTH
LEFT, TOP = (1 - 0.74) / 2 + 0.03, (1 - SCALE) / 2
STEP = 0.055  # how far back each trail copy is


def placed(back: float) -> list[list[tuple[float, float]]]:
    return [[(LEFT + x * SCALE - back, TOP + y * SCALE) for x, y in q] for q in QUADS]


LAYERS = [(placed(STEP * 2), TRAIL[1], 0.55), (placed(STEP), TRAIL[0], 0.95), (placed(0), None, 1.0)]


def inside(quad: list[tuple[float, float]], x: float, y: float) -> bool:
    if not (quad[0][1] <= y <= quad[2][1]):  # every quad's first two corners are its top, the others its bottom
        return False
    side = [
        (bx - ax) * (y - ay) - (by - ay) * (x - ax) for (ax, ay), (bx, by) in zip(quad, quad[1:] + quad[:1])
    ]  # fmt: skip
    return all(s >= 0 for s in side) or all(s <= 0 for s in side)


def mix(a: tuple[int, ...], b: tuple[int, ...], t: float) -> tuple[int, ...]:
    return tuple(int(p + (q - p) * t) for p, q in zip(a, b))


def coverage(x: float, y: float) -> tuple[int, int, int, int]:
    """Colour at (x, y) in a unit square, (0, 0) top left; alpha 0 outside the rounded square."""
    cx, cy = min(max(x, RADIUS), 1 - RADIUS), min(max(y, RADIUS), 1 - RADIUS)
    if (x - cx) ** 2 + (y - cy) ** 2 > RADIUS * RADIUS:
        return (0, 0, 0, 0)
    c = mix(BG_TOP, BG_BOTTOM, y)
    if not TOP <= y <= TOP + SCALE:
        return (*c, 255)
    for quads, colour, alpha in LAYERS:
        if any(inside(q, x, y) for q in quads):
            c = mix(c, colour or mix(INK_TOP, INK_BOTTOM, (y - TOP) / SCALE), alpha)
    return (*c, 255)


def render(size: int, ss: int = 4) -> bytes:
    """RGBA rows, each pixel the mean of ss x ss samples (antialiasing)."""
    rows = bytearray()
    for py in range(size):
        rows.append(0)   # PNG filter: none
        for px in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    c = coverage((px + (sx + 0.5) / ss) / size, (py + (sy + 0.5) / ss) / size)
                    a = c[3]
                    acc[0] += c[0] * a
                    acc[1] += c[1] * a
                    acc[2] += c[2] * a
                    acc[3] += a
            a = acc[3]
            rows += bytes([acc[0] // a, acc[1] // a, acc[2] // a, a // (ss * ss)] if a else [0, 0, 0, 0])
    return bytes(rows)


def png(size: int) -> bytes:
    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    head = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)   # 8-bit RGBA
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(render(size), 9)) + chunk(b"IEND", b"")


def svg() -> str:
    """The icon as SVG in a 256-unit square."""
    s = 256

    def rgb(c: tuple[int, ...]) -> str:
        return "#%02x%02x%02x" % c

    out = [
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {s} {s}" width="{s}" height="{s}">',
        f'<defs><linearGradient id="bg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{rgb(BG_TOP)}"/>'
        f'<stop offset="1" stop-color="{rgb(BG_BOTTOM)}"/></linearGradient></defs>',
        f'<rect width="{s}" height="{s}" rx="{RADIUS * s:.1f}" fill="url(#bg)"/>',
    ]
    for quads, colour, alpha in LAYERS:
        d = " ".join("M" + " L".join(f"{x * s:.1f},{y * s:.1f}" for x, y in q) + " Z" for q in quads)
        out.append(f'<path d="{d}" fill="{rgb(colour or INK_TOP)}" opacity="{alpha}"/>')
    return "\n".join([*out, "</svg>", ""])


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    if sys.argv[1].endswith(".svg"):
        Path(sys.argv[1]).write_text(svg())
        return
    if sys.argv[1].endswith(".png"):
        Path(sys.argv[1]).write_bytes(png(256))
        return
    if sys.argv[1].endswith(".c"):
        n = 128
        rows = render(n)
        px = b"".join(rows[y * (n * 4 + 1) + 1 : (y + 1) * (n * 4 + 1)] for y in range(n))   # without the filter bytes
        body = ",".join(str(b) for b in px)
        Path(sys.argv[1]).parent.mkdir(parents=True, exist_ok=True)
        Path(sys.argv[1]).write_text(
            "// Drawn by tools/build/icon.py: the window's icon, RGBA rows. Generated, never committed.\n"
            "#include <SDL3/SDL.h>\n"
            f"static const unsigned char px[{len(px)}] = {{{body}}};\n"
            "void app_icon_set(SDL_Window *w) {\n"
            f"    SDL_Surface *s = SDL_CreateSurfaceFrom({n}, {n}, SDL_PIXELFORMAT_RGBA32, (void *)px, {n * 4});\n"
            "    if (s) SDL_SetWindowIcon(w, s), SDL_DestroySurface(s);   // SDL keeps a copy\n"
            "}\n"
        )
        return
    sizes = (256, 48, 32, 16)
    images = [png(s) for s in sizes]
    out = struct.pack("<HHH", 0, 1, len(images))
    off = 6 + 16 * len(images)
    for s, data in zip(sizes, images):
        out += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(data), off)
        off += len(data)
    Path(sys.argv[1]).parent.mkdir(parents=True, exist_ok=True)
    Path(sys.argv[1]).write_bytes(out + b"".join(images))


if __name__ == "__main__":
    main()
