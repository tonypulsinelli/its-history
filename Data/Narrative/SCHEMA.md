# Narrative data schema (NAR-01)

Owner: Narrative studio. Readers: Sim, Slice, UI (see `Docs/STUDIOS.md`).
*It's History*, a game by **Apoth/TP**.

Every file in `Data/Narrative/` follows this spec. The validator
(`python3 Data/Narrative/tools/validate.py`) enforces the parts marked **(checked)**.

## Files

| File | What it holds |
|---|---|
| `town.json` | Marrow Falls: founding story, streets (including footpaths and back roads Town draws), parks, districts, landmarks (mapped to sim buildings), founding families, starting legends. |
| `rare_events.json` | `almanacOmens`: player text for the sim's 10 omens (the Signs dealt today). `events`: the richer per-life rare-event pool, each with its Sign and how it relates to a sim omen. |
| `life_events.json` | Authored moments per life stage that the sim or the game can fire. |
| `interactions.json` | Social verbs: requirements, lines by relationship band, effects, the memory each writes. |
| `knowledge_gating.json` | What a new incarnation can say, how it says it (by source), deflections, slips, uncanny tiers, relearning routes. |
| `legacy_templates.json` | Diaries, letters, dead letters, obituaries, records, headstone epitaphs, newspaper lines, house traces. |
| `gossip.json` | Gossip lines per fact kind and the story-fading ladder (hop 0 to 4+) with warping. |
| `achievements.json` | Every achievement: name, public description, condition, sim status. |
| `causal_loops.json` | Deterministic outcomes: conditions, hints planted in the world, reveal text. |
| `npc_lines.json` | Lines townsfolk say aloud (Libs/NPC): condolences, wedding congratulations, greetings, farewells and replies, by the speaker's feeling toward the listener. |
| `beats.json` | Gameplay's played-day copy: school and workplace beat decks, quiet-day decks (`Retired`, `Home`: `quiet: true`, a `kicker` header, no level bounds; named by gameplay.json `pacing.quiet`), milestone scenes, chapter cards, dare place names. Checked against `Data/Gameplay/gameplay.json`. |
| `sim_fallbacks.json` | The sim's own lines (SIM-27): every fact or record the sim writes without a Narrative template, by id. See "Sim lines" below. |

## Common shape (checked)

Every data file is strict JSON (no comments) and is an object with:

```json
{
  "schema": "its-history/narrative/<file-stem>@1",
  "credit": "Apoth/TP",
  "notes": "free text for writers, never shown in game",
  "<collection>": [ { "id": "snake_case_unique", ... } ]
}
```

- `id`: lowercase `snake_case`, unique within its file **(checked)**.
- `status`: `"decided"` (from Apoth's pitch or answers) or `"proposal"` (our invention). Default `"proposal"` when absent.
- `simStatus` (where something depends on the sim): `"implemented"` (the sim core already does it), `"partial"`, or `"needs_sim"` (see `Docs/Studios/narrative.md`, "What Narrative needs from Sim").

## Text and tokens (checked)

Player-visible strings use `{token}` placeholders. Only these tokens exist; any
other `{...}` fails validation. Each maps to sim data (`Sim/Public/ItsHistory/Model.h`).

| Token | Meaning | Sim source |
|---|---|---|
| `{name}` | the subject's full name | `Person::fullName()` |
| `{first}` | the subject's first name | `Person::firstName` |
| `{surname}` | the subject's family name | `Person::lastName` |
| `{other}` | the second person in the event (partner, target) | `Fact::actors[1]` |
| `{other_first}` | their first name | |
| `{teller}` | who is telling a story or gossip | `PlayerApi::hearStory` teller |
| `{author}` | who wrote a record | `Record::author` |
| `{player}` | the current incarnation's first name | `Soul::current` |
| `{age}` | the subject's age in whole years | `Person::ageYears` |
| `{year}` | the current in-game year | `World::year()` |
| `{born}` / `{died}` | years of birth and death | `World::yearOf` |
| `{cause}` | cause of death as a phrase ("a fall", "pneumonia"), never the raw sim string | `legacy_templates.json` `causeKeys`, selected by `Person::deathKind`, then `Person::causeOfDeath` |
| `{house}` | a building's name ("14 Wren Street") | `Building::name` |
| `{place}` | a landmark's display name | `town.json` landmark |
| `{job}` | workplace name | `Building::name` of `Person::workplace` |
| `{father}` | the father in a birth record | `Fact::actors[2]` of a Birth fact |
| `{child}` | a child's first name | `Person::children` |
| `{partner}` | the second parent on an adoption record (SIM-06) | `Fact::actors[2]` of an Adoption fact |
| `{newest_child}` | first name of self's living child who arrived last, born or adopted (by adoption day; the newest of all if none live) | SIM-26 `newestChild`, SIM-06 |
| `{children_count}` | number of children | |
| `{gap}` | years since the soul's last death | `Soul::lastGapYears` |
| `{he_she}` `{him_her}` `{his_her}` `{He_She}` `{His_Her}` | the subject's pronouns | `Person::sex` |
| `{relation}` | how the teller is related to the subject ("my granddad") | memory `hops` + kinship |
| `{deed}` | a past-tense phrase without its subject ("married {other}") | `gossip.json` `deedPhrases[Fact::kind]`, or an entry's own `deedPhrase`; never `Fact::text`, which already holds names |

Rules:

- `[[slot]]` markers (`[[body]]`, `[[epitaph]]`, `[[scratching]]`, `[[opening]]` ...) are composition slots, not tokens: the loader fills each slot with a pick from the named pool first, then expands `{tokens}`. Each template that uses a slot says where its pool is.

- A string may be a single string or an array of variants; the game picks one
  with `World::rng`, never `rand()`, so replays stay identical.
- Write `{He_She}` at the start of a sentence, `{he_she}` elsewhere.
- No line over 220 characters; achievement descriptions under 110 **(checked)**.
- No years written as numbers in templates: use `{year}`, `{born}`, `{died}`.
  The look is a blend of modern with 80s and 90s; the calendar never decides the era.

### Translation-safe text (NAR-13, LOC audit)

Localization extracts every string to a table, turns the pronoun tokens into a
three-form gender argument (he / she / they) and lets translators reorder the
sentence. The sim's renderer (`Sim/Private/NarrativeText.cpp`, `expandText`) only
knows the tokens above: no `|gender(...)`, no `|plural(...)`. So write:

- **No verb that agrees with a pronoun token.** Not `{He_She} was`, `{he_she} is`,
  `{He_She}'s`, `{he_she} knows`. Use the name (`{first} was`), the object or
  possessive (`The river took {him_her}`, `before {his_her} birth`), plain past tense
  (`{He_She} died`, `{He_She} left`), or drop the subject (`Survived by {child}.`).
  `{he_she}'d` is fine.
- **No number token followed by a noun that inflects** (`{gap} years`, `{children_count} children`).
  Say `made it to {age}`, `aged {age}`, or drop the count. The time-skip cards
  (`{gap} years later`) wait on a plural form in Sim (see `Docs/Studios/narrative-localization.md`).
- **No article or plural glued to a name.** Not `a {surname}` or `the {surname}s`:
  write `somebody from the {surname} family`, `the {surname} family`, `any {surname}`.
- **Prefer the full verb to a contraction on a name** (`{first} is expecting`, not `{first}'s expecting`).
  A possessive (`{first}'s house`) is allowed; prefer `of`/`from` when it reads as well.
- **No ALL-CAPS line with a token in it**: names render in mixed case. Write
  headlines and stones in headline/sentence case; the UI may upper-case the whole
  line (`ETextTransformPolicy::ToUpper`).

## Rating rule (checked)

Rating is M. Intimacy is **off-screen and never described**, in the game and in
anything public (store page, trailers, achievement names and descriptions).
Only its outcomes appear: a pregnancy, a scandal, jealousy, "they left together".
The validator scans every file for a banned-word list; fix the line, do not
add exceptions. Death, grief, violence, cruelty, drink and swearing are allowed
at an M level, written plainly and never for shock alone.

**Suicide (checked):** for `DeathKind::Suicide`, text says "died by suicide" and never names or hints at a method, matching the sim (f652b51). `{cause}` templates are never used for that death; each bank has its own `bySuicide` lines (`gossip.json`, `legacy_templates.json` `self_chosen`, `ui_strings.json` `death_card_suicide`).

## Facts and significance

Content that creates something the town can remember names a `factKind` from
`ih::FactKind` (`Birth`, `Death`, `Bond`, `Breakup`, `Wedding`, `Conception`,
`Sabotage`, `Insult`, `Friendship`, `Feud`, `MovedIn`, `MovedOut`, `Building`,
`Diary`, `Slip`, `Town`, `Achievement`, `Reincarnation`, `Killing`, `Omen`) **(checked)**, and a
`significance` from 0 to 1. Rough scale, matching the sim:

| Significance | Example | What it means |
|---|---|---|
| 0.1 to 0.25 | a friendship, a pregnancy announced | gossip for a week |
| 0.3 to 0.45 | moving house, an enemy made | remembered by those involved |
| 0.5 to 0.65 | a couple, a break-up, a wedding | makes the paper (sim prints >= 0.5) |
| 0.7 to 0.9 | a fire, a scandal, a death by violence | resists fading, told to grandchildren |
| 1.0 | the town's founding, its end | never fades |

## Effects vocabulary

Effects are written against the sim's existing fields so a programmer can map
them one to one. Allowed effect keys **(checked)**:

`affinity`, `familiarity`, `romance` (directed opinion deltas, target to actor
unless `"dir": "both"`), `uncanny`, `wealth`, `education`, `culture.trust`,
`culture.romance`, `culture.prosperity`, `culture.fear`, `culture.memory`,
`buildingCondition`, `fact` (creates a fact: `{factKind, significance, text}`),
`record` (creates a record: `{recordKind, template}`), `learn` (inks facts for
the actor), `achievementProgress`, `unlock` (a rare event or loop hint).

## Extra trigger fields

- `alsoStages`: a life event that may also fire in the listed stages.
- `risk` on a choice: `{ "cause": "Fall", "chancePerUse": 0..1 }`, where `cause` is a real sim cause string (`Car accident`, `Fall`, `Drowning`, `Fire`). Rolled with `World::rng`; a death from it is never counted as suicide.
- `pastLife: true`: needs Soul data, so it never rolls in a soul's first life.

## Death pseudo-stage

`life_events.json` uses `"stage": "Death"` for dying moments, selected by `Person::causeOfDeath` (exact string, or prefix `Killed by `). It is not an `ih::LifeStage`.

## Signs: `almanacOmens` and `simOmen` (checked)

`rare_events.json` `almanacOmens.omens` lists the sim's omens (`RebirthChoiceConfig::omenPool`
in `Sim/Public/ItsHistory/Config.h`): the same `id`, `kind` and `param`, in the same order.
Each has `pastLife` (true exactly for `past_headstone`, `past_record`, `past_story`,
`home_again`), `simTest`, `almanac` (the Almanac's line, at most 90 chars), `dream`, 2 or 3
`echoes` on `rules.signs.channels`, `hints`, `clearWhen`, `clear` and `met`. `almanac`, `met`,
echo and hint text are kept by the town, so they never name reincarnation.

`hints` feeds GPL-05's Signs screen (`FIHSignView::HintText`): `{ "faint": [ {"channel",
"text"}, ... ], "strong": [ ... ] }`, at least 2 lines in each, channels from
`rules.signs.channels`, each line at most 110 chars, no tokens. `faint` plays when the
character is a little way toward the Sign (an oblique nudge), `strong` when close (clearer,
still in-world); the `met` line is the peak. Hints and echoes play whether or not the
Almanac has been read; only the `clear` line needs it read. Past-life hints point at the
place or thing, never at "your old" anything.

Every pool event in `events` carries `simOmen`: `{ "omen": <sim omen id or null>, "relation":
"none" | "implies" | "related", "note" }`. `implies`: earning the event also meets that sim
omen. `related`: same theme, doesn't meet it. The sim deals only its omen pool, so every pool
event's `simStatus` is `needs_sim`. `sim/marrow-falls.config.json` must keep the sim's ids,
kinds and params.

## Achievement grant rules (checked)

An achievement may carry `"grant": [ { "hook": H, "when": [C, ...] } ]`. The sim checks
every rule at its hook and grants the achievement the first time all of a rule's
conditions hold; each achievement is granted once per soul. Hooks: `yearly`, `death`,
`incarnation`, `birth`, `readRecord`, `visitHeadstone`, `actOnPastLife`, `hearStory`.
Conditions use the life-event director's grammar (`Docs/SIMULATION.md`, "Narrative
content"). There is no arithmetic: write `a >= 5 or b >= 5`. The validator checks the shape.

At every hook `self` is the soul's current incarnation. The `death` hook runs before the
soul lets go of the dead (`onPlayerDeath`), so `self` is still the person who died and
`soul.life` still holds that life's counters. Every `yearly` rule starts with
`self.present`, because the year turns during the gap between lives too.

Three grammar additions the rules need beyond today's director: a general `x in <set>`
(today only two fixed forms parse); bare words compared as text for `record.kind`
(`Diary`, `Newspaper`) and `building(...).stage` (`EmptyLot`) as they already are for
`cause` and `deathKind`; and `building(town_hall)` alongside `building(self.household.home)`.

Values the rules use beyond what life events use. Sim exposes these; the loader
reports any rule it can't compile:

| Value | Where | Meaning |
|---|---|---|
| `soul.life.X`, `soul.ledger.X` | any hook | `Soul::life` / `Soul::ledger` counters that exist today (`bondsPrevented`, `bondsBroken`, `sabotages`, `childrenTotal`, `slips`) |
| `soul.life.factsTold`, `soul.life.factsInked`, `soul.life.peakWealthRank` | any hook | agreed with Sim 2026-12-16 (rank 1 = richest household) |
| `soul.life.feuds`, `soul.life.friendships`, `soul.life.omensMet`, `soul.ledger.choicesUnlocked` | any hook | further counters, requested for Lock Your Doors, Nobody Locks Anything, Forgot by Breakfast and Superstitious |
| `soul.livingPastFacts` | `death` | past-life facts the soul holds about people alive now (Poker Face) |
| `soul.rebirthChoiceUnlocked`, `soul.lastBirthChosen` | any hook | the `Soul` flags of the same names |
| `soul.pastSelves`, `soul.pastSelves.descendants` | any hook (sets, for `in`) | `Soul::incarnations` except the current one; their descendants (depth 8) |
| `soul.homes.lost` | any hook | homes in `Soul::homes` whose `HomeRef::incarnation` is a past self and that are now `EmptyLot` |
| `soul.loopStreak`, `soul.loopsFired.count` | any hook | own_father/own_mother on consecutive lives; distinct causal loops fired this run |
| `town.population`, `building(town_hall).stage` | any hook | population after this death; Town Hall's building stage |
| `self.friends.count` | any hook | living contacts above `social.friendThreshold` affinity both ways |
| `self.headstone.ownEpitaph` | `death` | the stone carries the epitaph this person wrote (needs epitaphs) |
| `record.kind`, `.author`, `.subject`, `.defaced`, `record.mentionsPastSelf` (a newspaper fact's actors include a past self), `record.subject.yearsSinceBirth`, `record.subject.birthdayThisSeason` (a number: which birthday of the subject falls in the current season, the length of one played day; 0 if none) | `readRecord`, `visitHeadstone` | the record read or the stone visited |
| `story.subject`, `story.tellerIsSubjectsChild` | `hearStory` | the story heard; whether its teller is a child of its subject |
| `act.witnesses` | `actOnPastLife` | how many saw the slip |
| `birth.parentMemoryOfPastSelf` | `incarnation` | the lowest impression either parent holds of a past self |
| `soul.life.matchesMade`, `soul.life.recordsCorrected` (and `soul.ledger.`) | any hook | couples the player introduced (`PlayerApi::introduce`) who married while that life lasted; wrong stories about a past self answered by telling the teller a fact about that self the player read (QA-19) |
| `self.business.growth` | any hook | population now / population the day the player started the business (`PlayerApi::startBusiness`), best open one; 0 if none (QA-19) |
| `self.friends.pastEnemies`, `self.enemies.pastEnemies` | any hook | living people in `Soul::pastEnemies` who are now friends both ways / at or below `social.enemyThreshold` in self's eyes (QA-19) |
| `birth.attendant.family == <name>`, `birth.attendantRemembersPastSelf` | `incarnation` | who attended self's birth (a clinic worker, else the eldest grown-up of `narrative.midwifeFamily`, else the mother's mother) and whether they hold a memory of a past self (QA-19) |

## Exceptions to strict JSON

`sim/*.config.json` files are sim config overrides and follow the sim's format, which allows `//` comments. They are not read by Unreal.

## Stages and ages

Use the sim's `ih::LifeStage`: `Infant` (0 to 3), `Child` (4 to 12),
`Adolescent` (13 to 17), `Adult` (18 to 60), `Elder` (61+). Ages come from
`Config/defaults.json` (`population.adultAge` 18, `elderAge` 61).

## Sim lines (`sim_fallbacks.json`, SIM-27)

```json
{ "schema": "its-history/narrative/sim_fallbacks@1", "credit": "Apoth/TP", "notes": "...",
  "lines": [ { "id": "fact.friends", "text": "{name} and {other} became friends", "note": "optional, for writers" } ] }
```

- Owner: Narrative. The sim wrote the first version with its built-in English, word for word.
- Each line is string table row `Narrative_SimFallbacks/<id>`. A fact or record keeps that id and its
  arguments (`Fact::ref`, `Record::ref`), so the game can show it again in any language.
- `id`: dotted lowercase keys, `fact.*`, `record.*`, `epitaph.*` **(checked)**. Ids are the sim's:
  rename one only together with Sim.
- Tokens are the names of the arguments the sim fills **(checked against the list below)**. A line may
  drop a token, but a token the sim doesn't fill for that line makes the sim use its built-in English.
- Lists: `{people}`, `{streets}`, `{features}` are lists (args `people.0`, `people.1`, ... and a Number
  `people_count`). In English they read "a, b and c".
- Sim tokens: name, other, third, mother, father, child, namesake, ancestor, past, testator (people);
  place (a building, landmark or dare place); people, streets, features (lists); family, event,
  achievement, loop, cause (names and ids); year, born, died (years); age (a number); fact (another
  fact's text); epitaph (an `epitaph.*` line); relation (a `relation.*` line).
- Gender (SIM-28): `{name_g}|gender(his,her,their)` picks a form by the gender of the person arg `name`
  (masculine, feminine, neuter; always write all three). Any `<person>_g` works the same way.
  omen (one Sign's Almanac line, row `Narrative_RareEvents/almanacOmens.omens.<id>.almanac`); omens
  (a list of them). `{omens:bullets}` writes a list one item per line after "- " (the Almanac page; the
  Signs screen reads those lines). Config.h omenPool text must equal rare_events.json `almanac` text.
- Rewording a line changes only text: the state hash and QA's expected runs don't read it.

