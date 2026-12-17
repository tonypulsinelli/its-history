# Data/Localization/Translations

*It's History*, a game by **Apoth/TP**. Owner: Localization studio (LOC).

Translated string tables, one folder per culture:

    Translations/<culture>/<Table>.csv      e.g. Translations/ru/Narrative_LifeEvents.csv

- `<culture>` is a canonical id from `ih::loc::supportedCultures()`: en de fr es it
  pt-BR pt-PT nl sv da nb fi pl ru uk cs tr ja ko zh-Hans zh-Hant ar.
- `<Table>.csv` has the same name and the same columns as the English table in
  `../StringTables/` (`Key,SourceString,Comment,MaxChars`, same CSV rules).
  `SourceString` holds the **translated** text. Rows are paired with English by `Key`.
- A missing row is untranslated (counted, not an error). A row whose key is no
  longer in English is stale (warning).
- The credit "Apoth/TP" stays verbatim. Args (`{first}`, `{n}`...) must be the
  same set as in English. Every `|plural`/`|ordinal` block needs a form for each
  category the culture uses (ru: one, few, many, other; ar: zero, one, two, few,
  many, other; ja: other; ...) and every `|gender` block all 3 forms.

Check (ctest runs this):

    its_history_loc_cli check-translations Data/Localization/StringTables Data/Localization/Translations \
        --glossary Data/Localization/glossary.json

Also checked: length against the English MaxChars (error over, warning over 90%) and the
glossary (`doNotTranslate` verbatim, error; `properNoun` kept, warning). Read `../STYLE.md` first.

No translations are committed yet. Never commit machine-made placeholder
translations: an untranslated row should be missing, not copied from English.
