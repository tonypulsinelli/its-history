# Localization studio (LOC)

*It's History*, a game by **Apoth/TP**. The credit "Apoth/TP" is never translated.

Localization makes every player-facing string translatable: stable string ids, plural, gender and
name-safe templates, pseudo-localization, checks for hard-coded strings and text overflow, and the
Unreal gather pipeline. Narrative and UI own the English wording; Localization owns the ids and the
translations and files a card instead of editing source text (see `Docs/STUDIOS.md`).

## What lives where

| Path | What |
|---|---|
| `Libs/Localization/` | Engine-free C++17 (sim-core rules): `format()` in UE `FText::Format` syntax with `plural`, `ordinal` and `gender`; CLDR plural rules for 22 cultures; `pseudoLocalize()`; length measure; string-table CSV reader/writer; CLI `its_history_loc_cli`. Libs/UI may link it; `Sim/` never does (Sim emits ids and args). |
| `Tools/Localization/loc.py` | `extract`, `pseudo`, `budgets`, `lint-code`, `check`, `report` (stdlib Python). `check` runs in `local-ci.sh` through ctest. |
| `Game/Config/Localization/`, `Game/Scripts/ith_loc_*.py` | The Unreal localization target "Game" and one runner entry per pipeline step (LOC-06, Slice reviews). See `Docs/Studios/localization-unreal.md`. |
| `Data/Localization/StringTables/` | One Unreal string-table CSV per Narrative file (`ItsHistory.Narrative_<Stem>`). Generated; never edit by hand. |
| `Data/Localization/Pseudo/` | The same tables pseudo-localized (en-XA). Generated. |
| `Data/Localization/extract_rules.json` | Which Narrative JSON fields are player text and how each key is built. A new Narrative field fails `check` until it is classified here. |
| `Data/Localization/budgets.json` | MaxChars per key pattern (220 default, 110 achievement descriptions, 140 speech bubbles). |
| `Data/Localization/hardcoded_ignore.json` | C++ literals a player never sees (filter word lists, parse tokens, font names, developer errors), each group with its reason. The lint skips them. |
| `Data/Localization/*_baseline.json` | Ratchets: today's overflows (44) and hard-coded strings (437). Only new ones fail. Shrink them as studios fix their text. |
| `Data/Localization/pseudo_vectors.json` | The pseudo map plus test vectors both the C++ and Python implementations must match. |
| `Data/Localization/glossary.json` | Translator glossary (79 terms): the credit, the title, the town's names and the game's recurring concepts. See "Glossary". |
| `Data/Localization/STYLE.md` | Translator style guide: voice per text family, rating and suicide rules, pronouns, syntax, length, era. See "Style guide". |

## How to run

    python3 Tools/Localization/loc.py extract     # Data/Narrative -> StringTables (after any Narrative change)
    python3 Tools/Localization/loc.py pseudo      # StringTables -> Pseudo, and the test vectors
    python3 Tools/Localization/loc.py check       # what CI runs: CSV validity and pseudo agreement fail; drift only warns
    python3 Tools/Localization/loc.py check --strict  # LOC's own gate: drift, new overflow and new hard-coded strings fail too
    python3 Tools/Localization/loc.py report      # audit summary (tables, words, hazards)
    .github/local-ci.sh Libs/Localization Tools/Localization

Other studios' changes never fail `local-ci.sh` because of Localization: a Narrative text change, a new
hard-coded string or a new overflow prints `loc check WARNING` and passes. Localization runs `--strict`,
re-extracts and re-baselines in its own PRs, and files a card for each new hard-coded string.

`check` also reads `Sim/` for the rows the sim names (SIM-27): every `"fact.<id>"`, `"record.<id>"` and `"epitaph.<id>"` literal (wherever it sits) must be a
row of `Narrative_SimFallbacks` (built from `Data/Narrative/sim_fallbacks.json`, key = the id after
`Narrative_SimFallbacks/`), every literal `"Narrative_<Table>/<key>"` must be a row, a `"Narrative_<Table>/<prefix>" + id`
must match at least one row, and each `omenPool` id in `Config/defaults.json` needs its
`Narrative_RareEvents` row `almanacOmens.omens.<id>.almanac`. Record field names that life events test (`record.kind` and a few more) are listed in `SIM_ID_NOT_ROWS` in loc.py. A miss warns in other studios' runs and fails `--strict`.

## Glossary

`Data/Localization/glossary.json` (`its-history/localization/glossary@1`) lists every term a translator
must handle the same way everywhere, each with `id`, `term`, `kind`, `definition`, `note` and optional
`forms` (short forms such as "Lucky's" for "Lucky's Diner"):

- `doNotTranslate`: verbatim in every language ("Apoth/TP"). Checker **error** when missing.
- `properNoun`: Marrow Falls and every street, park, district and landmark of `Data/Narrative/town.json`;
  kept as is unless a culture's guide in STYLE.md says otherwise. Checker **warning** when missing.
- `translateConsistently`: the title (marketing decides per language; English by default), Almanac,
  Sign, Notebook, ink and pencil, Town Hall, the Falls, headstone, epitaph, the causal-loop and
  achievement names, the "Year" label... Reviewed by people, not by code.

Matching is whole-word and case-sensitive; a leading "The " is not matched (the article is translated).
`loc.py check` validates the schema (unique ids and terms, valid kinds, the credit entry) and that
`doNotTranslate` terms in English rows survive pseudo-localization. `its_history_loc_cli check-translations`
loads `<TranslationsDir>/../glossary.json` when present, or `--glossary <file>` (ctest passes it).
When Narrative adds a place or a recurring concept, LOC adds it here.

## Style guide

`Data/Localization/STYLE.md` is what a translator reads first: the voice of each text family (headstones,
records, the Courier, gossip, NPC lines, the Almanac's cryptic-but-fair Signs, the second-person
Notebook, achievements), rating M with intimacy off-screen, the suicide rule (never a method), a
natural they/them neuter form in every language, plural/ordinal/gender syntax with examples, args,
name order, the "Year N" era rule, MaxChars, and the credit. Per-culture decisions go in its
"Culture guides" table.

## Rules for every studio

- Player-facing text in Unreal: `LOCTEXT`/`NSLOCTEXT` or a string-table row, never `FText::FromString` on a literal.
  Names, addresses and other proper nouns are the only `FText::AsCultureInvariant` values.
- Never build a sentence by gluing English pieces. Write one template with named args.
- Never pick English grammar in code (plural "s", a/an, possessive 's, he/she, ordinal suffixes, AM/PM, "$").
  Use `|plural`, `|gender` (masculine, feminine, **neuter = they**, always all three), `|ordinal`, and
  `FText::AsNumber`/`AsCurrency`/`AsTime`.
- Pass a person's gender as an arg; pass neuter when it is unknown or must not be revealed. Write the whole
  phrase inside the gender block so verbs agree: `{g}|gender(he was,she was,they were)`.
- Never compare or parse displayed text in code; compare ids.
- Never store rendered text in saves when an id and args would do (see the audit, finding 1).
- Keep within MaxChars; every language gets roughly 30 to 40% more room than English.

## Contract

Localization owns ONLY: Libs/Localization/, Tools/Localization/, Data/Localization/, Docs/Studios/localization.md,
Game/Content/ItsHistory/Localization/. Localization never edits English source text owned by others (Data/Narrative, Libs/UI,
Game/Source/*, Sim/). The credit "Apoth/TP" is never translated, never pseudo-localized, always verbatim.

## String tables (Data/Localization/StringTables/*.csv)
- Unreal string-table CSV, UTF-8 (no BOM), LF, RFC 4180 quoting. Header exactly:
  Key,SourceString,Comment,MaxChars
  (UE imports extra columns as metadata; MaxChars may be empty.)
- One CSV per table. Table id (UE namespace) = "ItsHistory." + file stem, e.g. Narrative_LifeEvents.csv -> ItsHistory.Narrative_LifeEvents.
- Keys: ASCII [A-Za-z0-9_.-], stable across re-extraction: built from JSON ids/field names, never array positions
  unless the array is variants of one line (then ".v0", ".v1" ... is allowed, variant order is owned by Narrative).
- Rows sorted by key; output byte-identical on re-run (deterministic).

## Text format (UE FText::Format compatible subset, used in SourceString)
- Named args: {name}. Literal braces / pipes escaped with backtick: `{ `} `| ``.
- Plural:  {n}|plural(zero=...,one=...,two=...,few=...,many=...,other=...)   (other required)
- Ordinal: {n}|ordinal(one=st,two=nd,few=rd,other=th)
- Gender:  {g}|gender(masculine,feminine[,neuter])   neuter is the they/them form and is REQUIRED in our data.
  Form text may be quoted "..." when it contains , or ). Form text may contain nested {args}.
- Gender args are passed as values masculine/feminine/neuter; when a person's sex is unknown or not to be revealed, pass neuter.
- Narrative token mapping done by extraction (Narrative keeps its own tokens in Data/Narrative):
  {he_she} -> {subject_g}|gender(he,she,they)   {He_She} -> {subject_g}|gender(He,She,They)
  {him_her} -> {subject_g}|gender(him,her,them) {his_her} -> {subject_g}|gender(his,her,their) {His_Her} -> {subject_g}|gender(His,Her,Their)
  Every other {token} stays a named arg. [[slot]] markers become {slot_<name>} args. Names ({first},{other},{house},{place}...) are args, never translated.
- Pseudo-localization (deterministic, identical in C++ and Python; test vectors in Data/Localization/pseudo_vectors.json):
  1. Wrap in "[" ... "]".  2. Map ASCII letters outside args/format syntax to accented look-alikes using the table in
  pseudo_vectors.json "map" (only letters every UI font has; b m v x q B F M V X Q map to themselves). 3. Pad with "~" so length grows: for source visible length L (code points, args excluded),
  add ceil(L*0.4) if L<=20 else ceil(L*0.3) tildes before the closing "]". 4. Leave {args}, plural/gender/ordinal keywords
  and selectors (one=, other=, |plural( ...) untouched, but pseudo the form texts inside them. 5. "Apoth/TP" untouched.

## Translations (LOC-05a)
- Layout: Data/Localization/Translations/<culture>/<Table>.csv, <culture> a canonical id from supportedCultures()
  (en de fr es it pt-BR pt-PT nl sv da nb fi pl ru uk cs tr ja ko zh-Hans zh-Hant ar). Same name, header
  (Key,SourceString,Comment,MaxChars) and CSV rules as the English table; SourceString holds the TRANSLATED text.
  Rows pair by Key with Data/Localization/StringTables/<Table>.csv.
- Missing row = untranslated (counted, not an error). Key no longer in English = stale (warning).
- Checker: Libs/Localization Translation.h (checkTranslation / checkTranslationTable), run by ctest as
  `its_history_loc_cli check-translations Data/Localization/StringTables Data/Localization/Translations [--glossary <file>]`
  (prints per culture: tables, rows translated/total, errors, warnings; exit 1 on errors).
- Errors: target fails validate(); empty target for a non-empty source; argument sets differ; an arg is a count in
  one text and a gender in the other; a |plural or |ordinal block lacks a form for a category in
  requiredCategories(culture) (Plural.h; e.g. ru one/few/many/other, ar zero/one/two/few/many/other, ja other,
  fr one/many/other, en ordinal one/two/few/other); a |gender block without 3 forms; "Apoth/TP" in the source but not
  verbatim in the target.
- Errors also (LOC-05b): the translation's visible length (args as 8) over the English row's MaxChars; a
  glossary `doNotTranslate` term of the English missing from the translation.
- Warnings: target identical to the English (unless the row is only args/digits/punctuation); a plural form the
  culture never selects; stale rows; a file not in canonical CSV form; over 90% of MaxChars; an arg used as a
  plural/ordinal/gender selector in the translation but only as plain text in English (the game may pass it as
  text; LOC adds the selector to the English first); a glossary `properNoun` of the English missing.
- Never commit placeholder or machine-copied translations: leave a row out until it is translated.

## Font coverage (measured 16 Dec 2026)

French, German, Spanish, Italian, Portuguese and Polish are covered by all four UI fonts. Russian lacks only
Big Shoulders Display (titles). Greek is only in Inter. Japanese, Korean, Chinese and Arabic have no glyphs in
any of our fonts: they need Noto fallbacks (OFL 1.1), fetched like `SourceArt/UI/Fonts/fonts.json` rather
than committed (CJK files are about 16 MB a weight), and Arabic also needs right-to-left layout work.

## Audit, 16 Dec 2026: where English is produced in code

Legend: **CAT** = sentence built by concatenation. **GRAM** = English grammar in code. **FROZEN** = rendered
English stored in World/saves. **MATCH** = code that compares or parses English text.

## 1. The architectural answer: where rendered text gets frozen

**Every fact and record is stored as finished English and saved that way.** A language switch cannot re-render
anything the town has already written, and the UI parses some of that English back.

Evidence:
- `Sim/Public/ItsHistory/Model.h:171` `Record::text` and `:188` `Fact::text` are `std::string`, filled once by
  `World::addFact` / `World::addRecord` (`Sim/Public/ItsHistory/World.h:267`, `:277`).
- `Sim/Private/Save.cpp:170` `a.str(r.text)`, `:185` `a.str(f.text)`: saved verbatim (save `kVersion = 9`, `Save.cpp:19`).
- Also frozen in saves: `Person::causeOfDeath` (`Model.h:62`, `Save.cpp:66`, English literals from `Life.cpp:190-192,270`,
  e.g. "Heart failure", "Car accident", and "Killed by <name>" `Life.cpp:306`), `Person::epitaph` (`Model.h:100`,
  `Save.cpp:114`, rendered life-event text), `Building::name` (`Save.cpp:151`: "Town Hall" `Life.cpp:326`,
  "<n> Elm Street" `Life.cpp:331,344`, "<n> New Road" `Town.cpp:468`, workplace names from `Config.h:94-100`),
  `Soul::achievements` (English display names used as ids: "Old Soul" `Fate.cpp:302`, "Home Again" `Fate.cpp:117`).
- Nested freezing: the newspaper record copies fact texts into its body (`Legacy.cpp:462-463`
  `"THE TOWN COURIER, " + yearLabel + " in review:"` then `"\n- " + w.fact(f).text`); the Almanac record lists omen
  texts (`Fate.cpp:157-165`); the will record embeds clause text (`Legacy.cpp:162-164`).
- Text picks use `World::textRng` (`World.h:231-232`, saved `Save.cpp:320`), separate from `rng`.
  `hashWorld` does **not** hash any text (`World.cpp` ~line 300-320 hashes condition/destroyed, not `text`), so
  changing how text is stored does not change the State hash. Good: the fix below is hash-neutral.
- The UE side copies it out as plain strings: `IHSimSubsystem.cpp:947` `V.Text = ToSafe(W, R.text)`,
  `:1152,1160` verb labels `"Mention: {0}"` with `Fact.text`, `:106` `CauseText` = raw `causeOfDeath`.

**Minimum change (proposed card SIM-LOC-1, hash-neutral, save-compatible):**
1. Add a `TextRef` to `Fact` and `Record` (and `Person::causeOfDeath` / `epitaph` get ids): 
   `struct TextRef { std::string id; uint16_t variant = 0; std::vector<TextArg> args; };`
   `struct TextArg { std::string name; enum Kind : uint8_t { Person, Building, Day, Int, Key, Fact, Text } kind; int64_t n; std::string s; };`
   `id` is the string-table key the English came from (e.g. `ItsHistory.Narrative_Legacy:DeathRecord.body`), `variant`
   is the index `textRng` already picked, args are **ids, not names** (person 12, building 3, day 41230, fact 88), so the
   renderer resolves names, year labels and building names in the player's language at display time.
2. Keep `text` as today (English cache): the runner, tests, `Docs/sample-run-*.txt` and old saves keep working.
3. `Save.cpp`: write the refs, bump `kVersion` to 10; a v9 save loads with empty refs and the UI falls back to `text`.
4. Draw order unchanged: the sim already draws the variant from `textRng`; it only records the index. No `rng` draw.
5. Newspaper/Almanac/will records store `Fact`/`Key` args (list of fact ids, omen ids, clause ids) instead of
   concatenated bodies, so they re-render too.
6. Renderer: `Libs/Localization` (C++ formatter, LOC) renders a `TextRef` with the active culture's table;
   Libs/UI and `IHSimSubsystem` call it instead of reading `text`.
Phase 0 (zero sim change, partial): UI re-renders from `FactKind` + `actors` for the fixed-wording kinds
(Friendship, Feud, Bond, Breakup, Wedding, MovedOut, Building stage) the way `ContentSafety.cpp:49-54` already
does for Conception. Covers maybe half the feed; narrative-variant facts still need step 1.

---

## 2. Findings by area

### 2.1 Sim/ (owner: Sim)

~53 `addFact`/`addRecord` call sites (`grep -c`: Town 11, Simulation 8, Legacy 7, Social 7, Fate 6, Afterlife 4,
Life 4, Likeness 2, NarrativeEvents 2, World 2). Two paths:
(a) **narrative templates** via `NarrativeText.cpp` (`expandText`, `narrDeathRecord`, `narrBirthRecord`, ...), which LOC's
extraction already sees in Data/Narrative; (b) **built-in English fallbacks** when no template exists, all CAT:

| Where | Example | Problems |
|---|---|---|
| `Social.cpp:107,113,157,204,302,396,401` | `nameOf(a) + " and " + nameOf(b) + " became friends"`; `"Marriage of " + ... + ", " + yearLabel() + "."` | CAT, FROZEN |
| `Life.cpp:107-108,123,230-231,306,314` | `" was born to " + mother + " and " + father`; `"Killed by " + name` (also the cause of death) | CAT, FROZEN |
| `Town.cpp:100,105,109,171-172,180,244,255,300,452,477,596` | `names += " and " + p.fullName()` (list join), `"The " + family + " family moved to town"`, `b.name + " is now " + toString(after)` (enum name as English: "Shabby") | CAT, GRAM (list "and"), enum-as-text |
| `Legacy.cpp:59-61,101-111,162-164,188,298-303,317-322,462-463` | epitaphs "Beloved parent, missed by all"; will clauses `house + " to " + other + "."`; `"THE LAST WILL OF " + fullName`; `"HERE LIES " + name`; `dead.fullName() + " died " + "(" + cause + ") at " + age` | CAT, case-by-literal (all-caps headers), FROZEN |
| `Likeness.cpp:18-34,104-105,135` | `joinFeatures` (", " / " and "), `ancestorWord` builds "great-great-grandmother" by prefixing, `possessive(sex)` "her"/"his", `nameOf(past) + "'s " + features` | GRAM (possessive 's, he/she from `Person::sex`, list join, recursive compound), CAT |
| `NarrativeText.cpp:166-175` | `causePhrase`: lower-cases `causeOfDeath` with `std::tolower` to fit mid-sentence | GRAM (case trick on ASCII only) |
| `NarrativeText.cpp:178-193` | `relationWord`: "my mother"/"my father"/"a woman I knew" from `Sex` | GRAM (gendered words in code) |
| `NarrativeText.cpp:228-256` | `expandText` token fallbacks "someone", "you", "the old place", "work", "not stated"; `{he_she}` etc. resolved in code | GRAM; fallbacks are English literals |
| `NarrativeText.cpp:268` | suicide death-record body hard-coded: `"Deceased: {name}. Born {born}. Died {died}, aged {age}."` | English template in code (safety text) |
| `NarrativeText.cpp:285` | `body += " Father: {father}."` / `" Father: not stated."` appended after the template | CAT across template boundary |
| `NarrativeText.cpp:540-552,625-630` | newspaper header `"{year} in review"`, item indent `"\n  "`, story opener joined with `" "` | CAT, layout in code |
| `Simulation.cpp:166,233,269,338-347,440,528-529,619` | story verdict "a saint"/"a monster" + `" says "`; `" (as " + name + " told it)"`; `" took a dare at " + where + " and lived"`; `" quit " + workplace` | CAT, FROZEN (facts) |
| `Fate.cpp:25,157-165,206,308` | `"Achievement: " + name`; `"THE ALMANAC, " + yearLabel`; `"The Almanac's sign: " + omen`; `"A sign came to pass: " + text` | CAT, MATCH (UI parses these prefixes, 2.2) |
| `Afterlife.cpp:181-182,202-206,428` | `"A soul returned as " + name + " (" + causalRule + ")"`: shows the **rule id** (`own_father`) to players | CAT, id-as-text |
| `World.h:253` + `Config.h:84` | `yearLabel()` = `cfg.town.yearPrefix + std::to_string(year)` ("Year 34"), prefix is a config string | CAT (prefix-number order fixed; ja "34年", de "Jahr 34" ok, but must be a format, not a prefix) |
| `World.cpp:253-255` | `nameOf(kNone)` = "nobody"; `Person::fullName()` = first + " " + last (`Model.h:125`) | GRAM (name order: family-name-first cultures ja/ko/zh/hu) |
| `Types.h:21` | `kAllOmensMetFactText = "Every sign of this life has come to pass. Next time, you choose."` | English constant used as a key by Gameplay and UI (MATCH) |
| `Config.h:13,31,94-100,304-316,392-401` | workplace names ("Hollow Creek Farms"), causal-loop display names, omen texts ("See eighty winters.") in config defaults (`Config/defaults.json`) | display text in tuning config |
| `Life.cpp:190-192,270` | causes of death `{"Illness","Influenza","Heart failure","Cancer","Pneumonia"}`, accidents `{"Car accident","Fall","Drowning","Fire"}`; compared as text: `cause == "Old age"` (`Life.cpp:259`) | FROZEN, MATCH |
| `NarrativeEvents.cpp:998-999` | `tolower` on names for matching (ASCII only; fine for ids, wrong for non-ASCII names later) | case trick |

### 2.2 Libs/UI (owner: UI) — the biggest code source of English, ~300 literals

Counts of English-looking literals per file: BuildPanels 66, GameplayCards 56, ContentSafety 27, Wheel 20, DayPlan 20,
AchievementCatalog 19, HouseKit 18, Notebook 17, SettingsMenu 16, TimeSkip 11, UICommon 10, DeathRebirth 10.

**Safety logic that depends on English (highest risk, MATCH):** `ContentSafety.cpp`
- `:42-44` `safeText()` = `containsIntimateWording(text)` term list over English words; replaced with "Something private happened.".
  On translated text the filter **silently passes everything**. Public-text rule R-07 applies to every language.
- `:93-157` `withoutSuicideMethod*` finds `fullName + " died ("` and `") at " + age` in the sim's English death text to
  strip the method. Translated text: method shown. (UE mirror: `IHSimSubsystem.cpp:103,106` `ToSafe`, `CauseText`.)
- `:172-205` `classifyOmenFact` keys on the prefixes `"The Almanac's sign: "`, `"A sign came to pass: "`,
  `"Every sign of this life has come to pass"`; `almanacSigns` parses `"- "` lines of the Almanac body.
- `:49-54` Conception text rebuilt in code: `fullName() + " is expecting a baby"` (CAT).
- `:66-92` `deathKindLabel`, `deathCauseText`: `what + ", caused by " + otherName` (CAT).
Fix direction: classify by `FactKind`/ids (and the `TextRef` of 1.), never by text; content safety on structured
data (fact kind, death kind) plus per-language term lists owned by LOC for free text (player-entered marks).

**Other grammar in code:**
- `BuildPanels.cpp:56-63` `buildWithArticle`: a/an by first vowel + lower-casing the first letter (GRAM). `:86` `"Floor " + n`.
  `:162-175` `formatBuildMoney` "$" + "." decimals, "Free" (number/currency format). `:177-181` "1 day"/"N days" (plural).
  `:417` `n + " (" + count + ")"`. `:457` `yearPrefix + year`.
- `HouseKit.cpp:83-84` "1 room"/"N rooms", "1 storey"/"N storeys" (plural).
- `SettingsMenu.cpp:90` "1 change"/"N changes"; `:108` `"life " + n`.
- `GameplayCards.cpp:70` `jobTitle + ", level " + n`; `:178` `"About 1 in " + n`; `:190` sentence glued from parts;
  `:199-200` season plural; `:228` " · about an hour left" / " · about N hours left" (plural + middle dot glue).
- `SkipOverlay.cpp:14-22` `groupedNumber` inserts "," every 3 digits (en grouping only); `:37` " person"/" people".
- `LifeLength.cpp:112-113` "About 1 hour a life"/"About N hours a life".
- `DayPlan.cpp:34` `whole + (half ? " and a half hours" : " hours")`.
- `HudPeople.cpp:19` 12-hour clock with " AM"/" PM" (time format); `:84`, `Wheel.cpp:81` "Stranger".
- `Settings.cpp:27` decimal "." formatting (display of scale values).
- `TimeSkip.cpp:53-57` culture-change lines; `:95-118` `name + " was built."`, `"Your old house, " + name + ", is " + toString(stage) + " now."` (enum name as text, CAT); `:152-155` `"Still here, " + age + " now."`, `"Died in " + yearLabel + ", aged " + n + "."`.
- `UICommon.cpp:6` `toString(RelationLabel)` used as display label (`HudPeople.cpp:51,115`, `TimeSkip.cpp:145`).
- `DeathRebirth.cpp:72` `toString(BuildingStage)` as display / "gone, rebuilt by someone else".
- `AchievementCatalog.cpp:37-38...` id = English display name ("Your Own Father") + descriptions.
- `Notebook.cpp:29`, `Wheel.cpp:7-16,146,158-159` labels ("PAST LIFE" in caps literal, "I heard that...").

### 2.3 Game/Source (owners: UI for ItsHistoryUI, Slice for ItsHistory/ItsHistorySim, Gameplay for ItsHistoryGameplay)

- **LOCTEXT is already used well:** 316 distinct keys (321 `LOCTEXT(` + 14 `NSLOCTEXT(` calls). Namespaces in use:
  `ItsHistoryUI` (269 keys; `#define LOCTEXT_NAMESPACE "ItsHistoryUI"` in 7 files), `ItsHistory` (37,
  `IHSimSubsystem.cpp:28`), `ItsHistoryGameplay` (10, NSLOCTEXT in `IHGameplaySubsystem.cpp:454-1085`).
  `ItsHistoryHUD` (`IHDebugHUD.cpp:16`) and `IhGameplayBridge` (`IhGameplayBridge.cpp:17`) are defined but have no keys.
- **Key conflict (will fail the conflict report):** `ItsHistoryUI,HudAge` = "{0}, age {1}" at `IhViewModels.cpp:32`
  and "Life {0} · {1}, age {2}" at `IhScreens.cpp:635`.
- **`FText::FromString` on std::string from the sim/libs: 83 sites** (IhUISubsystem 34, IHGameplaySubsystem 19,
  IHSimSubsystem 16, IhScreens 8, ...). Each is a hole in UE localization: whatever English Libs/Sim produced is shown as-is.
  Examples: `IHSimSubsystem.cpp:1103` dare labels `FText::FromString(Risks[i])`; `:1152,1160` fact text in verb labels;
  `:1245,1288,1318` story/record text; `IhUIConverters.cpp:127-129,194,199` achievement names, death labels via `ToText`.
- **Printf-built English in UE C++:** `IHSimSubsystem.cpp:132-144,951-952` `RecordKindLabel` ("Birth record", "Sealed letter")
  + `Printf("%s: %s, %d")` record titles; `IhUISubsystem.cpp:79-82,100` month/weekday name tables in code ("Jan", "Monday")
  wrapped with `FromString`; `:104-110` `Printf("%d:%02d %s", ..., "AM"/"PM")` 12-hour clock; `:194-206` `PrettyRule`
  turns the rule id `own_father` into "Own Father" with `ToUpper` on the first letter.
- **Case tricks:** `ETextTransformPolicy::ToUpper` (`IhUIStyle.cpp:227`, `IhScreenLayouts.cpp:148,323`): fine for FText
  (culture-aware) but note German ß and Turkish i; `IhScreenLayouts.cpp:118` initials `Left(1).ToUpper()` (breaks on
  surrogate pairs and on scripts without case; low priority).
- **Plural by hand in LOCTEXT:** `IhUISubsystem.cpp:215-216` `Years == 1 ? "1 year later" : "{0} years later"`; should be one
  `{0}|plural(one=...,other=...)` source. Same for `IHGameplaySubsystem.cpp:1081` "Ready in {0} seasons".
- **Number formatting:** `FText::AsNumber` used (good, culture-aware) in IhScreenLayouts/IhUISubsystem; but most numbers
  arrive pre-formatted inside std::strings from Libs/UI.
- **Parallel string system:** `FIHStrings` (`ItsHistorySim/Public/IHStrings.h`) loads `Data/Narrative/ui_strings.json` at
  runtime and returns `FString`, bypassing UE localization. Needs a culture-aware path (string table lookup by id).
- **IHDebugHUD placeholders** (`ItsHistory/Private/IHDebugHUD.cpp:28-57,277-321,522`): Printf English ("Life %d   %s   age %s",
  "Open to love: yes", "%d weeks"), `{He_She}` resolved in code. It's the placeholder HUD (`SetUIOwnsHud(true)` hides it);
  low priority, but it ships in the module, so: mark debug-only or LOCTEXT it.
- `IHGameplaySubsystem.cpp` (19 FromString): activity, moodlet, milestone and dare labels from `Data/Gameplay/gameplay.json`.

### 2.4 Other Libs

- **Libs/Gameplay** (owner Gameplay): `Private/Config.cpp:178-260` English labels in code defaults mirroring `gameplay.json`
  (moodlets, activities, stances, ladders' job titles, dares, milestones). `Health.cpp:10-32` reasons "too young", "enough for
  one day" (if shown). `Pacing.h:46` `why` strings ("Mara gets off work": name + English). **MATCH:** `Beats.cpp:207`
  compares fact text to "Every sign of this life has come to pass". `Career.cpp:79` `jobTitle` from ladder by workplace
  **name** (`Config.cpp:124-126` matches `l.workplace == workplace`: display name used as join key with the sim).
- **Libs/Build** (owner Build): `Private/Edit.cpp:23-38` refusal sentences (fine as a table, need ids); `Catalog.h:52`
  `label` is "UI fallback label; UI owns the real text" (good intent: route through string table by catalog `id`).
- **Libs/NPC** (owner NPC): speech is data-driven (`Speech.cpp` loads `interactions.json`, `npc_lines.json` from Narrative):
  good. Names spliced at runtime; check that line templates use named tokens, not concatenation. Errors are dev-only.
- **Libs/Cinematics** (owner Cinematics): `TimeSkip.cpp` carries headline **fact ids** (`HeadlineCard::fact`), not text: good.
  The headline text itself is the frozen fact text (1.). `skip.title` cue arg = gap years (number): good.
- **Libs/Audio, Lighting, VFX, Animation, Interiors, Characters:** no player-facing text found (ids and error strings only).

### 2.5 Data/ other than Narrative

- `Data/Gameplay/gameplay.json`: `ladders[].titles[]` (18), `milestones[].label` (12), `dares[].label` (8), `activities[].label` (7),
  `moodlets[].label` (6), `chapters[].title` (5, "Chapter 1: First Light": number glued into the title), `stances`, `habits`.
  `ladders[].workplace` = "Hollow Creek Farms" (display name as key). Owner Gameplay.
- `Data/Build/catalog.csv` `label` column (54 pieces, e.g. "Upstairs room"); `category` values are ids. Owner Build.
- `Data/Town/lots.json` `lots[].address` (272, "2 Church Lane": number-first order baked), `roads.json` `edges[].name` (27),
  `levels.json` `districts[].name` ("The Flats"), `town_plan.json` `landmarks[].sim` ("Town Hall"). Street/place names are
  proper nouns: decide policy (keep English like person names, or translate common nouns "Town Hall", "Mill Road").
  Address format (number before street) must become a format string. Owner Town.
- `Data/NPC/townsfolk.json` `placeNames[].name` (4, duplicates workplace names). Owner NPC.
- `Data/Audio`: no subtitles; notes only. `Data/Cinematics/timeskip.json`: tuning only.
- `Config/defaults.json` (Sim): workplace names, causal-loop names, omen texts, `yearPrefix` (see 2.1).

---

## 3. Fonts

Composite fonts (UI theme `UIhUITheme`, `Game/Scripts/ith_ui_widgets.py:55-68`): Title = Big Shoulders Display, UI and
PlainNotebook = Inter, Record = IBM Plex Mono, Handwriting = Caveat. Files are fetched by `SourceArt/UI/Tools/fetch_fonts.py`
per `SourceArt/UI/Fonts/fonts.json` (not in git). Coverage measured with fontTools on the exact files fonts.json names
(Big Shoulders Display Black, Inter 4.1 Regular, IBM Plex Mono Regular, Caveat Regular):

| Script | Big Shoulders Display | Inter | IBM Plex Mono | Caveat |
|---|---|---|---|---|
| Latin-1 (en fr de es it pt) | yes | yes | yes | yes |
| Latin Ext-A (pl cs tr ro hu) | yes (no Ĳ ŉ ſ, irrelevant) | yes | yes | yes |
| Vietnamese | yes | yes | yes | **no** (8/50) |
| Cyrillic (ru uk) | **no** (0/74) | yes | yes | yes |
| Greek | **no** | yes | **no** | **no** |
| CJK (ja zh), kana | **no** | **no** | **no** | **no** |
| Hangul (ko) | **no** | **no** | **no** | **no** |
| Arabic | **no** | **no** | **no** | **no** |
| Curly quotes, dashes, ellipsis, « » „ | yes | yes | yes | yes |
| LOC pseudo map (`pseudo_vectors.json`) | all (map fixed 16 Dec) | all | all | all |

Verdict: the starter list fr, de, es, it, pt-BR, pl is fully covered by all four fonts. **ru** breaks the Title font
(Big Shoulders) only. **ja, ko, zh-Hans** have no glyphs in any of our fonts. Greek and Arabic are not planned.
Done: the pseudo map now maps b, m, v, x, q, B, F, M, V, X, Q to themselves, so every pseudo letter is in all four
fonts. Add the fallbacks below with the first real non-Latin culture.

Free OFL 1.1 fallbacks (licence text checked on the upstream repos, Dec 2026; OFL is already accepted in
`SourceArt/UI/LICENSES.md`, not banned by `Tools/Pipeline/validate_assets.py` LIC-BANNED):
- Cyrillic display for titles: **Noto Sans Display** or **Noto Sans** (notofonts/latin-greek-cyrillic, OFL 1.1) as the
  Cyrillic sub-font of the Title composite. Better look-match to check: Big Shoulders has no Cyrillic; a condensed Cyrillic
  display face (e.g. Oswald, OFL) is a UI design call.
- Greek for Plex Mono/Caveat if ever needed: **Noto Sans Mono** (OFL), Noto Sans.
- CJK: **Noto Sans CJK / Noto Sans SC, JP, KR** (notofonts/noto-cjk `Sans/LICENSE`: OFL 1.1). Size warning: full CJK OTFs
  are ~16 MB per weight; `BLOB-TOO-BIG` (5 MB) and the free 1 GiB LFS quota mean: fetch, don't commit (as fonts.json does
  now), ship one or two weights, consider per-language subsets (SC/JP/KR) rather than the Pan-CJK super-OTC.
- Arabic: **Noto Sans Arabic** / Noto Naskh Arabic (notofonts/arabic, OFL 1.1). Arabic also needs RTL layout (UMG flow
  direction, mirrored HUD): a UI project, not just a font.
- In UE, add these as **sub-font families with a culture filter** (Composite Font "Sub-Font Families", Cultures = ru / ja /
  ko / zh-Hans) or character ranges, so each culture uses the right Han glyph forms. UNVERIFIED: how UE 5.8's engine
  last-resort fallback font behaves for glyphs missing from a project composite font; don't rely on it.

---

## 4. Asks per owning studio (cards, highest priority first)

**Sim**
1. SIM-LOC-1 (P0): store facts and records as template id + variant + typed args (`TextRef`, section 1); keep `text` as the
   English cache; `Save.cpp` writes refs, `kVersion` 9 -> 10, old saves fall back to `text`. Hash-neutral (text isn't hashed).
2. SIM-LOC-2 (P0): move every built-in English fallback (sections 2.1 table) into Data/Narrative templates with ids, so the
   sim never concatenates English; when narrative is missing, emit the `TextRef` with a built-in English table, not a string.
3. SIM-LOC-3 (P1): cause of death, epitaph, achievements, omens, workplace names and causal-loop names as **ids**
   (`Person::causeId`, `Person::epitaphId`, achievement ids `old_soul` not "Old Soul"); stop comparing text (`Life.cpp:259`).
4. SIM-LOC-4 (P1): drop grammar from code: `Likeness.cpp` possessive/ancestor words/list join, `NarrativeText.cpp`
   `relationWord`, `causePhrase` lower-casing, pronoun tokens; pass a gender arg (masculine/feminine/neuter per LOC contract)
   and relation/feature keys to the formatter instead.
5. SIM-LOC-5 (P1): `yearLabel` as a format with a number arg (`{year}` in a "Year {n}" string), not a prefix; names as
   `{first}`/`{last}` args so name order is a translation choice; `nameOf(kNone)` "nobody" to a key.
6. SIM-LOC-6 (P2): `Types.h:21` `kAllOmensMetFactText` replaced by a fact kind or flag, so nobody matches its text.

**UI**
1. UI-LOC-1 (P0, safety): ContentSafety must not depend on English text: classify omens by fact kind/ids, strip suicide
   method from the structured death (death kind + cause id) instead of parsing "died (" ... ") at "; intimate-wording
   filter on structured data, plus per-language term lists from LOC for free text. Until then: a test that fails if a
   non-`en` culture is active with these filters on.
2. UI-LOC-2 (P0): Libs/UI view models return keys + args (or `TextRef`), not English `std::string`; the UE converters
   render through string tables / `FText::Format`. Covers ~300 literals (BuildPanels, GameplayCards, Wheel, DayPlan, ...).
3. UI-LOC-3 (P1): replace hand-made grammar with FText formats: plurals (`HouseKit.cpp:83-84`, `SettingsMenu.cpp:90`,
   `SkipOverlay.cpp:37`, `LifeLength.cpp:112`, `DayPlan.cpp:34`, `GameplayCards.cpp:199,228`, `IhUISubsystem.cpp:215`)
   with `|plural(one=,other=)`; a/an (`BuildPanels.cpp:56-63`) removed (article belongs in each translated string);
   money/number/time with `FText::AsCurrencyBase`/`AsNumber`/`AsTime` (`BuildPanels.cpp:162`, `SkipOverlay.cpp:14`,
   `HudPeople.cpp:19`, `IhUISubsystem.cpp:104-110`, `Settings.cpp:27`); month/weekday names via LOCTEXT or ICU.
4. UI-LOC-4 (P1): enum names never shown: `toString(BuildingStage)`, `toString(RelationLabel)`, `PrettyRule` ->
   LOCTEXT tables keyed by enum.
5. UI-LOC-5 (P1): fix the `ItsHistoryUI,HudAge` key conflict (`IhViewModels.cpp:32` vs `IhScreens.cpp:635`).
6. UI-LOC-6 (P2): `IhScreenLayouts.cpp:118` initials and `ToUpper` transforms: check with ß/i/CJK; font sub-families
   per culture in the composite fonts (section 3) when the first non-Latin culture is scheduled.

**Slice**
1. SLC-LOC-1 (P0): DONE in LOC-06 (LOC's PR, Slice OK): the UE config and runner entries are in `Game/`; the first PC run proves the UNVERIFIED list in `Docs/Studios/localization-unreal.md`.
2. SLC-LOC-2 (P0): add `"Localization"` to the studio list in `ItsHistory.Build.cs` (data staging) and register the
   string tables with `LOCTABLE_FROMFILE_GAME` at module startup (README "String tables").
3. SLC-LOC-3 (P1): `FIHStrings` reads ui_strings through the string table for the active culture (keep the JSON fallback);
   `IHSimSubsystem.cpp` `RecordKindLabel`/record titles/`CauseText`/verb labels to LOCTEXT formats; `ToSafe` follows UI-LOC-1.
4. SLC-LOC-4 (P2): a settings entry or console path to switch culture at runtime (`SetCurrentCulture` + save), and
   `-culture=en-XA` in one runner shots view so every PC shot pass also shows unlocalized text.
5. SLC-LOC-5 (P2): IHDebugHUD: mark debug-only (`#if !UE_BUILD_SHIPPING`) or LOCTEXT its strings.

**Narrative**
1. NAR-LOC-1 (P0): own the templates that replace the sim's built-in English (SIM-LOC-2): births, deaths, marriages,
   deeds, wills, will clauses, newspaper/almanac headers, likeness lines, story verdicts, achievements' fact line.
2. NAR-LOC-2 (P1): pronoun tokens: keep `{he_she}` etc. (LOC maps them), but always write the neuter-safe sentence
   (contract requires they/them form); avoid sentence-fragment variants that get glued (`opener + " " + line`).
3. NAR-LOC-3 (P1): ids for causes of death and epitaphs in `town.json`/life events, so the sim stores ids.

**Gameplay**
1. GPL-LOC-1 (P1): labels in `gameplay.json` get stable ids (most have them) and the C++ defaults in `Config.cpp:178-260`
   stop carrying display text (ids only; text from the string table).
2. GPL-LOC-2 (P1): `Beats.cpp:207` must not match fact text (use the fact kind/flag from SIM-LOC-6).
3. GPL-LOC-3 (P1): ladders keyed by workplace **id**, not display name (`Config.cpp:124-126`); `Pacing.h` `why` as key+args;
   `chapters[].title` as "Chapter {n}: {title}" format; `Health.cpp` reasons as keys if shown.

**Build**
1. BLD-LOC-1 (P1): `Edit.cpp:23-38` refusals as keys (`Refusal` enum -> string-table key); catalog `label` stays a
   fallback, UI shows the string-table entry by catalog `id`.

**NPC**
1. NPC-LOC-1 (P2): confirm `npc_lines.json`/`interactions.json` lines use named tokens only (no concatenation in
   `Speech.cpp`), and `townsfolk.json placeNames` refer to place ids shared with Town (no duplicate English names).

**Cinematics**
1. CIN-LOC-1 (P2): headlines already carry fact ids; render them through the `TextRef` renderer once SIM-LOC-1 lands,
   and keep card text length within LOC's MaxChars for the headline card (length checks in Tools/Localization).

**Town**
1. TWN-LOC-1 (P2): address as a format (`{number} {street}`) with street ids, not "2 Church Lane" strings in `lots.json`;
   decide the place-name policy with LOC (proper nouns kept vs translated common nouns like "Town Hall", "Mill Road").

---


## Audit: hazards in Data/Narrative (asks for Narrative)

| Pattern | Rows |
|---|---:|
| a/an before an arg | 9 |
| possessive 's on an arg | 44 |
| English plural -s on an arg | 10 |
| number arg + plural noun (needs a plural form) | 15 |
| singular verb after they-form pronoun | 29 |
| ALL-CAPS line with name args (names are not upper-cased) | 40 |
| subject-less fragment inserted into a sentence ({deed}/{cause}/{relation}) | 135 |
| leading/trailing space (built by concatenation) | 3 |
| preposition baked in before an address/place arg | 49 |
| composition of slots (sentence order fixed in English) | 7 |

**a/an before an arg** (9), e.g.:

- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_1.byBand.neutral.v0`: I heard about a {first} {surname} who lived at {house}. {subject_g}|gender(He,She,They) {deed}, or something like it.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_2.byBand.hated.v0`: A {surname} did something terrible in this town once. My family still won't buy from them.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_2.byBand.liked.v1`: There was a {surname} who was nice to my grandpa. That's all I got. It's a nice story, though.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_2.byBand.neutral.v1`: There was a {surname}, back when. Grandma mentioned it. Can't remember the first name. Can't remember why she mentioned it.

**possessive 's on an arg** (44), e.g.:

- `Narrative_Gossip` `deedPhrases.Killing.v1`: took {other}'s life
- `Narrative_Gossip` `gossip.Achievement.gossip_achievement_2.text`: {name}'s been different lately. Like {subject_g}|gender(he,she,they) won something and won't say what.
- `Narrative_Gossip` `gossip.Conception.gossip_conception_1.text`: {first}'s expecting. Don't say I told you. Everyone already knows, but don't say I told you.
- `Narrative_Gossip` `gossip.Death.gossip_death_4.text`: They're already fighting over {first}'s house. {subject_g}|gender(He,She,They)'s not even under the grass.

**English plural -s on an arg** (10), e.g.:

- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_2.byBand.liked.v0`: One of the {surname}s did something good for the town, way back. Fixed something, I think.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_2.byBand.neutral.v0`: One of the old {surname}s lived at {house}. Did something there. Don't know what.
- `Narrative_Gossip` `gossip.Birth.gossip_birth_1.text`: The {surname}s had the baby. {first}. Healthy, loud, looks like nobody yet.
- `Narrative_Gossip` `gossip.Sabotage.gossip_sabotage_2.text`: {name} ruined {other_first}, plain as day. I'd lock my doors if I were the {surname}s. Or anybody.

**number arg + plural noun (needs a plural form)** (15), e.g.:

- `Narrative_CausalLoops` `loops.loop_haunting.reveal.titleCard`: {gap} years later. Oh no.
- `Narrative_CausalLoops` `loops.loop_killers_cradle.reveal.titleCard`: {gap} years later. Family.
- `Narrative_CausalLoops` `loops.loop_the_same_name.reveal.titleCard`: {gap} years later.
- `Narrative_CausalLoops` `loops.loop_your_own_heir.reveal.titleCard`: {gap} years later. Home.

**singular verb after they-form pronoun** (29), e.g.:

- `Narrative_Gossip` `deedPhrases.Reincarnation.v0`: looked at the world like {subject_g}|gender(he,she,they) was checking it was all still there
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_0.byBand.loved.v0`: I knew {name}. {subject_g}|gender(He,She,They) {deed}, and never once mentioned it after. That's who {subject_g}|gender(he,she,they) was.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_1.byBand.liked.v1`: {relation}, {first}. My mother said {subject_g}|gender(he,she,they) was kind to her once and she never forgot it.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_1.byBand.loved.v0`: My folks talked about {first} all the time. {relation}. {subject_g}|gender(He,She,They) {deed}. They said {subject_g}|gender(he,she,they) was the best of them.

**ALL-CAPS line with name args (names are not upper-cased)** (40), e.g.:

- `Narrative_LegacyTemplates` `templates.Headstone.format.v0`: HERE LIES {name}\n{born} - {died}\n{slot_epitaph}
- `Narrative_LegacyTemplates` `templates.Headstone.format.v2`: IN MEMORY OF {name}\n{born} - {died}\n{slot_epitaph}
- `Narrative_LegacyTemplates` `templates.Newspaper.headlines.Achievement.v1`: ODD NOTES: {name}
- `Narrative_LegacyTemplates` `templates.Newspaper.headlines.Birth.v1`: NEW ARRIVAL ON THE {surname} SIDE

**subject-less fragment inserted into a sentence ({deed}/{cause}/{relation})** (135), e.g.:

- `Narrative_Gossip` `bySuicide.story.v0`: {first} died by suicide, a long time ago now. My {relation} still says {subject_g}|gender(his,her,their) name on {subject_g}|gender(his,her,their) birthday.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_0.byBand.disliked.v0`: {name}. {subject_g}|gender(He,She,They) {deed}, and wanted a medal for it. Died of {cause}. I went to the funeral to be sure.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_0.byBand.disliked.v1`: {first} was hard work. {subject_g}|gender(He,She,They) {deed}, sure, but you paid for it in speeches.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_0.byBand.hated.v0`: {name} {deed}, and that's the nicest thing I can say. In the end it was {cause}, and I didn't send flowers.

**leading/trailing space (built by concatenation)** (3), e.g.:

- `Narrative_Interactions` `interactions.tell_fact.sourceLinePrefix.PublicRecord`: It's on record that 
- `Narrative_Interactions` `interactions.tell_fact.sourceLinePrefix.Read`: I read that 
- `Narrative_Interactions` `interactions.tell_fact.sourceLinePrefix.Told`: I heard 

**preposition baked in before an address/place arg** (49), e.g.:

- `Narrative_CausalLoops` `loops.loop_your_own_heir.notebook.faded`: A baby was born in {house} too soon, or the house left the family. The will is spent. It isn't going to be you.
- `Narrative_Gossip` `deedPhrases.MovedIn.v0`: moved into {house}
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_0.byBand.liked.v1`: I knew {first} a little. Decent. Waved from the porch at {house}. {subject_g}|gender(He,She,They) {deed}, I remember that.
- `Narrative_Gossip` `fadingLadder.rungs.rung_hop_0.byBand.neutral.v0`: {name}. Lived at {house}. {subject_g}|gender(He,She,They) {deed}, I think. Died of {cause}. That's about all I know.

**composition of slots (sentence order fixed in English)** (7), e.g.:

- `Narrative_LegacyTemplates` `templates.BirthRecord.format`: TOWN OF MARROW FALLS / REGISTER OF BIRTHS\n{slot_body}\n{slot_clerkNote}
- `Narrative_LegacyTemplates` `templates.DeathRecord.format`: TOWN OF MARROW FALLS / REGISTER OF DEATHS\n{slot_body}\n{slot_clerkNote}
- `Narrative_LegacyTemplates` `templates.Deed.format`: TOWN OF MARROW FALLS / DEED OF TRANSFER\n{slot_body}\n{slot_byOrigin}\n{slot_clerkNote}
- `Narrative_LegacyTemplates` `templates.Letter.format`: {slot_salutation}\n\n{slot_body}\n\n{slot_signoff}

Arrays with no id, keyed by position (ask Narrative for ids): `beats.json decks[~].cards[id].choices[#].label`; `beats.json decks[~].cards[id].choices[#].result`.


