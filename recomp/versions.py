"""The game versions this port knows, keyed by the build id of exefs/main.

Why: an update of the game is a different executable with other addresses, so everything tied to one build (the patch
sites, the RomFS size the setup checks, the number the runtime switches its fixed addresses on) is chosen here, from the
dump itself, in one place.

Usage: from versions import detect; v = detect(exefs)  ->  Version, or ValueError for a build not listed.
       uv run recomp/versions.py [EXEFS]   prints the version of a dump.
       uv run recomp/versions.py --gen-dir EXEFS   prints the generated-C dir for the dump.
       uv run recomp/versions.py --patches EXEFS   prints the patch table for the dump.
"""

import argparse
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@dataclass(frozen=True)
class Version:
    name: str  # game version shown in setup
    number: int  # stable internal RtGame.version key shared with already generated code
    main_build_id: str  # first 8 bytes of the NSO build id of exefs/main, hex
    romfs_files: int  # files of its RomFS, counted on a dump
    patches: Path  # recomp/patches-*.txt for this executable


VERSIONS = (
    Version("1.4", 1000, "e76e60ef4fe21dec", 3_355, ROOT / "recomp/patches-fastfusion.txt"),
)


def build_id_of(head: bytes, where: str = "exefs/main") -> str:
    """The build id of exefs/main from its first 0x48 bytes (a folder's file or a .nup package's entry)."""
    if head[:4] != b"NSO0":
        raise ValueError(f"{where} is not an NSO: decrypted exefs needed")
    return head[0x40:0x48].hex()


def main_build_id(exefs: Path) -> str:
    return build_id_of((Path(exefs) / "main").read_bytes()[:0x48], str(Path(exefs) / "main"))


def detect(exefs: Path) -> Version:
    return detect_id(main_build_id(exefs))


def detect_id(got: str) -> Version:
    for v in VERSIONS:
        if v.main_build_id == got:
            return v
    names = ", ".join(v.name for v in VERSIONS)
    raise ValueError(f"exefs/main is not a known version of FAST Fusion ({names}; build id {got})")


def modules(exefs: Path) -> list[str]:
    """The game modules present in the ExeFS, in load order (recomp/layout.py ORDER)."""
    sys.path.insert(0, str(ROOT / "recomp"))
    from layout import ORDER

    return [m for m in ORDER if (Path(exefs) / m).is_file()]


def gen_dir_for(v: Version) -> Path:
    """The generated-C dir for a version (1.4 uses build/generated, a later one would add its number)."""
    return ROOT / "build/generated" if v.number == 1000 else ROOT / f"build/generated-{v.number}"


def default_gen(exefs: Path) -> Path:
    """The generated-C dir for the dump in exefs (from its build id)."""
    return gen_dir_for(detect(exefs))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description="Name the game version of a dump.")
    ap.add_argument("exefs", nargs="?", type=Path, default=Path("game/exefs"))
    ap.add_argument("--gen-dir", action="store_true", help="print only the generated-C dir for the dump")
    ap.add_argument("--patches", action="store_true", help="print only the patch table for the dump")
    ap.add_argument("--number", action="store_true", help="print only the RtGame.version number for the dump")
    args = ap.parse_args()
    v = detect(args.exefs)
    if args.gen_dir:
        print(gen_dir_for(v))
    elif args.patches:
        print(v.patches)
    elif args.number:
        print(v.number)
    else:
        print(f"FAST Fusion {v.name} (runtime key {v.number}), modules {', '.join(modules(args.exefs))}, patches {v.patches.name}")
