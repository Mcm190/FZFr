#!/usr/bin/env python3
"""Exercise the loader using a local NUP. No game fixtures are stored."""
from pathlib import Path
from tempfile import TemporaryDirectory
import argparse
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("compiler", type=Path)
parser.add_argument("game", type=Path)
args = parser.parse_args()
compiler = args.compiler.resolve()
game = args.game.resolve()

def run(*cmd, error=None):
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if error is None:
        if result.returncode:
            raise RuntimeError(result.stdout)
    elif result.returncode != 1 or error not in result.stdout:
        raise RuntimeError(f"Expected {error!r}, got {result.stdout!r}")
    return result.stdout

with TemporaryDirectory() as folder:
    dest = Path(folder) / "game with spaces.exe"
    bad = Path(folder) / "broken.nup"
    run(compiler, "--self-test")
    bad.write_bytes(b"short")
    run(compiler, bad, "-o", dest, error="short read")
    assert not dest.exists()
    with game.open("rb") as f:
        head = bytearray(f.read(128))
        head[24] ^= 1
        with bad.open("wb") as out:
            out.write(head)
            out.truncate(game.stat().st_size)
    run(compiler, bad, "-o", dest, error="TOC SHA-256 mismatch")
    print(run(compiler, game, "-o", dest), end="")
    run(compiler, game, "-o", dest, error="already exists")
    result = run(dest, "--verify")
    assert "Native rtld entry" in result
    run(dest, "--verify", bad, error="TOC SHA-256 mismatch")
    with dest.open("r+b") as f:
        f.seek(-56, 2)
        byte = f.read(1)[0]
        f.seek(-1, 1)
        f.write(bytes([byte ^ 1]))
    run(dest, "--verify", error="Native image SHA-256 mismatch")
    print("Integration checks passed")
