# Libs/Localization

It's History, a game by Apoth/TP.

Engine-free C++17 library of the Localization studio (LOC). It follows the sim
core's rules (no exceptions, no RTTI, no third-party code, deterministic,
integer math only). The binding rules are in the LOC contract, which is to be written up in
`Docs/Studios/localization.md`.

| Header (`Public/ItsHistoryLocalization/`) | What it does |
|---|---|
| `Plural.h` | CLDR cardinal and ordinal categories for en de fr es it pt-BR pt-PT nl sv da nb fi pl ru uk cs tr ja ko zh-Hans zh-Hant ar. Culture tags are matched case-insensitively and fall back by removing subtags. An unknown tag uses the en rules. |
| `Format.h` | `format()`, `validate()` and `argNames()` for the UE `FText::Format` subset: `{name}`, backtick escapes, `\|plural`, `\|ordinal`, `\|gender`, quoted forms and nested args. |
| `Pseudo.h` | `pseudoLocalize()`. It must give the same output as the Python tool (`Data/Localization/pseudo_vectors.json`). |
| `Measure.h` | `visibleLength()` and `fits()` for overflow checks against MaxChars. |
| `StringTable.h` | Reads and writes the string-table CSV (`Key,SourceString,Comment,MaxChars`). |
| `Translation.h` | `checkTranslation()` and `checkTranslationTable()`: a translated row or table against English (args, required plural/ordinal forms from `requiredCategories()` in `Plural.h`, gender forms, selectors the English does not use, the credit, MaxChars, glossary, untranslated and stale rows). Layout in `Data/Localization/Translations/README.md`. |
| `Glossary.h` | `readGlossaryJson()` and `checkGlossary()` for `Data/Localization/glossary.json`: `doNotTranslate` terms must stay verbatim (error), `properNoun` terms should (warning). JSON is read by the small private reader `Private/MiniJson.h`. |

## Build and test

    cmake -S Libs/Localization -B /tmp/loc-build -DCMAKE_BUILD_TYPE=Release
    cmake --build /tmp/loc-build -j
    ctest --test-dir /tmp/loc-build --output-on-failure

The tests check the pseudo map and every `cases` entry in
`Data/Localization/pseudo_vectors.json`. A case looks like
`{"input": ..., "expected": ...}`, and `source` or `pattern` are accepted in
place of `input`. The tests also check every CSV in
`Data/Localization/StringTables/`: it must read cleanly, every SourceString must
validate, and writing it back must give the same bytes.

CLI (`its_history_loc_cli`):

    format '{n}|plural(one=a cat,other={n} cats)' n=3 --culture en
    pseudo 'Hello {first}'
    validate Data/Localization/StringTables/*.csv
    check-translations Data/Localization/StringTables Data/Localization/Translations [--glossary Data/Localization/glossary.json]

## Pseudo-localization details (shared with Tools/Localization)

- Only ASCII letters in visible text are mapped. Everything else is copied
  byte for byte: digits, punctuation, non-ASCII text, escapes such as `` `{ ``,
  `{args}`, `|plural(`, keys such as `one=`, quotes, commas and the closing `)`.
- Form texts inside plural, ordinal and gender blocks are pseudo-localized
  recursively. Whitespace around unquoted forms stays as written.
- `Apoth/TP` (exact, case-sensitive) is copied verbatim but counts toward L.
- L is the number of code points of decoded visible text. An escape counts as
  one character, args count as 0, and a plural, ordinal or gender block counts
  as its longest form. Padding is `(4L+9)/10` tildes for L <= 20 and
  `(3L+9)/10` above 20. The empty string gives `[]`.

## Behaviour notes and differences from UE

- Forms are chosen by the culture's CLDR category. `zero=` only applies where 0
  maps to Zero (ar), not in English. If a category has no form, `other` is used.
  A gender block without a neuter form uses the masculine form, but
  `validate()` rejects it because our data must have the neuter form.
- A backtick escapes the next character when it is one of ``{ } | ` "``.
  Before any other character the backtick is kept as text.
- Whitespace around keys and unquoted form values is trimmed.
- Integers are printed as plain digits with no digit grouping. UE groups digits
  by culture (en "1,000").
- The `many` rules for millions in fr, es, it and pt come from current CLDR.
  UE's bundled ICU may be older and use `other` for those counts.
- A stray `}` and an unknown `|modifier(` are errors here. An unescaped `|` is
  a warning from `validate()`.
