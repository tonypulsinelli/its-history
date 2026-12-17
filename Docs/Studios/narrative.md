# Narrative studio: writer's guide

*It's History*, a game by **Apoth/TP**.

The Narrative studio owns `Data/Narrative/` (see `Docs/STUDIOS.md`). Everything
the town says, remembers, carves, prints and gossips about lives there as data
the sim and Unreal both read. The format is in
[`Data/Narrative/SCHEMA.md`](../../Data/Narrative/SCHEMA.md); this page is how
to write for it.

## The files

| File | What's in it | Size |
|---|---|---|
| `town.json` | Marrow Falls: founding, 8 streets, 5 districts, 18 landmarks (each with its sim building name), 12 founding families, 7 legends seeded on day 0 | canon |
| `rare_events.json` | Player text for the sim's 10 Almanac omens (`almanacOmens`), and 36 rare events as a future pool, each saying which sim omen it meets or resembles (`simOmen`) | NAR-03 |
| `life_events.json` | 155 authored moments (145 run on the sim's director today) from infancy to death (one for every sim cause of death), 3 choices each | |
| `interactions.json` | 22 social verbs with lines per relationship band, effects, memory written, NPC free will | |
| `knowledge_gating.json` | What a new life can say and how; deflections, instincts, slips, uncanny tiers, the archivist, deja vu | |
| `legacy_templates.json` | Clerk records, the Courier (headlines, obituaries), diaries, letters, dead letters, 81 epitaphs, defacements, house traces | |
| `gossip.json` | Gossip per fact kind, the story-fading ladder (hops 0 to 4+) warped by how the teller felt | |
| `achievements.json` | 55 achievements, 35 of them multi-life, with public-safe text | |
| `causal_loops.json` | 10 deterministic loops, each with 4+ hints planted in town and its reveal card | |
| `beats.json` | 127 school and work beat cards (at least 9 per band) (a deck per workplace, school split child/teen), 16 milestone scenes (one waiting on Gameplay), 5 chapter cards, 7 dare place names, for Gameplay | NAR-07 |
| `npc_lines.json` | 330 lines townsfolk say aloud: graveside condolences and memories (with age-neutral ones for a child who died), wedding congratulations, greetings by feeling, time of day and season, farewells, and replies (for NPC life) | NPC-04 ask |
| `ui_strings.json` | UI-only copy for the slice: title and credit, death card, time-skip, rebirth line and birth choice, the Almanac page and the Notebook's Signs tab, loop titles, run end | |
| `sim/marrow-falls.config.json` | A sim config override the runner loads today: the Almanac's omen lines in the game's voice | |

Check everything with `python3 Data/Narrative/tools/validate.py` before a PR, and see how a
first life reads with `python3 Data/Narrative/tools/first_life.py` ([NAR-02](narrative-first-life.md)).

## Voice

Warm, small-town, darkly funny. A dry comedy about mortality, not a tragedy.
The town is the protagonist: it remembers, misremembers, holds grudges and
mows the cemetery when it can afford to.

- **Specific beats generic.** "The clock has run eleven minutes slow since the
  lightning" beats "the old clock tower". Name the street, the brand of pie, the
  late fee.
- **Let the joke land, then the knife.** Most lines are funny. A few, placed
  well, are not: the funeral where nobody came, the child who doesn't know who
  you were.
- **The game is allowed to laugh at the player.** Achievement names and unlock
  lines are the narrator's raised eyebrow ("Extinction").
- **The 80s and 90s are texture, not a calendar.** VHS, payphones, neon and
  answering machines live next to smartphones. Never write a year as a number;
  use `{year}` (the sim prints "Year 34").
- **People talk like people.** Short sentences. Regional, not folksy. Swearing
  is fine at an M level when a person would swear.

## The hard rules

1. **Intimacy is off-screen and never described**: not in dialogue, diaries,
   gossip, achievements, store text or trailers. Write the outcome (they left
   the Undertow together; she's expecting; the Calloway wedding had an
   objection). The validator's word list is a floor, not a ceiling.
2. **You only know what you'd know.** A line a character speaks must come from
   a this-life source (lived, told, read, public record). Past-life knowledge
   shows only in the Notebook's pencil, in instinct actions, or as a slip
   (`knowledge_gating.json`).
3. **Deterministic means deterministic.** Variants are picked with the sim's
   RNG. Triggers are written as conditions the sim can test, not vibes.
4. **The credit is "Apoth/TP"**, exactly, wherever a credit appears.
5. **Mark inventions.** `"status": "decided"` only for things Apoth or Tony
   decided; everything else is `"proposal"`.
6. **Write for translation.** No verb agreeing with `{He_She}`/`{he_she}`, no
   `{gap} years`-style counts, no `a {surname}` or `{surname}s`, no ALL-CAPS
   lines with tokens. Rules and examples in `SCHEMA.md` ("Translation-safe text");
   what is still open is in [narrative-localization.md](narrative-localization.md) (NAR-13).

## How the town remembers (writing for decay)

A story about a dead person is told down the generations and loses detail on
each retelling (`gossip.json`, `ladder`). Write every memorable deed so it can
survive being half-forgotten:

- Hop 0: names and details. "Walt Hale fixed the church roof in the storm."
- Hop 1: "My granddad said Walt Hale fixed the church roof."
- Hop 2: "Somebody in our family fixed the church roof once."
- Hop 3: "The church roof's been fixed by somebody's grandfather in every storm."
- Hop 4+: superstition. "Never fix a roof in a storm unless you're a Hale."

The teller's feelings warp it: a family that hated you remembers you worse.
Strong events (a killing, a fortune, a scandal, a fire) resist fading and
have their own sturdier lines.

## Signs and the Almanac (rare events)

The creator's rule: each life has its own set of rare events; meeting them
unlocks a say in your next birth; there must be one consistent way to find
them. The sim already ships that method: **the Almanac**, a record at Town
Hall that lists this life's Signs. Reading it inks them onto the Signs page at
the back of the Notebook. A dream on the seventh birthday nudges every child
to go and look (`life_events.json`, `child_three_signs`; `town.json`,
`legend_signs`). Echoes (radio, headlines, strangers, graffiti, a wrong number
on the answering machine) sharpen a Sign once it is known.

Today the sim deals 4 omens from 10 simple kinds (8 friends at once, a mutual
enemy, marry, 3 children, live to 80, 25 diaries, and 4 past-life ones), and
meeting all of them unlocks a choice of 3 births. Their player text is
`rare_events.json` `almanacOmens`. `rare_events.json` is the richer
pool (the Falls freezing, the Rivoli showing a film nobody booked, the
noon whistle at midnight) to grow into once the sim has places, seasons
and weather.

## How players find the Signs

One method, every life: **the Almanac at Town Hall**. The sim writes each
life's four Signs there at birth (`Fate.cpp`, `drawOmens`), and the record never
decays or burns, so a player who has learned to look always finds it in the same
place with the same layout. Reading the page inks the Signs onto the Notebook's
Signs tab. Nothing else reveals a Sign.

- **The nudge.** On the seventh birthday a dream shows Town Hall and a page with
  the child's name, and nothing more (`child_three_signs`). A child who dies before
  seven, or sleeps through it, still has a page waiting.
- **Echoes are flavor.** Read or unread, the radio, the Courier, a stranger,
  a fortune cookie or a wrong number on the answering machine repeat a Sign in
  other words. They sharpen it and often point back to "the big book at Town Hall";
  they never reveal one on their own. Only the clear line waits for the page to be read.
- **Hints** (`almanacOmens.*.hints`, GPL-05's Signs screen): `faint` lines when the
  character is a little way toward a Sign, `strong` when close; the `met` line is the
  peak. In-world like echoes, and played whether or not the page has been read.
- **The clear line** is the Notebook's plain instruction near the end ("Live to
  eighty. You're 76."). Past-life Signs get theirs in the Notebook only, which the
  town never sees.
- **All or nothing** (Tony). Every Sign met unlocks a choice of three births; three
  of four is a random birth. A met Sign stays met for the rest of that life.
- **Past-life Signs** (own_grave, own_hand, own_name, old_roof) never appear in a
  soul's first life, and later only when there is something to find.

What the sim does differently from the pool's proposal: it counts a Sign even if
the Almanac was never read (reading changes what the player knows, not what
counts), and it can deal the same Sign two lives running.

## Adding content

1. Pick the file. Copy a neighboring entry; keep its keys.
2. Give it a new snake_case `id`. Use only the `{tokens}` in the schema.
3. Write 2 to 4 variants for any line players will see more than once.
4. Write the trigger and effects against sim fields (`SCHEMA.md`, "Effects").
5. Set `simStatus`; if it needs the sim, say exactly what in `simNeeds`.
6. Run the validator. Open a PR with a card id from the studio board.

## What Narrative needs from Sim

Requests go to Sim through the production lead, never as edits to `Sim/`.
Most content works the moment these exist; until then it is marked `partial`
or `needs_sim` with the precise need.

| # | Request | Unlocks |
|---|---|---|
| 1 | **Text banks** (agreed, follow-up sim PR after this merges): load `legacy_templates.json` and `gossip.json` and pick variants with `World::rng`, instead of the strings hard-coded in `Legacy.cpp`, `Life.cpp`, `Social.cpp`, `Town.cpp` and `PlayerApi::tellStory`. Fill `[[slot]]` composition first, then `{tokens}`. | Every record, headstone, obituary, newspaper and story text |
| 2 | **Life-event director** (agreed, same follow-up): read `life_events.json` triggers once a week per eligible person, roll by weight and cooldown, apply choice effects; NPCs choose by traits, the player through `PlayerAgent`. | 86 life events |
| 3 | **Player verbs** for the 14 interactions marked `needs_sim` (talk, joke, argue, comfort, spread_rumor, introduce, apologize, reminisce, propose, break_up, ask_out, invite_home, threaten, forgive). `break_up` can wrap the internal `breakBond`. | The full social verb set |
| 4 | **Places and presence**: `PlayerApi::visit(landmarkId)`, and the landmarks that aren't sim buildings (the Falls, St. Agnes, the Rivoli, the Undertow, Quarry Lake, the water tower, the mall, the Iron Bridge). | Most rare events and location-bound life events |
| 5 | **Seasons and a seeded weather stream** (freezes, storms, floods), and town calendar events (Founders' Day, the Pike Derby, graduation). | Weather and festival events |
| 6 | **Wills and epitaphs**: `writeWill(clauses)`, `writeEpitaph` (elder), inheritance targeting, and a `Will` RecordKind read aloud at death. The text is ready: `legacy_templates.json` `templates.Will` (9 clause ids; `first_child_born_in_house` is the Your Own Heir clause, matching `simRule.requires.will`). Built in #74 (SIM-07). | Your Own Heir, self-chosen epitaphs |
| 7 | **Haunting**: weight rebirth into a sworn enemy's household (SIM-07), keep that person on the Soul and give events a cast for them ("the one a past incarnation died hating"); `soul.lastCausalRule == <rule>`, `soul.previous.will.legible`, `soul.previous.will.has(clause, other)`; the Next of Kin loop also needs a `requiredCause` prefix match ("Killed by "). The scenes are written (NAR-10: 5 `pl_heir_*`, 6 `pl_haunt_*` events; 2 heir scenes run today, and `elder_write_will` already offers the heir clause). | Haunting, Next of Kin loop |
| 8 | **Death kinds**: done on sim-core. `causeKeys` now selects by `Person::deathKind`, then by cause string. Your Own Mother stays a death in childbirth (`requiredDeathKind: "childbirth"`); widening it to any death on the birth day is a question with Tony. | Your Own Mother (implemented) |
| 9 | **Founding family leans**: apply `town.json` `foundingFamilies[].lean` as small trait nudges when a founding household takes that surname. | Family character across generations |
| 10 | **Streets as data**: the six street names are hard-coded in `Life.cpp`; Wren Street (the art boards' street) isn't one of them. | Wren Street houses |
| 11 | **Achievement grants**: done (#48 runs the `grant` rules in `achievements.json`). | 38 rules live |

## Conditions the life-event director should add (ranked)

From `its_history_runner --narrative Data/Narrative --narrative-report` on
SIM-09: 46 of 91 life events run; these are what the other 45 wait on, most
wanted first.

| Rank | Condition | Events | Cost guess |
|---|---|---|---|
| 1 | **Past-self checks**: `other.memoryOf(soul.previous)` (impression, existence), a past incarnation's headstone or records (`Record::subject in soul.incarnations`), `soul.previous.headstone.legible`, walking past a building in `soul.homes`, "other was partner of soul.previous", living descendants | 11 | Medium. This is the game's core fantasy: the town remembering you |
| 2 | **Places**: `landmark(<id>).exists / .open / .stage` for the landmarks that aren't sim buildings (St. Agnes, the Falls, the mall, the Rivoli, the Quarry, the Iron Bridge, the Undertow, the Main Street payphone) | 10 | Medium: a small landmark table with state |
| 3 | **Workplaces by landmark id**: `workplace(<landmark>).open`, `!workplace(self.workplace).open`, `self.workplace == <landmark>` (map through `town.json` `simName`) | 5 | Cheap: `Building::open` exists |
| 4 | **Casts**: "a grandchild", "the killer" (`Person::killedBy`) | 2 | Cheap |
| 5 | **Set predicates**: `any(...)` / `count(...)` over household, children or classmates, `knows(fact)`, recent facts by kind about self | 5 | Medium |
| 6 | **Town calendar and weddings**: Founders' Day, the Pike Derby, a wedding scheduled, attending someone's wedding | 4 | Medium |
| 7 | **Household state**: a pet, parents away, a family moved in next door | 3 | Cheap to medium |
| 8 | **Streets**: `self.household.home on <street>` | 2 | Cheap once streets are data |
| 9 | **Weather and places in peril**: a seeded storm; someone drowning at the Quarry | 2 | Medium |
| 10 | **Risk provenance**: "this death followed a player-chosen risk" | 1 | Cheap |

Content-side notes for SIM-09: `adult_baby_born` (`fact.Birth with self as parent today`) never fired for the player in 12 test lives,
because a same-day condition rarely meets the weekly roll; it needs a parent-scoped window ("a child of
self born within N days"). A household window would wrongly catch a parent's new baby. `elder_widowed` needs the late partner cast after `Person::partner`
is cleared; `adult_courier_year_review` needs `self.workplace == newspaper`. Both are sim-side.

## Pacing and achievement reachability (QA-05, QA-06)

**Pacing.** Measured with `its_history_runner --verbose --narrative Data/Narrative` over
90 lives (seeds 1 to 15, policies family and mixed, 3 lives each), counting the
player's life-event moments. Before this pass, with the director live, the median
longest quiet stretch was 18.5 years, almost all of it between ages 40 and 80.
18 new events for the middle and late years (fence lines, old friends drifting,
anniversaries, jury duty, the Co-op bench, a long winter alone) use only
conditions the director already parses. Three events that came back every two or three years
have longer cooldowns, and ten of the new adult events carry on into old age. After: **a median of 61 moments a life, and a median longest
quiet stretch of 6 years** (about 1.3 real hours at Standard). The knob for overall
density is Sim's `narrative.playerEventChancePerWeek`; per-event `cooldownYears`
keep any one moment from repeating.

**Achievements.** QA found 42 of 55 never earned. Grouped by what unblocks them, cheapest first:

| Group | Achievements | What the sim needs |
|---|---|---|
| A. Grant hooks only: the data already exists | It Went Red, Nobody Dates Here Anymore, Lock Your Doors, Nobody Locks Anything, Allegedly, Dear Me, Somebody Had Opinions, Front Page, Keeping It in the Family, Condemned, How Did You Know That?, Hearsay, Still Here, Long Table, Wrecking Ball, Everybody's Cousin, Paying Attention, Picky, Superstitious, Forgot by Breakfast, Wrong Door, Family Tradition, Full Circle, *Happy Birthday, Me*, In Your Own Words (once the chosen epitaph reaches the stone) | One rule table: "grant X when condition C holds at hook H" (hooks: yearly, death, incarnation, birth, readRecord, visitHeadstone, actOnPastLife, hearStory), conditions in the director's grammar. Then Narrative owns the rules in `achievements.json` instead of Sim hand-writing 25 checks |
| B. Per-life counters | Kettle Black (50 told facts), Due Diligence (20 facts inked from pencil), Poker Face (no slips while holding 10+ facts about the living), Easy Come (peak wealth rank) | Four counters on `Soul::life`; then group A's rule table grants them |
| C. Past-life enemies on the Soul | Some Things Never Change, Water Under the Bridge, Setting the Record Straight | Keep past incarnations' sworn-enemy ids (and the teller of a wrong story) on the Soul |
| D. Wills and loops (SIM-07 and the causal rule system) | Your Own Heir, Haunting, Family Resemblance, The Same Name, Return to Sender, Came Up Laughing | Wills; enemy-household and killer-descendant birth weighting; a naming hook; `gapFrom` and `fixedGapYears` rules; place of death |
| E. New systems | Boom Town (player businesses), *Cupid, Unlicensed* (an introduce verb), Nana Bell Knew (birth attendants) | Later milestones; fine to stay unearned for the slice |
| F. Rare by design | Your Own Grandchild | Implemented; needs a player who dies on a grandchild's birth day. QA's policies never try it |

Recommendation: group A plus B as one Sim card. That alone makes 29 more achievements earnable.

Sim agreed the rule format (2026-12-16). The 29 rules for groups A and B are written as `grant`
arrays in `achievements.json`; `SCHEMA.md` ("Achievement grant rules") lists every value they
read, so Sim can expose them. Narrative owns the rules from here: tune a threshold in the data,
not in C++.

Narrative's own calls while writing them: Easy Come means one of the five richest households
(`peakWealthRank <= 5`) rather than the top tenth, so it doesn't get harder as the town grows;
Nobody Dates Here Anymore and Lock Your Doors count either kind of deed to five, not their sum,
because rules can't add. Sim doesn't need `slipsWhileKnowing`: Poker Face reads `soul.life.slips`
and `soul.livingPastFacts` at death.

After Sim's engine (#48): Full Circle needs three distinct loops, not five, because only three
loops run by default; raise it to five when wills, Haunting and Marrow's Bet land. Happy
Birthday, Me counts a visit in the sim season (91 days; a played day is now a whole year, GPL-14) that holds the hundredth birthday,
because an exact-day test would almost never line up; it needs `record.subject.birthdayThisSeason == 100`
(which birthday falls this season, 0 if none).

## Beat cards (NAR-07)

A beat is the one small choice the player makes each played day at school or work. Write it as
a situation in a sentence or two, then 2 or 3 choices that are all defensible: the "right"
answer should never be obvious from the performance number. Performance stays within
-0.06..0.08 (the stance carries the played day, one year of life); a moodlet makes the choice felt. Results are one
line, and the funny ones should land on the last word. `pastLife` cards are the uncanny ones:
the player knows something they shouldn't, and the card never says why. Check every card against
the ladder title at each level it can be dealt: a Dishwasher can't book the band, and a Foreman
is never told to fetch the foreman. Gate with `minLevel`/`maxLevel`.

Gameplay never repeats a card within 8 played days, so every band (school child, school teen,
each job level 1-5) needs at least 9 first-life cards; the validator enforces it. A job deck
still meets up to 160 work days in a life, so keep growing decks toward about 20 per band.

## The first life in a seeded run (NAR-02)

[`narrative-first-life.md`](narrative-first-life.md) reads the slice's first life as a player
gets it (seed 1, Kyle Ives) and covers seeds 1-20: life events per stage, quiet stretches,
repeats, and the gaps to write next. Re-run it after adding life events:

    python3 Data/Narrative/tools/first_life.py --seeds 20 --check

`--check` fails a life with an empty stage, more than 8 quiet years, or one event over 4
fires. Today every stage is covered and no gap passes 7 years, but 18 of 20 lives fail on
Adult repeats (`adult_good_year`, `adult_anniversary`, `adult_try_for_a_baby`, ...), every
life opens with the same 3 infant moments, and ages 18-25 are the quietest stretch in 12 of 20.
Beat cards don't show in a headless run yet (no tool deals from `beats.json`).

## Decided

- **"Came Up Laughing" (Marrow's Bet) stays** (Tony, decision card, 2026-12-16): dying at the Falls on a witnessed dare fixes the gap at 26 years. A dare is risk, never suicide; going over alone on purpose is not a dare.

- **Signs are all or nothing** (Tony, 2026-12-16): meet every Sign in the Almanac to choose your next birth; fewer gives a random birth.

## Decisions waiting on Tony or Apoth


- **A bar as a workplace.** The sim swapped its Tavern for a Diner (Lucky's).
  The Undertow is still in town as a landmark; whether bartending is a job is
  a Sim call.
