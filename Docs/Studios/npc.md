# NPC life studio: bringing the town to life

*It's History* — a game by **Apoth/TP**.

The NPC life studio decides what every person in town is doing, minute by
minute, so the street looks lived in: kids walking to school, the mill shift
coming home, a couple on the porch at dusk, friends at the diner, the whole
street at a funeral, a widow at a grave a month later. The sim decides *who*
people are and what happens to them; this studio decides how that looks on a
normal Tuesday.

| | |
|---|---|
| Code | `Libs/NPC/` (engine-independent C++17, sim-core rules; namespace `ihnpc`) |
| Data | `Data/NPC/townsfolk.json` (every tunable number) |
| Board cards | `NPC-` |
| Readers | Slice (town director), Characters (anim ids), Audio (moods, gatherings) |

## What it does

**A plan for every person, every visual day** (`planDay`, `Planner.h`), in
three passes over people in id order:

1. **Commitments.** Sleep (by life stage, nudged by conscientiousness). Sickness (by frailty and age; some go to the clinic).
   Today's town events: **funerals** (close kin always; friends by affinity;
   acquaintances by chance and the death's significance), **weddings**,
   **new babies** (kin call on the family). **Work** at the sim's workplace on
   that role's hours (offices, farm and mill 9 to 17 like the player's job in
   `Data/Gameplay`), with a lunch at the diner now and then; **school** 8 to
   15; a short **morning service** at St. Agnes for the devout (families go
   together: devotion is mostly the household's).
2. **Free time.** Gaps fill with weighted choices: a meal at the diner,
   errands at the store, a stroll, the park, the bar, a friend's kitchen,
   the porch, the yard, a grave. Weights move with season, rain and snow,
   sociability and grief; each has a per-day cap. Social choices
   **invite a friend who is still free** (never an enemy, partners first), or
   **join friends already out** — that is how groups of 2 to 5 form.
3. **Finishing.** Walking time between places (from the level's positions,
   by life-stage walk speed), **infants carried** on a parent's outings from
   home (they stay home when the parent goes to work, lunch from work included),
   and **moods**: Grieving, Sad, Elated (the couple, the new parents),
   Tired (sick), Happy (a fine day), Angry (a feud enemy in the group).

**Moment to moment** (`Behaviour.h`):

- `whereabouts(day, town, tuning, person, minute)`: activity, place, travel
  progress, whether they're **outdoors** (visible), the gathering, mood, and
  the **idle or walk animation id** (from `Data/Characters/animations.csv`;
  a test fails if any id is missing). Groceries come home in arms.
- `reactToPlayer(...)`: from the sim's view of the player (affinity,
  familiarity, romance, kin, feud, remembers a past self, uncanny): Ignore,
  Glance, Nod, Wave, Hug, Smitten, Approach (only when free), Glare,
  Avoid (crosses the street), **Stare** (the uncanny double take). Grief
  mutes a greeting to a nod. Rules are data, first match wins.
- `formationSlot(count, index)`: conversation circles (table-based, no trig).

Randomness is hashed from each person's sim seed, the day and a salt, so a
person's day never shifts because someone else moved to town. GCC and Clang
plan identical days (checked here, also against real sim towns on several
seeds); the tests pin a week hash, so CI fails if MSVC ever disagrees.

## The calendar

A played day is a whole season (Gameplay's season-day clock): a typical
working day with weekends averaged in. So by default there is no week:
everyone works and goes to school every played day, and church is a short
morning service. Tuning switches: `schoolSeasons` (e.g. `"1011"` for a
summer break, agreed with Gameplay first so the player's schedule matches)
and `weekdays` (a 7-day week with a rest day, if Tony picks week-per-day).

## Where things are

`TownLayout.h` reads the Town studio's generated plan: `Data/Town/lots.json`
(every sim lot by address, which is the sim's `Building::name`) and the
landmarks in `town_plan.json` + `levels.json`. Landmarks the sim doesn't
model get ids `kLandmarkIdBase + index` in `town_plan.json` order; today the
Undertow (bar), St. Agnes (church) and the Falls (park) take part in town
life. Walking times come from real distances (`detour` x straight line).

## Try it

```
cmake -S Libs/NPC -B build-npc -DCMAKE_BUILD_TYPE=Release && cmake --build build-npc -j
./build-npc/ihnpc_tests
./build-npc/ihnpc_tool --people 6 --at 17:30                 # a made-up town
./build-npc/ihnpc_tool --season winter --snow 0.8 --funeral   # weather and a funeral
# a real simulated town (links Sim/):
cmake -S Libs/NPC -B build-npcs -DIHNPC_WITH_SIM=ON && cmake --build build-npcs -j
./build-npcs/ihnpc_simday --seed 1 --years 30
```

Tuning: edit `Tuning::defaults()` in `Libs/NPC/Private/Tuning.cpp`,
then `ihnpc_tool --dump-config Data/NPC/townsfolk.json` (a test fails
when the file is stale). The game loads the JSON with `fromJson`, which
rejects unknown keys and names so typos don't pass silently.

## Plugging into Unreal

Agreed with Slice: a static `AIHTownDirector::WhereaboutsProvider` hook
(like `AIHCharacter::LookProvider`), set by this studio's module
`Game/Source/ItsHistoryNPC/` in `StartupModule`. The director keeps
spawning, pathing and the visibility cap; returning false falls back to its
old agenda. The steps below are what the provider does inside.

The sim's town reaches the library through `Libs/NPC/Adapters/FromSim.h`
(header-only; the library never includes `Sim/`). Proposed card for Slice
(or a Townsfolk wrapper module `Game/Source/ItsHistoryNPC/`, built like
`ItsHistoryCharacters`):

1. **Plan once per visual day.** When `FIHDate::DayIndex` changes (and never
   while `Phase == TimeSkip`), build the `Town` with
   `fromsim::town(World, Tuning, Calendar, Layout.landmarks, today - VisualDaySimDays, today + 1)`,
   `applyLayout(town.places, Layout)`, and call `planDay`. Calendar: season
   from `FIHDate::Week` (`fromsim::seasonOfWeek`), weather from the
   atmosphere's `Wet`/`Snow`; `weekday` only matters with `weekdays` on.
   After loading the tuning, call `fromsim::syncTuning` (retire age comes from
   the sim). The adapter finds the widowed from Bond/Wedding facts, because the
   sim clears `Person::partner` at a death.
2. **Replace `FAgenda`** in `AIHTownDirector::UpdatePeople` with
   `whereabouts(Day, Town, Tuning, Id, Tuning.planMinute(Hour))`:
   `outdoors` decides who is spawned (keep the 70 cap and its priorities);
   `Travel` walks `DoorOf(from) → DoorOf(place)` at `walkSpeedMul`;
   `place == kNone` means the street near home (`StreetPointNear`);
   members of a gathering stand at `formationSlot` around the place's spot.
3. **Animation ids** (`Whereabouts::anim`, `Reaction::anim/face`) are the
   Characters studio's ids; their anim BP maps id → montage/pose.
4. **Landmarks** the sim doesn't model are found by their Data/Town id
   (`kLandmarkIdBase` + index); the director places them at their
   `levels.json` site. Without them, church, park and bar activities simply
   don't happen.
5. **Reactions:** when the player's character passes within a few metres of a
   visible NPC, call `reactToPlayer` with the `FIHPersonView` fields
   (`AffinityToPlayer`, `Familiarity`, `RomanceToPlayer`, `bRemembersPastSelf`)
   and play the result; `keepAway` offsets their path.

Cost (GCC -O2, this container): planning 179 people takes about 2.4 ms, once
per visual day (every ~3.6 minutes at Normal), so it can run on the game
thread; `whereabouts` takes about 0.3 µs per person per call.

## Open asks

- **Gameplay:** a summer school break is one setting away (`schoolSeasons`);
  say if the player's school should break too, and both switch together.
- **Town:** more landmarks could join town life (the mall, the drive-in,
  Quarry Lake for teens in summer) once they have roles.

- **Sim:** nothing required. Nice to have later: a festival fact (town fair,
  Pike Derby) so `EventKind::Festival` fires from the sim, not the game.
- **Characters:** some idles reuse the closest existing id (porch sitting uses
  `idle_sit_chair`; worship too). Dedicated clips for porch, pew, bench,
  umbrella walk and snow shovelling would lift the street a lot.
- **World art:** spots inside places (benches, pews, counter stools, graves)
  as named sockets, so groups and idles land on real furniture.
