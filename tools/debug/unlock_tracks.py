"""Seed a new FZFr test profile from a FAST Fusion 1.4 save, unlocking all cups and leagues."""

import argparse
import json
from pathlib import Path


def seed(source: Path, destination: Path) -> None:
    uid = (source / "account.uid").read_bytes()
    saves = list((source / "save").glob("*/save.bin"))
    if len(uid) != 16 or len(saves) != 1:
        raise ValueError("Expected a single-player profile with one save.bin")
    raw = saves[0].read_bytes()
    header = b"sSavedata\0"
    if not raw.startswith(header) or not raw.endswith(b"\0"):
        raise ValueError("Unknown save format")
    data = json.loads(raw[len(header):-1])
    leagues = data["leagues"]
    if data["version"] != 1 or len(leagues) != 3:
        raise ValueError("Expected FAST Fusion 1.4 save data")
    for league in leagues:
        cups = league["cupSaveInfo"]
        if len(cups) != 5 or any(len(c["trackSaveInfo"]) != 3 for c in cups):
            raise ValueError("Unexpected cup layout")
        for entry in [league, *cups]:
            entry["unlocked"] = 1
    # Keep the game's serialization, including float precision and line breaks.
    result = raw.replace(b'"unlocked":0', b'"unlocked":1')
    if json.loads(result[len(header):-1]) != data:
        raise ValueError("Unexpected unlock fields")
    destination.mkdir(parents=True, exist_ok=False)
    save = destination / saves[0].relative_to(source)
    save.parent.mkdir(parents=True)
    (destination / "account.uid").write_bytes(uid)
    save.write_bytes(result)
    print(f"Created {destination} with 3 leagues, 5 cups and 15 tracks available")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path, nargs="?", default=Path("build/profile-debug"))
    args = parser.parse_args()
    seed(args.source, args.destination)
