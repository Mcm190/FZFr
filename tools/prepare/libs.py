"""Optional third-party libraries (DLSS, FSR 3.1, RenHDrum) fetched from their official sources when the player turns
their option on, each checked against the size and sha256 pinned in libs.tsv and put beside the program.

Why: players had to find these files and copy them by hand, and kept asking how (Discord, #788, #803). None of them is
in our package: NVIDIA's DLSS licence forbids distributing its files on their own, so each player's launcher downloads
them from NVIDIA's, AMD's or RenHDrum's own release. A file already there is kept, whatever its version: a player may
have put a newer DLSS there on purpose.

Output: one event per line on stdout, as update.py's:
  missing  "need <feature> <file> <bytes>" for each absent file, then "done"
  fetch    "progress <done> <total>" (bytes of all the files fetched), "ready <file>" each, then "done"
  any      "error <command> <message>"
Exit codes: 0 done, 1 failed.

Usage: python -I libs.py missing --features dlss,fsr3 --dir DIR [--os linux|windows]
       python -I libs.py fetch --features dlss,fsr3 --dir DIR [--os linux|windows]
Features: dlss, dlssg, fsr3, fsr3fg, renhdrum (the rows of libs.tsv for that system; none is not an error).
"""

import argparse
import csv
import hashlib
import http.client
import os
import platform
import ssl
import sys
import time
import urllib.request
from contextlib import suppress
from pathlib import Path
from typing import NamedTuple

FETCH_TIMEOUT = 60
TABLE = Path(__file__).resolve().with_name("libs.tsv")


def emit(*parts: object) -> None:
    print(" ".join(str(p) for p in parts), flush=True)


def ssl_context() -> ssl.SSLContext:
    ctx = ssl.create_default_context()
    if not os.environ.get("SSL_CERT_FILE") and not ctx.cert_store_stats().get("x509_ca"):
        for pat in ("lib*/python3*/site-packages/pip/_vendor/certifi/cacert.pem",
                    "Lib/site-packages/pip/_vendor/certifi/cacert.pem"):  # fmt: skip
            for pem in Path(sys.prefix).glob(pat):
                return ssl.create_default_context(cafile=str(pem))
    return ctx


class Lib(NamedTuple):
    feature: str
    os: str
    file: str
    size: int
    sha256: str
    url: str


def table() -> list[Lib]:
    with TABLE.open(encoding="utf-8", newline="") as f:
        return [
            Lib(r["feature"], r["os"], r["file"], int(r["bytes"]), r["sha256"], r["url"])
            for r in csv.DictReader(f, delimiter="\t")
        ]


def wanted(features: str, os_name: str) -> list[Lib]:
    names = {x for x in features.split(",") if x}
    known = {lib.feature for lib in table()}
    if unknown := names - known:
        raise ValueError(f"unknown feature {', '.join(sorted(unknown))} (known: {', '.join(sorted(known))})")
    return [lib for lib in table() if lib.feature in names and lib.os == os_name]


def absent(args: argparse.Namespace) -> list[Lib]:
    return [lib for lib in wanted(args.features, args.os) if not (args.dir / lib.file).is_file()]


def missing(args: argparse.Namespace) -> None:
    for lib in absent(args):
        emit("need", lib.feature, lib.file, lib.size)
    emit("done")


def download(lib: Lib, dest: Path, done: int, total: int, retries: int = 3, quiet: bool = False) -> int:
    """lib into dest through a .part file renamed only once its size and sha256 match; returns done + its bytes."""
    part = dest / (lib.file + ".part")
    step = max(1, total // 200)
    req = urllib.request.Request(lib.url, headers={"User-Agent": "fzfr-launcher"})
    for attempt in range(retries):
        h, got = hashlib.sha256(), 0
        try:
            with urllib.request.urlopen(req, timeout=FETCH_TIMEOUT, context=ssl_context()) as r, part.open("wb") as f:
                while chunk := r.read(1 << 20):
                    f.write(chunk)
                    h.update(chunk)
                    if not quiet and (done + got) // step != (done + got + len(chunk)) // step:
                        emit("progress", done + got + len(chunk), total)
                    got += len(chunk)
                    if got > lib.size:
                        break
            break
        except (OSError, http.client.HTTPException):
            with suppress(OSError):
                part.unlink(missing_ok=True)
            if attempt + 1 == retries:
                raise
            time.sleep(1)
    if got != lib.size or h.hexdigest() != lib.sha256:
        part.unlink()
        raise ValueError(f"{lib.file} came damaged ({got} of {lib.size} bytes or another sha256): try again")
    part.replace(dest / lib.file)
    if not quiet:
        emit("ready", lib.file)
    return done + got


def ensure(features: str, dest: Path, os_name: str | None = None, quiet: bool = False) -> list[str]:
    """Download any missing pinned libraries for features into dest; returns the filenames fetched."""
    libs = [lib for lib in wanted(features, os_name or this_os()) if not (dest / lib.file).is_file()]
    if not libs:
        return []
    dest.mkdir(parents=True, exist_ok=True)
    total, done, got = sum(lib.size for lib in libs), 0, []
    for lib in libs:
        done = download(lib, dest, done, total, quiet=quiet)
        got.append(lib.file)
    return got


def fetch(args: argparse.Namespace) -> None:
    ensure(args.features, args.dir, args.os)
    emit("done")


def this_os() -> str:
    return "windows" if platform.system() == "Windows" else "linux"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("missing", "fetch"):
        p = sub.add_parser(name)
        p.add_argument("--features", required=True)
        p.add_argument("--dir", type=Path, required=True)
        p.add_argument("--os", choices=("linux", "windows"), default=this_os())
    args = ap.parse_args()
    try:
        {"missing": missing, "fetch": fetch}[args.cmd](args)
    except (OSError, ValueError, http.client.HTTPException) as e:
        emit("error", args.cmd, str(e).replace("\n", " "))
        return 1
    return 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")  # the launcher reads events as UTF-8
    sys.exit(main())
