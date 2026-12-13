# Contributing

Bug reports, fixes and translations are welcome.

**Never put anything from the game in this repository, an issue or a pull request.** That means no dumps, no `exefs` or
`romfs` files, no built games, no translated game code or shaders, no console keys or firmware, and no links to any of
them. Work with your own, legally dumped copy.

Before you commit, run:

```sh
python3 tools/check_source.py
```

It looks at the staged files and stops on anything that looks like game content or a binary. Look through your change
yourself too, and check logs for personal paths before you share them.

- [docs/building.md](docs/building.md) explains how to build and where things are.
- Translations are in `i18n/ui/*.po` and can be edited with any text editor or Poedit.
