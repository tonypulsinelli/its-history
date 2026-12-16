# Narrative: translation-safe text (NAR-13)

*It's History*, a game by **Apoth/TP**.

Answer to the Localization studio's "Audit: hazards in Data/Narrative" (PR #176,
`Docs/Studios/localization.md`). Scope: every file in `Data/Narrative/` except
`rare_events.json` (another editor has it). The rules this leaves behind are in
`Data/Narrative/SCHEMA.md`, "Translation-safe text".

## What the sim can render (checked first)

`Sim/Private/NarrativeText.cpp` (`expandText`), `Libs/NPC/Adapters/FromSim.h`
(`aboutTokens`) and `Game/.../IHDebugHUD.cpp` replace plain `{token}`s only. The
pronoun tokens are two-way (`Person::sex`). There is **no** `{subject_g}|gender(...)`
and **no** `|plural(...)` in any renderer; unknown tokens render as nothing. That
syntax exists only in LOC's extracted tables. So nothing here uses it: lines were
rewritten in plain tokens instead.

## Fixed (122 strings, 7 files)

| Hazard | Fixed | Left | How |
|---|---:|---:|---|
| Verb agreeing with a pronoun token (`{He_She} was`, `{he_she} is`, `{He_She}'s`, `{he_she} says`/`knows`/`dreams`) | 35 | 0 | name token, object/possessive pronoun, plain past tense, or no subject ("Survived by {child}.", "The river below the Falls took {him_her}.") |
| Number token + inflected noun | 7 (5 + 2 inside verb fixes) | 10 | "made it to {age}", "aged {age}", count dropped where it wasn't the point ("a houseful of children") |
| `a {surname}` / `A {first} {surname}` | 9 | 0 | "somebody from the {surname} family", "somebody named {surname}", "One more {surname}", "Born into the {surname} family" |
| `{surname}s` plural | 10 | 0 | "the {surname} family", "any {surname}", "if my name was {surname}" |
| `'s` glued to a name | 9 | 36 | 6 contractions expanded (`{first} is expecting`, `{name} has gone`); 3 possessives turned ("took the life of {other}", "a proposal from {first}", "threats from {first}") |
| ALL-CAPS line with tokens | 54 | 2 (left on purpose: the Will heading "THE LAST WILL OF {name}", which Tests/SimTests.cpp checks, and a cassette label in houseTraces; rare_events.json was out of scope) | Courier headlines and year-in-review headers to headline case (51), headstone formats to "Here lies"/"In memory of" (2), epitaph choice "Here lies {name}. Meant well." (1) |

Also fixed along the way: `'{He_She} JUST KNEW,' SAYS WITNESS` now names `{first}`;
the "{gap} years" lines in `child_arcade_initials`, `pl_old_house_walk` and
`pl_heir_deed_at_birth` also read right when the gap is 1.

Checked: `python3 Data/Narrative/tools/validate.py` passes; `its_history_runner --seed 3 --lives 2 --narrative Data/Narrative --verbose`
loads the data and prints no unexpanded `{...}`.

## Needs Sim / UI

1. **A plural form in the renderer.** These 10 lines need `{gap}`/`{age}` with an inflected noun and read badly any other way (and say "1 years" today):
   - `causal_loops.json` `loop_your_own_heir`, `loop_the_same_name`, `loop_haunting`, `loop_killers_cradle` `reveal.titleCard` ("{gap} years later. ...")
   - `ui_strings.json` `timeskip_card`, `timeskip_card_short` (2), `timeskip_card_long` (2), `death_card_age` ("{age} years in Marrow Falls.")
   - `knowledge_gating.json` `dejaVu.ownGrave.deja_grave_3` ("{gap} years. ...")
   Ask: support `{gap}|plural(one=...,other=...)` (LOC's syntax) in `expandText`
   and the UI's string loader, then Narrative writes the forms. The UI already has
   its own `LOCTEXT("YearsLater", "{0} years later")` in `IhUISubsystem.cpp:216`, which has the same problem.
2. **A gender form, if "they" is ever wanted.** The sim has two sexes and two pronoun sets. If a third pronoun set arrives, `expandText`, `aboutTokens` and the HUD must all learn it; the text is now ready (no agreeing verbs left outside `rare_events.json`).
3. **Fallback strings in C++.** `Legacy.cpp:341` and `NarrativeText.cpp:472` still build `"HERE LIES " + name` when no data is loaded, and `Tests/SimTests.cpp:273` checks for it. Data now says "Here lies"; harmless, but the two disagree.
4. **`relationWord` is English in C++** (`NarrativeText.cpp` ~179-193: "my grandmother", "a man I knew", "somebody my folks knew"). It feeds `{relation}` and can't be translated. Move it to data (`gossip.json` `relationWords`, keyed by kin and hops).
5. **Upper-casing for display.** If the Courier or the stones should look all-caps, the UI can apply `ETextTransformPolicy::ToUpper` to the whole line (it already does for stamps); the data stays mixed case so names match.

## Needs a design call

### Glued fragments (`{deed}`, `{cause}`, `{relation}`, lead-ins)

Counts outside `rare_events.json`: `{deed}` 126, `{cause}` 24, `{relation}` 13. A
translator can't reorder or inflect a fragment that arrives pre-built in English.
Worst cases:

- `interactions.json` `tell_fact.lines.*` and `knowledge_gating.json` `sourcePhrasing.*` (70 lines): "{name} {deed}." where `{deed}` is "married {other}" or "did {other} dirty, and on purpose". Subject, verb and object come from different strings.
- `gossip.json` `fadingLadder.rungs.*`: "{He_She} {deed}, and wanted a medal for it. Died of {cause}." Three fragments in one sentence.
- `{relation}` as a sentence subject ("{relation}. {He_She} {deed}.") with the word built in C++ (above).
- `interactions.json` `tell_fact.sourceLinePrefix` ("I heard ", "I read that ", trailing spaces). **No code reads it** (grep: only the JSON). The live lead-ins are hard-coded in `Libs/UI/Private/Wheel.cpp` and `IhUISubsystem.cpp` ("I heard that..."). Proposal: delete `sourceLinePrefix`; the UI's lead-ins go through its own LOCTEXT.

Proposal (not done; this changes the template system, so it's Sim's and LOC's call too):
replace `deedPhrases[kind]` with **whole sentences per fact kind and frame**, e.g.

```json
"deedSentences": {
  "Wedding": {
    "plain":   ["{name} married {other}.", "{name} stood up at St. Agnes with {other}."],
    "hearsay": ["I heard {name} married {other}."],
    "record":  ["The register says {name} married {other}."]
  }
}
```

and `causeSentences[causeKey]` ("{name} died of pneumonia.") in place of "Died of
{cause}." The ladder's warm/cold colour stays a second sentence next to it
("...and wanted a medal for it" becomes "{He_She} wanted a medal for it." after
the deed sentence). Cost: roughly 20 kinds x 3 frames x 2 variants of new text, and the
`{deed}` callers in `NarrativeText.cpp` (`gossipLine`, ladder rungs) pick by frame.

### Possessives left (36)

`{first}'s house`, `{other_first}'s mug`, `{player}'s feet`, `{author}'s diary`:
English-only glue, but every target language rewrites the phrase in its own string, so
these don't block LOC. Turning them all into "of"-phrases would flatten the voice.
Left as is; new lines should prefer the full verb over `'s` contractions (SCHEMA.md).

### Stable ids for beat choices and variants

- **Beat-card choices** (`beats.json` `decks[].cards[].choices[]`, 127 cards x ~3): add `"id"` per choice (`"sch_spelling_bee.slow"`). `Libs/Gameplay/Private/Beats.cpp` reads `label`/`result` by key and ignores unknown keys, so the field is additive; `validate.py` would check it's unique per card. Gameplay and UI still answer by index (`IHGameplaySubsystem.cpp:870`, `IhGameplayBridge.cpp:647`), which is fine as long as LOC keys by id.
- **Variant arrays** (most text fields are arrays of strings): the sim's `pick()` (`NarrativeText.cpp:34`) **already accepts** `{ "id": ..., "text": ... }` objects as well as strings, so ids could be added to sim-read banks without code. `Libs/NPC/Private/Speech.cpp` (npc_lines, `talk`) and the UI's string loader (`FIHStrings`) read only plain strings and would skip objects, so `npc_lines.json`, `interactions.json` `talk` and `ui_strings.json` need code first. The rng picks by index, so adding ids must not reorder arrays or replays change.
- Shape and order of work: validator rule + id convention (`<parent id>.v<n>`, never reused) first, then NPC/UI loaders, then a one-off script to wrap every array. Not done now.

### `achievement_toast` arg

Not renamed: `Game/Source/ItsHistory/Private/IHDebugHUD.cpp:134` formats
`achievement_toast` with `{ TEXT("name"), Name }`. Renaming `{name}` to
`{achievement}` needs that line changed in the same PR (UI's call); `{achievement}`
would also need adding to the validator's token list.
