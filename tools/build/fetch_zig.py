"""Pre-fetch the setup compilers on Linux runners using Zig's community mirrors and dist.py's hashes."""

import argparse
import subprocess
from pathlib import Path

from dist import DL, PINS, sha256

# https://ziglang.org/download/community-mirrors.txt
MIRRORS = ("https://pkg.hexops.org/zig", "https://zig.linus.dev/zig", "https://zig.squirl.dev")


def fetch_zig(target: str) -> None:
    upstream, digest = PINS[target]["zig"]
    name = Path(upstream).name
    archive = DL / name
    if archive.is_file() and sha256(archive) == digest:
        print(f"Verified cached {name}")
        return
    DL.mkdir(parents=True, exist_ok=True)
    part = archive.with_name(name + ".part")
    for url in [*(f"{base}/{name}" for base in MIRRORS), upstream]:
        print(f"Downloading {url}", flush=True)
        # A responding server can still take 10+ minutes for one archive. Move on if throughput stalls.
        result = subprocess.run(["curl", "-fsSL", "--proto", "=https", "--connect-timeout", "10",
                                 "--max-time", "120", "--speed-limit", "300000", "--speed-time", "15",
                                 "-o", str(part), url])
        if result.returncode == 0 and sha256(part) == digest:
            part.replace(archive)
            return
        print(f"Download or checksum failed for {url}", flush=True)
        part.unlink(missing_ok=True)
    raise SystemExit(f"No verified download of {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=("linux", "windows"))
    args = parser.parse_args()
    fetch_zig("linux")  # Windows setup also needs the host compiler to build its C runtime.
    if args.target == "windows":
        fetch_zig("windows")
