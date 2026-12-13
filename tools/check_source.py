#!/usr/bin/env python3
"""Audit the staged project, including files explicitly added with git add -f."""
from pathlib import PurePosixPath
import subprocess

def git(*args):
    return subprocess.check_output(["git", *args])

errors = []
roots = {"src", "recomp", "runtime", "tests", "tools", "vendor", "ui", ".github"}
suffixes = {".cpp", ".hpp", ".h", ".inc", ".py", ".sh", ".txt", ".md",
            ".svg", ".yml", ".cmake", ".ps1"}
special = {"CMakeLists.txt", "LICENSE", "README.md", "CONTRIBUTING.md",
           "VERIFICATION.md", ".gitignore", "vendor/xbyak/COPYRIGHT"}
for line in git("ls-files", "-s", "-z").split(b"\0"):
    if not line:
        continue
    meta, name = line.decode().split("\t", 1)
    mode, oid, stage = meta.split()
    path = PurePosixPath(name)
    if stage != "0" or mode not in {"100644", "100755"}:
        errors.append(name)
        continue
    if name not in special and (path.parts[0] not in roots or path.suffix not in suffixes):
        errors.append(name)
        continue
    data = git("cat-file", "blob", oid)
    if len(data) > 600000 or b"\0" in data or data[:4] in (b"NUP\1", b"NSO0", b"PFS0", b"\x7fELF"):
        errors.append(name)
    try:
        data.decode("utf-8")
    except UnicodeDecodeError:
        errors.append(name)
if errors:
    raise SystemExit("Review or unstage " + ", ".join(errors))
print("Staged source check passed")
