# i18n/ui

The texts of the in-game menu (F1), the setup window and the performance overlay, as gettext files.
The game's own texts are not here.

| File | Contents |
|---|---|
| `fzfr.pot` | The English: each entry's `msgctxt` is its id in `runtime/gfx/nvn/host/ui_text.h`, its `msgid` the English text |
| `ja.po`, `fr.po`, `de.po`, `it.po`, `es.po`, `nl.po`, `pt.po`, `pt-BR.po`, `ru.po`, `zh-Hans.po`, `zh-Hant.po`, `ko.po` | The translations |
| `es-419.po`, `ca.po`, `gl.po`, `eu.po`, `pl.po`, `tr.po`, `uk.po`, `th.po`, `vi.po`, `id.po`, `ar.po`, `hi.po` | More translations. `ar` is written in reading order and the build joins its letters (`tools/i18n/arabic.py`); `hi` is plain Devanagari (`tools/i18n/devanagari.py`) |

The translations started in mkw-recomp. Corrections by native speakers are welcome.

`tools/build/build.py` compiles them into the runtime (`tools/i18n/catalog.py`). An empty or fuzzy entry shows the
English. To fix a translation, edit its `msgstr` (Poedit or any text editor) and open a pull request; keep every
`%s`, `%d`, `%.1f`... in the same order. A new or changed English text goes into
`fzfr.pot` and then `uv run tools/i18n/catalog.py update`.
