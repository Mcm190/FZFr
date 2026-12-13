# i18n/syllables

The game and the menu draw one glyph per character and shape nothing, so a script whose letters join and reorder
within a syllable is written with one private-use character per syllable. Each file lists the syllables our texts in
that language use and their code points; `tools/i18n/devanagari.py` reads it when building.
The fonts that draw them are `runtime/ui/fonts/NotoSansDevanagari-Syllables-*.ttf`. The build stops on a syllable that is
missing here.

| File | Contents |
|---|---|
| `hi.tsv` | Hindi (Devanagari): `syllable<TAB>code point`, U+F100 onwards |
