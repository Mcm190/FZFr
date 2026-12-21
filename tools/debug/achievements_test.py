"""Run synthetic race/save checks over a real RL_SESSION Unix socket. No game files or account required."""

import json
import os
import socket
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/build"))
import build  # noqa: E402


def run(tmp, *args):
    with socket.socket(socket.AF_UNIX) as server:
        name = str(tmp / ("pipe" + "".join(args)))
        server.bind(name)
        server.listen()
        server.settimeout(5)
        subprocess.run([tmp / "test", *args], cwd=tmp, env={**os.environ, "RL_SESSION": name}, check=True, timeout=10)
        with server.accept()[0] as conn, conn.makefile() as stream:
            lines = [json.loads(line) for line in stream]
    assert lines[0]["t"] == "hello" and lines[0]["game"] == "fzfr"
    assert lines[1]["t"] == "save_loaded"
    return [x for x in lines if x["t"] == "event"]


def test(tmp):
    sdk = ROOT / "runtime/third_party/recomp_achievements"
    (tmp / "achievement_events.inc").write_text(build.achievement_events())
    includes = [tmp, sdk, sdk / "cjson", "runtime", "runtime/cpu", "runtime/core/base", "runtime/core/boot", "runtime/core/hacks"]
    subprocess.run(["clang", "-Wall", "-Wextra", "-Werror", *(f"-I{i}" for i in includes), "tools/debug/achievements_test.c",
                    "runtime/core/boot/achievement_save.c", sdk / "rl_achievements.c", sdk / "cjson/cJSON.c",
                    "-o", tmp / "test", "-lpthread", "-lm"], cwd=ROOT, check=True)
    events = json.loads((ROOT / "tools/build/achievements.json").read_text())["achievements"]
    assert len({e["id"] for e in events}) == len(events) == 101
    assert all(e["points"] in (5, 10, 25, 50) for e in events)
    assert all(not x.get("earlier") for x in run(tmp))
    profile = tmp / "achievements.json"
    initial = json.loads(profile.read_text())
    initial["unlocked"]["unknown"] = "2020-01-01T00:00:00Z"
    profile.write_text(json.dumps(initial))
    cups = [{"name": c, "bestRank": 1} for c in ("Mercium", "Indigon", "Argium", "Iridigon", "Carbium")]
    cars = [{"carNum": a, "carNumFusion": b, "bought": 1} for a in range(15) for b in range(-1, 15) if a != b]
    save = dict(version=1, coins=100000, leagues=[{"cupSaveInfo": cups}] * 3, vehicleSaveInfo=cars,
                songsBought=[{"index": i} for i in range(37)])
    for i, filename in enumerate("02 01 03 04 06 05 07 08 09 10 12 11 13 14 15".split()):
        cups[i // 3].setdefault("trackSaveInfo", []).append({"filename": filename, "heroResult": {"bestRank": 1}})
    (tmp / "live").mkdir()
    (tmp / "live/save.bin").write_bytes(b"sSavedata\0" + json.dumps(save).encode() + b"\0")
    got = run(tmp, "finish")
    assert len(got) == 101 and got[-1]["name"] == "fusion_legend"
    assert {x["name"] for x in got} == {e["event"] for e in events}
    assert {x["name"] for x in got if x.get("earlier")} == set(initial["unlocked"]) - {"unknown"}
    restored = json.loads(profile.read_text())
    assert initial["unlocked"].items() <= restored["unlocked"].items()
    profile.unlink()
    (tmp / "live/save.bin").rename(tmp / "save.bin")
    imported = run(tmp, "import")
    assert imported and all(x.get("earlier") for x in imported)
    assert "first_win" not in {x["name"] for x in imported}
    print("101 achievement events verified, including prior progress and Legend ordering")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        test(Path(directory))
