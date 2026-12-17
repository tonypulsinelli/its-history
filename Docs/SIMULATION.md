# How the simulation works

The design bible ("It's History: Game design bible") is the source of truth for
rules. This document says how the core implements them and where to change them.

## The clock

`Simulation::stepDay()` advances one day; `Simulation::step()` runs days up to
the next week boundary. A year is 52 weeks of 7 days (364 days), so daily,
weekly and yearly systems line up exactly. Births, illness and accidents are
daily (so "died on the day the child was born" is exact); everything else is
weekly or yearly. The same step runs during the
player's life and during the time-skip between lives: the gap is not a separate
statistical model, it is the same town living on without the player. An 80-year
gap on a town of about 200 people takes well under a second (budget: 30 s).

Every day: births on their due day (with childbirth risk), illness, accidents.
Order inside a week: the player's turn → omens → feuds that turn deadly → social life
(meetings, gossip, courtship, bonds, conception) → wages and school →
building decay and repair → dead-letter delivery → the afterlife. Once a year:
weddings, jobs, housing, migration, memory fading and storytelling, record decay,
the newspaper, town culture, achievements.

### Years and era

Years are counted from the town's founding and printed as "Year 34"
(`town.startYear`, `town.yearPrefix`). The setting is one blended look, modern
with 80s and 90s elements, and it does not advance with the calendar: the same
town, forever. There is no real-world date anywhere in the core.

### Life length and pace presets

A life should take 12 to 24 real hours. The core only counts days; the game
maps them to real time with `realSecondsPerSimDay(cfg, preset)`. Presets live in
`pacing.presets` (Brisk 12 h, Standard 18 h, Unhurried 24 h, each for a
`pacing.referenceLifeYears` = 80-year life). A fourth preset, **Demo** (SIM-05,
0.625 h = 37.5 real minutes of *sim clock* per 80-year life), is for the M1
demo. It is not on the new-run screen. Two things are outside the sim: the
game must be able to pick it by name (EIHLifePreset knows three presets today),
and Gameplay's dawn cards and beats add real seconds that don't scale with pace
(Libs/Gameplay's model puts an 80-year Demo life at about 1.9 h with them), so
the demo build must shorten or skip them to land at 30-45 minutes. `its_history_runner --pace
Demo` prints each life's real length at a preset and what a sim day cost against
its budget (seed 1: lives of 43, 33, 27 and 7 minutes; 0.12 ms per sim day,
about 650x headroom). How long a given life really lasts then depends on how it
is lived:

- **Disease propensity**: every person has a `frailty` trait (inherited). Yearly
  illness risk is the Gompertz curve × (1 + `health.frailtyEffect` × (frailty − 0.5)).
- **Medicine**: risk × (1 − `health.medicineEffect` × use). NPCs use medicine by
  conscientiousness, much less while the clinic is closed; the player calls
  `PlayerApi::takeMedicine()`, which covers `health.playerMedicineDays`.
- **Accidents**: car accident, fall, drowning, fire. A share
  (`accidentCausedByOtherShare`) is caused by someone the victim knows, and the
  town learns who.
- **Killings**: a feud where both sides' affinity is below
  `health.violenceThreshold` can end in a killing, more likely in a fearful town
  and with an unkind killer. The player's character never kills on its own.
  Killings are public facts and scandal for the killer.

## Systems (Sim/Private)

| File | What it owns |
|---|---|
| `Life.cpp` | Founding the town, traits (inherited from parents and the town's culture), daily births, illness (Gompertz curve, infant and childbirth risk, frailty, medicine), accidents, killings, death. |
| `Social.cpp` | Who meets whom (household, classmates, coworkers, neighbors, singles seeking someone), directed opinions (affinity, familiarity, romance), friendships and feuds, gossip, courtship, pair bonds, break-ups, weddings, conception. |
| `Town.cpp` | Households and houses, deeds, jobs, school, wages and the treasury, building condition stages (well kept → worn → shabby → derelict → ruin → empty lot), rebuilding, immigration and emigration. |
| `Legacy.cpp` | What survives a person: memories in other minds, stories told to children (fading and warping each retelling), death and marriage records, headstones (only on some paths; defaced if hated), estates, the newspaper, record decay, dead letters. |
| `Afterlife.cpp` | The gap roll (weighted buckets, pulled shorter by unfinished threads), choosing which pregnancy the soul is born into (descendants and families who remember you weigh more), the omen-unlocked choice of birth, and causal loops. |
| `Fate.cpp` | Town culture (trust, romance, prosperity, fear, memory), achievements, extinction, omens and the Almanac. |
| `NarrativeText.cpp` | Renders records, headstones, the newspaper, stories and gossip from narrative's text banks (`Data/Narrative/legacy_templates.json`, `gossip.json`), with plain fallback text when none are loaded. |
| `NarrativeEvents.cpp` | The life-event director: compiles `life_events.json` conditions, casts, effects and choices, and fires moments weekly and at death. |
| `Likeness.cpp` | Family resemblance at birth and past-life recognition, from the game layer's `World::likeness` hook. |
| `Save.cpp`, `SaveIO.h` | Save files: one `io()` per type writes and reads the whole world, exact to the bit. |
| `Json.h` | The small JSON reader shared by config and narrative loading. |
| `Simulation.cpp` | The public facade and `PlayerApi`, the player's verbs. |

## The player

The game (or the headless runner) implements `PlayerAgent`:

- `takeTurn(PlayerApi&)` once a week: social verbs (`befriend`, `insult`,
  `flirt`, `sabotage`, `tellFact`) cost one of `player.actionsPerWeek`; life
  verbs (`writeDiary`, `writeDeadLetter`, `readRecord`, `hearStory`,
  `hearStoryFrom`, `visitHeadstone`, `actOnPastLife`, `die`).
- `takeRisk(what)`: do something dangerous, a dare at `health.plainRiskDanger`
  (0.6: about 5%). The sim rolls it; if it goes wrong it is an accident, which a
  causal loop accepts. After any risk the next is refused for
  `health.riskCooldownDays` (91, one season; Tony, 2026-12-16: lower odds and a
  cooldown, so death on demand isn't available). A same-day loop now has to be
  courted with luck and timing, not repetition.
- `die(cause, bySuicide)`: for a death the game has already decided. A death
  the player chose must be reported as suicide, and suicide never satisfies a
  causal loop. It can never be a death in childbirth, which only the sim decides.
- `takeMedicine()` keeps the character on medicine for a year.
- `chooseBirth(world, mothers)` is only called when this life's omens were all
  met (see below).
- `onDay(PlayerApi&)` runs every day, for acts that must land on an exact day.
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

### Wills and epitaphs (SIM-07)

`PlayerApi::writeWill(clauses)` files a will at Town Hall (`RecordKind::Will`)
for an adult. Each `WillClause` is a clause id from Narrative's
`templates.Will` plus its own beneficiary: `house_to_person`,
`savings_to_person`, `to_enemy_nothing` and `keepsake` need a living person
other than the testator; the rest take nobody. The sim refuses unknown or
repeated ids, clauses whose need isn't met (a home for the two house clauses, a
living child for `savings_split`, an Elder with an epitaph for
`epitaph_request`) and contradicting pairs (both house clauses, or both savings
clauses). Writing costs an action; writing again replaces the will (the older
paper stays in the archive). A house clause names the home the will was written
in; if they die living somewhere else, that clause is void. With the text banks the will is written from the
template, each clause's `{other}` its own beneficiary; player words (the
epitaph) are inserted last, in one pass, so braces or slot markers in them are
never read as template text.

At death, if the will at Town Hall is still legible, it is read aloud: a fact
(the reading's opening and each clause's reaction) that the household, kin and
every beneficiary witness, and that is added to the will record. The estate is
the testator's share of the household's money (wealth divided by members):
`town_bequest` gives `legacy.willTownBequestShare` of it to the town;
`savings_to_person` moves the rest to the beneficiary's household;
`savings_split` divides it between the living children's households (a child at
home keeps their share in the house); `house_to_person` moves the beneficiary's
household into the house if the testator lived alone (otherwise the family keeps
living there); `keepsake` makes the beneficiary's memory of the testator at
least `legacy.willKeepsakeStrength` strong and `willKeepsakeWarmth` fonder;
`to_enemy_nothing` makes it `willSnubImpression` colder. `no_fuss` and
`epitaph_request` are words only. Whatever the will leaves in the household
follows the old rule (children share it if the household dies with them).

`PlayerApi::writeEpitaph(text)` (Elders only, not blank, at most
`legacy.maxEpitaphChars`) sets `Person::epitaph`; a stone is then always carved
with those words. `Person::homeAtDeath` records the home a person died in.

## Reincarnation

On the player's death the causal rules are checked first, in order. Each rule is
data (`reincarnation.causalRules`): relation to the unborn child (`parent` or
`grandparent`), the deceased's sex, a window in days before the birth, excluded
causes, an optional required death kind, and whether suicide is excluded (default yes). If one holds, the soul is forced
into that child and the gap is skipped. Shipped rules (window 0 days, as Apoth set it): Your Own
Father (die on the day your child is born, or on its due day just before the
birth), Your Own Mother (die in childbirth, as the sim decides it: death kind "childbirth", baby survives),
Your Own Grandchild (die on a grandchild's birth day). A loop always skips the
gap. Designers can add or disable rules in JSON.

**Your Own Heir** (relation `born_in_house`, Narrative's `loop_your_own_heir`):
the will has `first_child_born_in_house`, is still legible, and kin of the
deceased (a descendant, the widowed spouse or a sibling) still live in the home
they died in. The plan keeps the house (`RebirthPlan::heirHouse`) and waits.
The will keeps the house in the family: if its last resident leaves (or the
testator lived alone), the testator's nearest kin household moves in (children,
then grandchildren and further down to `reincarnation.heirKinDepth`
generations, then siblings; a household with a woman between
`romance.fertileMinAge` and `fertileMaxAge` first). The first child born to the household living there takes the soul if it is born
at least `minGapYears` after the death and kin still hold the house; a fact and a
deed pass the house to that child. A birth there inside the minimum, or the
house emptying, leaving the family or becoming an empty lot, or reaching
`maxGapYears`, breaks the loop: the gap is rolled as normal from the death day.
Suicide never counts.

**Haunting** (relation `enemy_household`, Narrative's `loop_haunting`): checked
after the gap roll, only if no other rule held. The deceased had a sworn enemy in
town (their own affinity at or below `social.enemyThreshold`) and the rolled gap
is at most the rule's `windowYears` (20). The soul then takes the first birth
from the end of the gap until death + 20 years where an enemy is a parent or
lives in the child's household. It holds while a child is on the way under an
enemy's roof (an enemy is a parent or lives with the mother), and otherwise only
for one `birthWindowYears` after the gap while an enemy is still in town; after
that, or once the window (capped at `maxGapYears`) closes, the ordinary birth
choice resumes on the gap already rolled. Suicide never counts.

**Family Resemblance** (relation `killer_child_or_grandchild`, Narrative's
`loop_killers_cradle`, checked before the parent loops): the deceased was killed
(DeathKind `killed`) by someone they held at or below `social.enemyThreshold`.
After the minimum gap the soul takes the first child born to the killer or to one
of the killer's children, up to the cap. It breaks back to the normal roll once
the killer is dead or gone and no child of their line is on the way.

**Return to Sender** (relation `any_birth` with `gapFrom: "dead_letter"`,
Narrative's `loop_return_to_sender`): the deceased left a sealed dead letter to
their own soul (`PlayerApi::writeDeadLetter`) due between `minGapYears` and
`maxGapYears` after the death. The soul takes the first birth on or after the
earliest such delivery day (`RebirthPlan::letter`), and the letter reaches the new
self in its first week (Dead Letter). If the letter is destroyed first, the loop
breaks to the normal roll from the death. Suicide never counts.

**The Same Name** (not a rule: it never changes which birth). At every rebirth,
if a new parent fondly remembers a past self (`sameNameMinImpression` 0.5,
`sameNameMinStrength` 0.3) whose headstone still stands legible and undefaced,
the child is named after them: first name if the sexes match, otherwise
`Person::middleName`. The most strongly remembered wins; ties go to the latest
life. A fact records it and the soul earns The Same Name.

Each death also adds that self's sworn enemies (living, affinity at or below
`social.enemyThreshold`) to `Soul::pastEnemies`, for achievements such as Some
Things Never Change and Water Under the Bridge.

Otherwise the gap is rolled from `gapBuckets` (default: most rolls 15 to 40
years), shortened by up to three unfinished threads (a young child, a great
love, a sworn enemy). When the gap ends, every pregnancy due within
`birthWindowYears` is a candidate; if there are none, the sim keeps going week
by week until there is one, up to 80 years after death. With no births at all,
the run ends. The run also ends when the player dies and nobody is left to be
born as; that last time-skip is not played. The town still plays out unseen
for up to `achievements.extinctionEpilogueYears` so that a town that is dying
can be judged for Extinction.

### Omens: choosing your next birth

Birth is random, with one conditional unlock. At each incarnation the soul is
dealt `rebirthChoice.omensPerLife` rare signs from `omenPool` (data: have 8 close
friends, a sworn enemy, marry, have 3 children, live to 80, fill 25 diary pages,
stand at your own past grave, read your own past hand, hear your own past name
in a story, live in a past home again). Signs about past lives are only dealt when
something of a past life is left to find, so every sign can come true (life 1
never gets them). The signs are always published the same way: in **the
Almanac**, a record at the town hall that never decays or burns and that the
character can read like any other record, so the player has one consistent in-game way to learn
them. When every sign has come to pass the character learns "Next time, you
choose". At the next death (if no causal loop applies), the afterlife waits up to
one birth window for `rebirthChoice.choices` expecting mothers and offers the
likeliest ones to `PlayerAgent::chooseBirth`. Unlocks are rare: with 4 omens per
life, about one life in eight for a player who works at it (the runner's family
policy), and about one in twenty-five otherwise. Its heading is neutral ("Signs for the year:"): a town record never names a reincarnation. Reading it marks each `OmenState::readInAlmanac` (SIM-26).

### How a death came about

Every death carries `Person::deathKind` (illness, old age, childbirth,
accident, killed, suicide), decided by the sim, and `Person::killedBy` when
another character caused it. Causal loops and the game's music and UI should
read these, not the cause text. For a suicide, in-world text (the death fact,
death record, newspaper) says only "died by suicide", never the method.

A dare at a place, `takeRisk(what, danger, place, daredBy)`, is remembered.
A death stores `Person::deathPlace` (the place id) and `Person::daredBy`. A
dare the player survives becomes a fact naming both. When the game names
nobody, the sim picks the player's closest living friend within
`health.dareFriendMaxAgeGap` years of their age (both ways at
`social.friendThreshold`), or nobody. Without a place, nothing is recorded.

Causal rules can also ask for `requiredCause` (a prefix of the cause),
`requiredPlace` and `requiresDareWitness` (the one who dared is still alive).
With `relation: "any_birth"` and `fixedGapYears`, the gap is exactly that long,
and the soul takes the first birth due on or after that day, with no dice and
no player choice. The default `marrows_bet` rule (Came Up Laughing) is:
a fatal dare at `the_falls` (whatever the dare's label) with a living darer,
then 26 years.

`kAllOmensMetFactText` (Types.h) is the exact text of the "every sign has
come to pass" fact. Match on it; it won't be reworded.

### Appearance seed

Every person gets a stable 64-bit `Person::seed` at creation, derived only from
the world seed and the person's id (no RNG draw), plus `mother` and `father`
ids, so the character library can rebuild inherited faces deterministically.

### Content

The core never describes sex. Courtship, bonds and "is expecting a child" are
the only facts around family life, and that is all the game should show.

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
in two to six lives, and earned Extinction on all 8 seeds tried; a town left alone stays between
roughly 150 and 260 people for centuries.

### Who "knew you" (QA-21) and big families (QA-20)

`sys::peopleWhoKnew(w, dead)` counts living kin (children, partner, household)
or, without kin, living people with a first-hand memory of the dead whose
familiarity with them is at least `legacy.unmarkedMinFamiliarity` (0.7). With
nobody like that, a headstone goes up only `legacy.headstoneUnknownChance` (0.1)
of the time, and an adult who dies that way with no stone earns **Unmarked**.
Measured with QA's hermit policy: 2 of 16 runs earn it; mixed, idle and family
players: 0 of 16.

A conception needs both partners to want a child. When the player wants one, an
NPC partner who has had all the children they wanted still goes along if their
affinity to the player is at least `romance.partnerYieldMinAffinity` (0.4), for
up to `romance.partnerYieldExtraChildren` (3) more.

## Achievements implemented

Extinction, Your Own Father, Your Own Mother, Your Own Grandchild, Dead Letter,
Here Lies Me, Wrong About Me, Old Soul, Home Again, Unmarked, Dynasty, Legend,
Ghost Town, Ordinary Life, plus every achievement narrative grants through
`achievements.json` rules (below), Your Own Heir, Came Up Laughing and Haunting.

## Tuning

Every number is in `Sim/Public/ItsHistory/Config.h` and in
`Config/defaults.json`. Pass an override file with `--config`; it may contain
only the keys you change, unknown keys are errors, and `//` comments are
allowed. An engine passes the same JSON to `applyConfigJson`.

### House addresses from the town plan

`applyTownLots(lotsJson, cfg, error)` reads Town's `Data/Town/lots.json` into
`town.houseAddresses` (founding houses, in file order) and
`town.newHouseAddresses` (houses the town builds as it grows), and sets
`town.houses` and `town.maxHouses` to match. It refuses a file whose sim lots
name a workplace or civic building the sim doesn't have, a house without a
`simPhase` of `founding` or `growth`, a repeated address, or fewer founding
houses than founding households. Call it before the town is generated; the
runner's `--town-lots Data/Town/lots.json` does. Without it (or past the end
of the list) the built-in names are used, and they are the same addresses, so
`State hash` is the same either way. A test keeps the real file loadable.

## Narrative content (Data/Narrative)

`Simulation::loadNarrative(NarrativeSources, error)` takes the text of
narrative's three files. Each is optional; an empty string means "not supplied".
The runner's `--narrative Data/Narrative` loads them, and `--narrative-report`
lists which life events the director can run and why the rest can't yet.

**Text banks** (`legacy_templates.json`, `gossip.json`) change words only. Text
choices draw from `World::textRng`, a stream separate from `World::rng`, so a
run with the banks prints the same `State hash` as a run without. `[[slot]]`
markers are composed first, then `{token}` placeholders are filled. Causes map
to `causeKeys` by `deathKind` first, then the cause string. A suicide never
renders a method: records, stones, papers, stories and gossip use the
`bySuicide` lines. `Simulation::gossipLine(fact, teller)` gives the UI a line
for any fact.

**Life events** (`life_events.json`) change history, by design. Every week each
present person rolls `narrative.eventChancePerWeek` (the player rolls
`playerEventChancePerWeek`); a hit picks one eligible event by weight, matching
stage (or `alsoStages`), `ageRange`, `pastLife`, cooldown, cast and every
`when` condition. The player's choice comes from `PlayerAgent::chooseLifeEvent`
(return -1 to let the sim choose); NPCs choose at random, avoiding risky
choices by conscientiousness. A chosen `risk` is rolled by the sim and a death
from it is `DeathKind::Accident`, never suicide. Death-stage events fire inside
the death and never for a suicide. Every firing goes to `World::onLifeEvent`.

Conditions the director understands (anything else marks the event not live,
and the report says which condition):
- `a OP b` with `== != < <= > >=`, where `a` is `self|other|partner|mother|father`
  + `.age .ageDays .education .uncanny .married .suicide .present .partner
  .workplace .killedBy .deathKind .household.home .household.wealth
  .household.members.count .flag.X .traits.X`, or `soul.lives`, `school.open`,
  `town_hall.open`, `cause`, `culture.X`, `opinion(a->b).affinity|familiarity|romance`;
  and `b` is a number, a config key (`population.retireAge`), `none`, a word or a string.
- A bare value (truthy) or `!value`; `a or b`.
- `cause in [...]`, `cause startsWith "..."`, `other.age within N of self.age`,
  `today == self.birthday`, `week == last of year`.
- `season.spring|summer|autumn|winter`: the year in four quarters, spring first.
- `newborn.alive`, `other in self.grandchildren`, `other == / != self.partner`,
  `self.household.home in soul.homes`, `building(self.household.home).stage == X`,
  `fact.Birth with self as parent today`, `fact.Death of other|self.partner within N days`,
  `fact.Birth in self.household within N days`.
- `fact.Birth of self.child within N days` (a child of self, not a sibling).
- `fact.Layoff of self within N days`: their workplace closed under them
  (the yearly job market lets everyone go in the tick it closes, so a
  "workplace not open" test would never see them still employed).
- `fact.Birth of a living self.child within N days`: like the plain form, but only a child still alive (SIM-26)
- `fact.Adoption of a living self.child within N days`: self adopted a child, still alive, at most N days ago (`Person::adoptedChildren`, `adoptedOn`; SIM-06)
- `{newest_child}` names the living child who arrived last: born to self (birth day) or adopted by self (adoption day); the newest of all if none live (SIM-26, SIM-06)
- `fact.MovedOut of self within N days`: they left a household holding a parent of theirs for one with no parent in it (own home, a partner's, a couple's new house) (SIM-26; `Person::leftHomeOn`, a witnessed MovedOut fact and the permanent flag `leftHome`; emigration doesn't count)
- `fact.MovedIn of self within N days`: self is named on a MovedIn fact at most N days old (moved into a house, was taken in, or arrived in town) (SIM-31)
- `deed.boughtBy(self.household) within N days`: self's household took a house (a Deed for a move self was part of) at most N days ago. The sim has no separate purchase step: this covers any move into a house (bought, town-assigned, a newly-wed couple's or a leaver's new house, an heir moving in). Buying a bare lot doesn't count; marrying into a household that just moved doesn't either (SIM-31)
- `!<any condition>`. A value that can't be read (no such person, no memory)
  never holds, negated or not.
- Your last life: `soul.previous` is the incarnation before this one.
  `<role>.memoryOf(soul.previous).impression|strength|hops` (doesn't hold when
  they hold no memory of it), `soul.previous.headstone.legible`,
  `other was partner of soul.previous`.
- `any(<set>, v => <condition on v>)` over `self.household.members`,
  `self.children` or `self.parents` (yourself excluded).
- Places by `town.json` landmark id, for landmarks with a `simName`:
  `landmark(<id>).exists|open`, `landmark(<id>).stage <= Shabby` (any compare,
  stages Pristine..EmptyLot), `workplace(<id>).open`, `<role>.workplace == <id>`. Landmarks with
  no sim building yet keep their event not live. Pass `town.json` as
  `NarrativeSources::town` (the runner's `--narrative` loads it).
- `self.flag.riskDeath`: set when the death came from a risk the player chose
  (a dare or a life-event choice with a risk).
- Town life (NAR-11; the sim decides each week before the life events):
  `town.event == '<name>'` (a `calendar.events` name: `pike_derby`, `founders_day`;
  true inside its window in a year the town was big enough to hold it; a Town
  fact "<title> was held" is written), `weather.storm` (this week's storm: one
  `World::rng` draw a week against `calendar.stormChance<Season>`),
  `town.flood` (a rarer outcome of the same draw, `calendar.floodShareOfStorms`;
  holds `calendar.floodDays`, damages houses on `calendar.floodStreets` and writes
  a Town fact their people live), `wedding.scheduled` (self's own wedding is set
  and still on), `wedding.attending` (a wedding this week of someone self knows,
  familiarity >= `narrative.weddingGuestMinFamiliarity`, not self's own),
  `wedding.family == '<last name>'` (either partner of an attended wedding),
  `pet.died` (the household's pet died within `narrative.petDiedDays`),
  `<role>.household.flag.<name>` (the sim sets `pet`; a choice's
  `setsFlag: "household.<name>"` sets others), `<role>.classmates.remaining` and
  `.count` (classmates: everyone the town has known born within 364 days of
  them; remaining = those still present), `all classmates of self are dead or gone`
  (count > 0 and none remain), and
  `any(fact in last N days, kind in [Sabotage, Insult], actors contains self|partner|mother|father)`.
  Weddings: the yearly roll (`romance.weddingChancePerYear`) sets the date
  `romance.weddingDelayWeeks` ahead (`World::weddings`); the couple marries then
  if still together and present.

Casts the director understands also include exactly `a grandchild`,
`an adult child`, `the killer` (`Person::killedBy`, for death events) and
`... former partner of a past incarnation` (your last life's partner or late
partner, alive and in town). Other grandchildren and former partners ("a
grandchild of someone ...") aren't castable yet.
Town-life casts: `a person being married` / `the <Family> being married` (one
of the couple at the wedding self attends this week: of the `wedding.family`
family or the named one if marrying, else the one self knows better),
`the author of the rumor fact` (first actor of the newest fact the event's
`any(fact in last N days, ...)` condition matches, present and not self; the
event parks without that condition) and `the <Family> speaker` (the eldest
present grown-up of that last name).

Effects applied: `affinity`, `familiarity`, `romance` (a number, or
`{value, with, dir}`), `uncanny`, `education`, `wealth`, `culture.*`,
`buildingCondition` (home only), `fact`, and `record` (Diary or Letter).
`learn`, `unlock` and `achievementProgress` wait on sim features.

**Achievement grant rules** (`achievements.json`, schema
`its-history/narrative/achievements@...`) are data: each achievement's `grant`
list holds `{hook, when[]}` entries, and `when` uses the condition grammar
above. When the sim reaches a hook it runs every live rule for that hook in file
order and grants each achievement once per soul, only to the player's soul.
`self` is always the current incarnation (the dying one at `death`); the yearly
hook skips the gap between lives. `--narrative-report` lists rules the sim can't
run yet, and `Simulation::achievementRuleGaps()` gives the same list.

| Hook | When | `other` | Extra values |
|---|---|---|---|
| `yearly` | each new year, after the built-in achievements | none | |
| `death` | the player's death, before the afterlife | none | |
| `birth` | a child of the player's self is born | the newborn | |
| `incarnation` | the soul enters its new body | the previous self | `birth.parentMemoryOfPastSelf` |
| `readRecord` | `PlayerApi::readRecord` succeeds | the record's subject | `record.*` |
| `visitHeadstone` | `PlayerApi::visitHeadstone` | the stone's subject | `record.*` |
| `hearStory` | `PlayerApi::tellStory` | the teller | `story.*` |
| `actOnPastLife` | `PlayerApi::actOnPastLife` (a slip) | the first witness | `act.witnesses` |

Values the rules can read, beyond the life-event grammar (a rule that uses
`record.`, `story.` or `act.` at a hook that doesn't carry them is reported as
not live):
- `soul.life.X` (this life) and `soul.ledger.X` (all lives) for every
  `LedgerTotals` counter: `bondsPrevented bondsBroken sabotages insults
  childrenTotal diariesWritten slips pastHeadstonesVisited pastRecordsRead
  pastStoriesHeard factsTold factsInked peakWealthRank feuds friendships
  choicesUnlocked`. `peakWealthRank` is 1 for the richest household; a life
  never ranked has no rank, so a comparison on it doesn't hold. `factsInked`
  counts past-life facts this life learned for real. `feuds`/`friendships`
  count the player's self's pairs, each pair once a life.
  `choicesUnlocked` counts lives whose omens all came to pass.
- `soul.life.omensMet`, `soul.livingPastFacts` (also `soul.pastFactsAboutLiving`:
  past-life facts about someone still alive), `soul.rebirthChoiceUnlocked`,
  `soul.lastBirthChosen`, `soul.homes.lost` (past selves' homes now an empty lot),
  `soul.loopStreak` (lives in a row entered through a parent loop such as
  own_father or own_mother), `soul.loopsFired.count` (distinct causal loops this run).
- `town.population` (people alive now), `building(town_hall).stage == X`,
  `self.friends.count` (living contacts at `social.friendThreshold` both ways),
  `self.headstone.ownEpitaph` (a stone carrying the epitaph chosen in life).
- `record.kind == Diary|Newspaper|...`, `record.author`, `record.subject`,
  `record.defaced`, `record.mentionsPastSelf` (a fact on it has a past self
  among its actors), `record.subject.yearsSinceBirth`,
  `record.subject.birthdayToday` (the same exact-day test as `self.birthday`),
  `record.subject.birthdayThisSeason` (which birthday, 1st to Nth, falls in the
  season being played, or 0: a played day is a whole season).
- `story.subject`, `story.tellerIsSubjectsChild`, `act.witnesses`,
  `birth.parentMemoryOfPastSelf` (the lowest impression either parent holds of
  any past self; a rule using it doesn't hold if neither parent remembers one).
- `<person> in soul.pastSelves` (or `!<person> in ...`) and `<person> in soul.pastSelves.descendants`
  (descendants of any past self, up to 8 generations), where `<person>` is
  `self other partner mother father record.author record.subject story.subject`.

## Likeness (faces)

The sim never computes faces and never includes `Libs/Characters`. The game
layer sets `World::likeness(a, b, features)` to fill the features two people
visibly share ("eyes", "jaw"), most striking first. `Runner/CharacterLikeness.h`
is the reference adapter: it registers people in an `ihc::Lineage` lazily,
parents first, from the sim's ids, `Person::seed` and parent ids, and answers
with `ihc::sharedFeatures`. The runner's `--likeness` turns it on.

With the hook set:
- **At birth**, with chance `likeness.birthRemarkChance`, the newborn is compared
  with grandparents up to `ancestorGenerations` back; the closest match with at
  least `minSharedFeatures` becomes a `FactKind::Resemblance` fact ("People say
  Maya has her late great-grandmother Gina's height and hair"), known to both
  households.
- **Each year**, someone who knew a past self of the player first-hand
  (memory strength at least `recognitionMinMemory`) and has met the current self
  (familiarity at least `recognitionMinFamiliarity`) may see that past face in
  the player's (at least `recognitionMinFeatures` shared). That writes a
  Resemblance fact and adds `recognitionUncanny`; each person says it once, and
  at most one person a year. It is rare by design: an unrelated rebirth rarely
  shares a face.

With no hook set nothing here draws a random number, so history is unchanged.
The hook feeds history, so it must be a pure function of the two people, and
the game must plug in the same library the runner's CI hash uses.

## Determinism

Same seed + same config + same player inputs (including birth choices) = the same history, bit for bit.
The runner prints a `State hash` to check it. GCC and Clang produce identical
hashes, and CI checks MSVC against them, with and without narrative's life
events and the likeness hook. The rules that keep it that way are in `CLAUDE.md`.

## Unreal Engine 5 integration

`Sim/` already uses UE's module layout (`Public/`, `Private/`). The public API
(`Simulation`, `PlayerApi`, `World`, `Rng` and the free functions) is marked
`IH_API`, which is empty by default; the UE module `ItsHistorySim`
(Game/Source/ItsHistorySim) defines `IH_API=ITSHISTORYSIM_API` so other modules can link to it in modular
editor builds. The original plan:

1. Copy or submodule `Sim/` into `Source/ItsHistorySim/` of the UE project and
   add an `ItsHistorySim.Build.cs` that sets `bUseRTTI = false`,
   `bEnableExceptions = false` and adds no engine dependencies beyond `Core`.
2. A thin runtime module (`ItsHistoryGame`) owns a `ih::Simulation` inside a
   `UGameInstanceSubsystem`, calls `stepDay()` from the game clock at the chosen preset's pace, implements
   `PlayerAgent` from player input and free will, and forwards
   `World::onFact` and `World::onAchievement` to Blueprint events and the
   platform achievement API.
3. The time-skip runs `Simulation::resolveAfterlife()` on a worker thread behind
   the death and rebirth sequence.

Saving: `std::string Simulation::save() const` and
`bool Simulation::load(bytes, error)`. Write the bytes wherever the platform
keeps saves (SaveGame slot, file). See "Save files" below.

## Gameplay levers (SIM-10..13)

The game sets these from its season beats; the sim rolls every outcome.

| API | What it does |
|---|---|
| `takeRisk(what, danger)` | A dare, danger 0..1. Death chance = `health.deathChanceAtFullDanger` × danger^`riskDangerExponent` (defaults 0.25 and 3: 0.2 → 0.2%, 0.5 → 3.1%, 1 → 25%). One risk per `health.riskCooldownDays` (91) across both overloads; a death is an accident. The plain `takeRisk(what)` is danger `plainRiskDanger` (0.6, about 5%). |
| `riskCooldownDaysLeft()` | Days until the next risk is allowed (0 = ready), for the dare card. |
| `riskDeathChance(danger)` | The exact chance above, for the dare card. |
| `setLifestyle(score)` | 0..1, 0.5 = ordinary. Illness risk × `lifestyleWorst` (1.8) at 0, ×1 at 0.5, × `lifestyleBest` (0.6) at 1. Persists. |
| `applyForJob(workplace)` | SIM-23: hired if the place is open, the character is of working age, not barred, meets `minEducation`, and a place is free or they outdo the weakest worker's performance (that worker is let go, `laidOffOn`). A new job starts the career at level 1. One action, spent only on success. The yearly job market also seats the player first. No random draws. |
| `keepToYourself(on)` / `keepsToSelf()` | SIM-22 lifestyle setting. While on, nobody outside the household starts an interaction with the character (either side of `weeklySocial`), everyone outside it loses `social.keepToSelfFadePerWeek` (0.01) familiarity toward them each week, and a social life event casts them (as "other", or their own events casting a non-household contact) only at `social.keepToSelfCastChance` (0.25). Their own social verbs still work. Persists for the life (save v9). No random draws while nobody uses it, so the hash is unchanged. With it, a hermit who has no stone earns Unmarked. |
| `Simulation::spendForHousehold(h, amount)` | BLD-08: `spendOnBuilding` for any household (townsfolk build projects). Negative = refund. False and no change if the household is missing, dissolved or empty, the amount isn't finite, or it can't afford it. No random draws. |
| `livesInPastHome(world, soul)` | SIM-26: free function in `Simulation.h`; true if the soul's current self lives in a home a past self lived in (same building generation). |
| `setEducationEffort(mult)` | Multiplies school learning, clamped to `career.educationEffortMin..Max` (0.25..2). |
| `setWorkPerformance(p)` | 0..1. Yearly, above `career.promoteAbove` (0.6) and after `yearsPerPromotion` (3) at a level, a `promoteChance` (0.5) roll promotes; below `fireBelow` (0.25) a `fireChance` (0.3) roll fires. NPCs' performance comes from conscientiousness, ambition and education. |
| `careerLevel()` | 0 without a job, else 1..5. Wage × (1 + `wageStepPerLevel` × (level − 1)). A new workplace starts at 1. |
| `quitJob()` | Costs an action; no new job for `career.jobBarDays` (one season). Being fired bars the same. The town hires once a year, so in practice the next job comes at the first yearly job market after the bar: a firing (rolled on market day) always waits a year. |
| `unbornChildren()` | Every pregnancy the current self is mother or father of (mother, father, due day), soonest first. |

The defaults for lifestyle and effort are neutral, so NPCs live exactly as
before; careers apply to everyone, so NPC wages now rise with promotions.
Invalid input (NaN) counts as the neutral value: ordinary lifestyle and effort,
performance judged from traits, a harmless dare.

## Build mode hooks (BLD-05)

Build mode's lot plans (`Libs/Build`'s `ihb::Plan`) live in the sim as opaque
save text, one per building, so they travel in the run save; the sim never
reads them and never depends on `Libs/`. `Simulation::buildingPlanText(id)`
returns it (empty = no plan yet: build mode seeds one with `startingPlan()`),
and `setBuildingPlanText(id, text)` stores it (unknown ids and text over
`kMaxBuildingPlanBytes`, 1 MiB, are ignored). A plan outlives a rebuild of its
lot, so remnants and history stay; build mode sees a new house by
`Building::generation`. Build mode ages plans through the time-skip itself
(read, `ageThroughGap`, write back), since the sim can't use `Libs/`. `PlayerApi::spendOnBuilding(amount)` pays from
the player's household (negative = refund); it refuses, changing nothing, when
the player isn't alive, has no household, the amount isn't finite, or the
household can't afford it, or a refund would overflow. NPC building and echo
facts are still on the Build module's side.

### Lots (BLD-06)

A household can own a lot without living there (`Building::owner`).
`PlayerApi::buyLot(building, price)` buys an empty house lot that nobody lives on
or owns: it pays `price` (build mode should pass `ihb::lotPrice`; a missing or bad
price means `economy.defaultLotPrice`) to the town and records a deed. Lots belong
to the buyer's household and follow the player into a new household.
`Simulation::lotOwner(building)` is the buyer, else the household living there.
The town never houses anyone on an owned lot or rebuilds it. `PlayerApi::moveHome`
moves the player's household into a house it owns and nobody lives in (build mode
checks the plan is habitable first); `Simulation::markBuilt` (build mode calls it
when a plan on an empty or ruined lot becomes habitable) and `moveHome` make the
lot count as standing again (condition reset to 100, same generation, so build mode keeps its
plan). Lots return to the town when their household dies out; a will can't leave a
lot that isn't the home yet.

## Event feed (SIM-04)

One ordered list of what happened, for everything that stages the sim:
cinematics, the UI, audio, world art and NPCs. Turn it on with
`Simulation::enableEventFeed(true)` and drain it once per tick (or frame) with
`takeEvents()`. It is transient. It is never saved or hashed, and recording it
never draws from `rng` or `textRng`, so a run has the same history and the same
State hash with the feed on or off (tested).

Each `SimEvent` has a `kind`, a `day` and the ids that fit the kind:

| kind | fields |
|---|---|
| `Fact` | every new fact: `fact`, `factKind`, `text`, `subject` = first actor |
| `LifeEvent` | `id` = event id, `choice`, `subject`, `other`, `text` = the moment |
| `Achievement` | `id` = name, `subject` = current self (kNone in the time-skip) |
| `Birth` | `subject` = child, `other` = mother, `household`, `building`, `fact` |
| `Death` | `subject`, `deathKind`, `text` = cause, `household`, `building` |
| `Moved` | `household` moved from `fromBuilding` to `building` (kNone = none) |
| `LeftTown` | `subject` emigrated, `fact` |
| `BuildingStage` | `building`, `stageBefore` -> `stageAfter` (decay, rebuilds, new houses) |
| `Rebirth` | `subject` = new self, `other` = previous self, `id` = causal rule |
| `RunEnded` | `id` = `extinction` or `no_births` |

Typed events are in addition to their facts. A birth emits a `Fact` (Birth)
and a `Birth` event.

`Simulation::lastGap()` is a `GapSummary` of the latest time-skip. It is filled
when the soul is reborn, or when the run ends with nobody to be reborn as. It
holds:

- the soul, the previous self and who they are reborn as
- the death day, the end day, the gap in years and the causal rule
- every building's condition, stage, generation and occupant, before and after
- who was born and who died in the gap, in id order
- the MovedIn and MovedOut facts of the gap
- what the soul remembers (`Soul::pastLifeFacts`)

A save loaded mid-gap still gets the births, deaths and moves, but the "before"
building states are lost: `beforeKnown` is false and before = after. "After"
means at the moment of rebirth. The rest of that week's upkeep comes later, as
`BuildingStage` events.

A load keeps the feed switch on or off, and empties the list. The list grows
until drained: after `resolveAfterlife()` one `takeEvents()` returns the whole
time-skip (years of events), in order.

## Save files



A save is the whole world as binary: every person, household, building,
record, fact and soul, every opinion and contact list in its exact order, the
config, and both random streams (`rng`, `textRng`). Doubles are stored as their
exact bits, so a loaded game continues bit for bit: the tests save mid-run,
load into a different `Simulation`, run 40 more years on both, and compare the
two saves byte for byte.

- **Not in the file:** the event feed (SIM-04), the player agent, the hooks (`onFact`, `onLifeEvent`,
  `onAchievement`, `likeness`) and the narrative banks. They belong to the
  running game; `load()` keeps the ones already set. Load the same narrative
  files and plug in the same likeness hook, or the future will differ. A
  `PlayerAgent` with its own memory must save that itself.
- **Config:** comes from the save, so a game keeps the tuning it started with.
- **Safety:** the reader is bounds-checked, refuses counts the file can't hold,
  range-checks every entity reference and enum, and checks ids. A bad file
  returns false with a reason and leaves the current game untouched.
- **Versions:** the header holds a format version (`save::kVersion` in
  `Sim/Private/Save.cpp`). Adding a field to the model means adding it to
  `Save.cpp`'s `io()` for that type and bumping the version; older versions are
  refused until a migration branch is written for them.

## Known limits (next steps)

- Only the player writes wills; NPCs don't.
- Town culture effects are first-pass numbers; the design crew should tune them
  with the runner.

## Same-sex couples and adoption (SIM-06)
- Orientation is fixed at birth with no random draw: `sys::attractedTo` mixes `Person::seed` with a salt and takes it mod 1,000,000. Below `romance.sameSexOnlyShare` (0.05) x 1e6 the person is drawn only to their own sex, below (`sameSexOnlyShare` + `bothSexesShare` (0.05)) x 1e6 to both, else only to the other sex. Player characters follow the same rule; their agent still accepts or refuses a bond.
- `romanticallyEligible` needs each to be drawn to the other's sex (it was "opposite sex only"). Founding couples and arriving families are still a man and a woman.
- Only a woman whose partner is a man conceives. A couple's family name is the man's (75%), or for two women or two men the first's. At a breakup the man moves out, or of two women or two men the second (never the player).
- Adoption, yearly (`sys::yearlyAdoptions`, from `yearlyTown` after housing): a couple, both alive, grown and at most `adoptMaxAge` (50), not expecting, in one household with a home and `adoptionCost` (100) in its wealth, under `adoptMaxChildren` (3) children of either partner, born or adopted, and who want a child (`npcWantsChild`, which counts adopted children; with the player, the agent's `wantsChild` and the partner goes along). Same-sex couples qualify at once; a man and a woman only after `adoptAfterYearsTogetherNoChildren` (5) years together (`Person::partneredOn`) with no child together. One roll per such couple: `adoptChancePerYear` (0.4).
- The child: the youngest minor in town with no living parent, never adopted, not the player, and not already living with a grown-up (kin or a foster family who took them in); if there is none, a baby (under a year) from away with `adoptInfantFromAwayChance` (0.8), named for the household (counted as an immigrant). The fee goes to the treasury. The child joins the household, everyone there gets to know them (familiarity 0.4, the parents 0.6 and fond), and the town gets a `FactKind::Adoption` fact (`fact.adopted_by_couple`, actors child and both parents, witnessed by the household) and a `RecordKind::AdoptionRecord` at Town Hall (`record.adoption_couple`).
- For estates (savings split, a lone householder's wealth), will clauses that need children, mourners and epitaphs, an adopted child counts like a born one. Biology stays biological: BirthRecord, likeness, Own Father/Mother loops, heirs to a past self's house (Afterlife) and Dynasty's descendant count use `mother`/`father`/`children` only.
- Links: `Person::adoptiveParents` (the two), `adoptedChildren`, `adoptedOn`. `mother`, `father` and `children` stay biological, so births, Birth records, a past self's heirs (Afterlife) and Own Father / Own Mother loops are unchanged. `World::closeKin` (and the life events' romance casts) also counts adoptive parent and child, and children who share an adoptive parent or whose adoptive parent is the other's parent (`World::adoptiveKin`). A child leaving adoptive parents' home counts as leaving home (SIM-26).
- `WorldStats::sameSexBonds`, `adoptions`, `adoptionsFromAway` count them.

## Hard times and Town Hall (QA-23)
- Hard times: population under `economy.hardTimesPopulationShare` (0.5) of `World::peakPopulation`, prosperity under `hardTimesProsperityBelow` (0.3), or the treasury under `publicRepairReserve` (400).
- In hard times, a standing Town Hall burns down with `townHallFireChancePerYear` (2%): condition 0 (EmptyLot), fact `fact.town_hall_burned`, and the archive kept there is lost like any building that reaches EmptyLot. Only hard times draw a random number, so a thriving town's run is unchanged.
- A fallen Town Hall (Ruin or EmptyLot; `World::townHallFellOn`) is rebuilt to condition 80 (`fact.rebuilt`) when the treasury can pay `rebuildTownHallCost` (2000) and still keep the reserve, and either times have recovered or it has been down `townHallRebuildAfterYears` (20) with prosperity at or above `hardTimesProsperityBelow` (a town that shrank for good stays "hard" against its all-time peak). A rebuilt hall in a town still in hard times can burn again.
- Papers filed at Town Hall while it is down are kept somewhere makeshift: they wear as a neglected archive (4x) instead of being lost. The archive that was there when it fell is lost, except dead letters still waiting for their day (Return to Sender), which are kept apart. A fallen hall is closed (`town_hall.open` false) until it is rebuilt.
- Public buildings and landmarks are not repaired when paying would take the treasury below `publicRepairReserve`.
- `building(town_hall).stage == <Stage>` (Allegedly) is now evaluated; before QA-23 it was parsed but always false.
