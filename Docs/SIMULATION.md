# How the simulation works

The design bible ("It's History: Game design bible") is the source of truth for
rules. This document says how the core implements them and where to change them.

## The clock

One `Simulation::step()` is one week. A year is 52 weeks of 7 days (364 days),
so weekly and yearly systems line up exactly. The same step runs during the
player's life and during the time-skip between lives: the gap is not a separate
statistical model, it is the same town living on without the player. An 80-year
gap on a town of about 200 people takes well under a second (budget: 30 s).

Order inside a week: births and deaths → the player's turn → social life
(meetings, gossip, courtship, bonds, conception) → wages and school →
building decay and repair → dead-letter delivery → the afterlife. Once a year:
weddings, jobs, housing, migration, memory fading and storytelling, record decay,
the newspaper, town culture, achievements.

## Systems (Sim/Private)

| File | What it owns |
|---|---|
| `Life.cpp` | Founding the town, traits (inherited from parents and the town's culture), births, mortality (Gompertz curve + infant and childbirth risk), death. |
| `Social.cpp` | Who meets whom (household, classmates, coworkers, neighbors, singles seeking someone), directed opinions (affinity, familiarity, romance), friendships and feuds, gossip, courtship, pair bonds, break-ups, weddings, conception. |
| `Town.cpp` | Households and houses, deeds, jobs, school, wages and the treasury, building condition stages (well kept → worn → shabby → derelict → ruin → empty lot), rebuilding, immigration and emigration. |
| `Legacy.cpp` | What survives a person: memories in other minds, stories told to children (fading and warping each retelling), death and marriage records, headstones (only on some paths; defaced if hated), estates, the newspaper, record decay, dead letters. |
| `Afterlife.cpp` | The gap roll (weighted buckets, pulled shorter by unfinished threads), choosing which pregnancy the soul is born into (descendants and families who remember you weigh more), and causal loops. |
| `Fate.cpp` | Town culture (trust, romance, prosperity, fear, memory), achievements, extinction. |
| `Simulation.cpp` | The public facade and `PlayerApi`, the player's verbs. |

## The player

The game (or the headless runner) implements `PlayerAgent`:

- `takeTurn(PlayerApi&)` once a week: social verbs (`befriend`, `insult`,
  `flirt`, `sabotage`, `tellFact`) cost one of `player.actionsPerWeek`; life
  verbs (`writeDiary`, `writeDeadLetter`, `readRecord`, `hearStory`,
  `hearStoryFrom`, `visitHeadstone`, `actOnPastLife`, `die`).
- `die(cause, bySuicide)`: the engine decides which deliberate deaths count as
  suicide (a fatal act, versus risk or neglect). Suicide never satisfies a
  causal loop.
- `acceptsBond` and `wantsChild` answer for the player's character when the
  sim asks. NPCs decide for themselves from their traits.

## Knowledge gating

Every event is a `Fact`. Each person holds the facts they know, tagged with the
source: `Lived`, `Told`, `Read`, `PublicRecord`. A new incarnation starts with
none. The soul keeps every past life's facts as `pastLifeFacts`.

- `PlayerApi::canDiscuss(fact)` is the dialogue gate: true only for facts the
  current character holds. `tellFact` refuses anything else.
- `PlayerApi::notebook()` returns ink entries (usable) and pencil entries (past
  life only), as in the bible's Notebook.
- Reading a legible record, visiting a headstone, hearing a story or receiving a
  dead letter inks facts legitimately. Private papers in a house can only be read
  by its residents, or by anyone once it stands empty. `hearStory(teller, subject)`
  only works for someone the character has heard of in this life;
  `hearStoryFrom(teller)` lets an NPC volunteer their story, which is how a new
  life first hears of a past self.
- `echoes()` is a designer/debug view that ignores gating; the runner uses it to
  narrate, never to give the character knowledge.
- `actOnPastLife` uses a pencil fact anyway: a slip. Witnesses notice and the
  character's `uncanny` score rises ("Old Soul" at 1.0).

## Legacy and memory

When someone dies (or moves away), everyone who knew them well
(`knowledge.memoryMinFamiliarity`) keeps a `Memory`: impression, strength and the
facts it is about. Once a year people tell their strongest story to their
children and household. Each retelling keeps `storyRetention` of the strength,
drops minor details (significant facts survive) and warps the impression toward
the teller's feeling. Memories fade yearly, slower for strong feelings and big
events and in a town with a high memory culture. `hearStory` reports whether a
story contradicts the subject's real reputation ("Wrong About Me").

## Reincarnation

On the player's death the causal rules are checked first, in order. Each rule is
data (`reincarnation.causalRules`): relation to the unborn child (`parent` or
`grandparent`), the deceased's sex, a window in days before the birth, excluded
causes, an optional required cause, and whether suicide is excluded (default yes). If one holds, the soul is forced
into that child and the gap is skipped. Shipped rules: Your Own Father (die in
the last 90 days of your child's pregnancy), Your Own Mother (die in
childbirth, cause "Childbirth", baby survives), Your Own Grandchild (die in the last 90 days of a
grandchild's pregnancy). Designers can add or disable rules in JSON.

Otherwise the gap is rolled from `gapBuckets` (default: most rolls 15 to 40
years), shortened by up to three unfinished threads (a young child, a great
love, a sworn enemy). When the gap ends, every pregnancy due within
`birthWindowYears` is a candidate; if there are none, the sim keeps going week
by week until there is one, up to 80 years after death. With no births at all,
the run ends.

Children left with no adult in their household (parents dead or gone) are
taken in by kin (grandparents, grown siblings, aunts and uncles), or fostered by
the smallest household with a home.

## Long-term consequences

Town culture values move slowly (at most `culture.maxChangePerYear`) and drift
back toward baseline, so a culture outlives the person who made it. Fear and a
collapsing romance culture lower courtship, conception and immigration, raise
emigration, and children raised in that town inherit lower family desire.

**Extinction**: when the last resident is gone, the run ends. The achievement is
granted if the soul caused at least half of the failed pair bonds in the 60 years
before the town's last birth, at least 3 of them, and no incarnation alive in
that window had children. In testing, a dedicated saboteur policy ends the town
in one to three lives depending on the seed; a town left alone stays between
roughly 150 and 260 people for centuries.

## Achievements implemented

Extinction, Your Own Father, Your Own Mother, Your Own Grandchild, Dead Letter,
Here Lies Me, Wrong About Me, Old Soul, Home Again, Unmarked, Dynasty, Legend,
Ghost Town, Ordinary Life. Not yet: Your Own Heir and Haunting (need wills and
enemy-household birth weighting).

## Tuning

Every number is in `Sim/Public/ItsHistory/Config.h` and in
`Config/defaults.json`. Pass an override file with `--config`; it may contain
only the keys you change, unknown keys are errors, and `//` comments are
allowed. An engine passes the same JSON to `applyConfigJson`.

## Determinism

Same seed + same config + same player inputs = the same history, bit for bit.
The runner prints a `State hash` to check it. GCC and Clang produce identical
hashes. The rules that keep it that way are in `CLAUDE.md`. MSVC has not been
checked yet; do that when the UE5 module is first built on Windows.

## Unreal Engine 5 integration

`Sim/` already uses UE's module layout (`Public/`, `Private/`). The plan:

1. Copy or submodule `Sim/` into `Source/ItsHistorySim/` of the UE project and
   add an `ItsHistorySim.Build.cs` that sets `bUseRTTI = false`,
   `bEnableExceptions = false` and adds no engine dependencies beyond `Core`.
2. A thin runtime module (`ItsHistoryGame`) owns a `ih::Simulation` inside a
   `UGameInstanceSubsystem`, calls `step()` from the game clock, implements
   `PlayerAgent` from player input and free will, and forwards
   `World::onFact` and `World::onAchievement` to Blueprint events and the
   platform achievement API.
3. The time-skip runs `Simulation::resolveAfterlife()` on a worker thread behind
   the death and rebirth sequence.

Saving is not built yet: everything a save needs is in `ih::World` (plus the
RNG state), so a serializer is a contained follow-up.

## Known limits (next steps)

- Pair bonds are opposite-sex only, because bonding currently doubles as the
  reproduction model. Same-sex couples and adoption need a decoupled family model.
- No save/load serializer yet.
- No wills, inheritance targeting, Your Own Heir or Haunting loops.
- Town culture effects are first-pass numbers; the design crew should tune them
  with the runner.
