"""Verify both setup packages, write their checksums and print the GitHub release notes."""

import hashlib
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/release"


def main() -> None:
    version = tomllib.loads((ROOT / "pyproject.toml").read_text())["project"]["version"]
    changelog = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
    section = changelog.partition(f"\n## {version}\n")[2].partition("\n## ")[0].strip()
    if not section:
        raise SystemExit(f"No changelog entry for {version}")

    windows = f"FZFr-Setup-{version}-windows.exe"
    linux = f"FZFr-Setup-{version}-x86_64.AppImage"
    with (OUT / windows).open("rb") as f:
        if f.read(2) != b"MZ" or f.seek(-8, 2) <= 0 or f.read() != b"FZFRPACK":
            raise SystemExit("Missing Windows setup executable or packed payload")
    with (OUT / linux).open("rb") as f:
        header = f.read(11)
        if header[:4] != b"\x7fELF" or header[8:] != b"AI\x02":
            raise SystemExit("Missing type 2 AppImage header")

    checksums = ""
    for name in (windows, linux):
        with (OUT / name).open("rb") as f:
            checksums += f"{hashlib.file_digest(f, 'sha256').hexdigest()}  {name}\n"
    (OUT / "SHA256SUMS.txt").write_text(checksums, encoding="utf-8")
    print(f"""## What's new in FZFr {version}

{section}

### Install or update

- **Windows 10/11** — Run `{windows}`.
- **Linux x86-64** — Run `chmod +x {linux}`, then open the AppImage.

Select your own dump of **FAST Fusion 1.4** and click **Build**. If you're updating, back up
`profile/` and choose your existing FZFr folder. Run the new setup to rebuild the game code.

### SHA-256 checksums

```text
{checksums}```

Built on [mkw-recomp](https://github.com/adriadam10/mkw-recomp) by Adrià.
See [CREDITS.md](https://github.com/Mcm190/FZFr/blob/v{version}/CREDITS.md) for acknowledgements and licenses.""")


if __name__ == "__main__":
    main()
