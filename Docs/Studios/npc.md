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

**Journeys** (`Journeys.h`, NPC-10): `journeys(day, town, tuning)` lists every
trip townsfolk make that day (person, from, to, depart and arrive minute,
purpose = what they're going to do, metres) and how they go: **Walk**,
**Bike** or **Drive**. One car per household: the first adult of driving age
(`journeyMinDriverAge`..`journeyMaxDriverAge`) with a trip of at least
`journeyDriveOverMetres` takes it and drives all their trips that day.
Children and teens from `journeyMinBikeAge` cycle trips past
`journeyBikeOverMetres` with chance `journeyBikeShare`. Infants ride along
and players are left out. In Unreal: `UIHNpcLife::GetJourneys` gives
`FIHNpcJourney` rows. Vehicles turns each Drive into an `ihveh::Trip` (person =
PersonId + 1, from/to by address = FromName/ToName).
Drivers stay off the pavement: once someone on a Drive journey is in the car
(`journeyAt`, `inCar`, from `boardMinute`), `GetWhereabouts` reports them indoors, so the director doesn't
spawn them and Vehicles' car carries them. `UIHNpcLife::OnDayPlanned(DayIndex,
RunNumber)` fires when a day's plan (and its journeys) is made.
A driver who was outdoors just before leaving (so maybe on screen) first walks
back to the car for `journeyBoardMinutes` and goes in at its door
(`Journey::boardMinute`/`carAt`, `FIHNpcJourney::BoardHour`/`CarAt`/`CarAtName`):
the director removes them there, as anyone going indoors. From indoors
they're in the car at once, and from a landmark (no door) too. **Vehicles: a Drive's car pulls out of CarAtName at
BoardHour (not DepartHour).**
Getting out (NPC-16): a driver arriving somewhere they'll stay outdoors (the
park, a porch, a yard; not a landmark or the street near home, not home for the
night) leaves the car `journeyBoardMinutes` early (the car keeps half of the
trip after boarding at least) and walks the last bit from a kerb spot near the
place (`Journey::alightMinute`/`alightHour`, `alighting()`; `inCar()` ends
there). `GetWhereabouts` reports them outdoors walking from the place's
pavement to its spot, and `walkersAt` lists that walk too. Else
`alightMinute = arriveMinute` (they drive up and go in). **Vehicles: a Drive's
car stops by ToName at `FIHNpcJourney::AlightHour` and the driver gets out
there; when AlightHour = ArriveHour it parks as before.**

**Night and rain** (NPC-15): outdoor free time (strolls, play, the park,
the yard, graveside visits, a little less the porch) thins out after dark
(`darkHour` by season, `darkMul` per free activity); the bar doesn't mind.
In rain from `umbrellaRain`, teens and up carry an umbrella (`umbrellaShare`
of them, per person per day) whenever outdoors (`Whereabouts::prop`,
`UIHNpcLife::GetPropOf`); from `hurryRain`, those without one hurry
(`hurryAnim` loco_jog, not elders, the grieving, or anyone with bags). The plan
already keeps people in when it pours (free-time `rainMul`).
`houseStates(...)` / `UIHNpcLife::GetHouseStates` give every home's occupants
and whether all of them are asleep, for Lighting's lit windows
(`EvaluateHouseWindows(HouseId, bOccupied, bAsleep, ...)`); the player isn't
counted, so OR in the player's own home.

**Who is where** (NPC-13): `peopleAt(day, town, tuning, place, minute)` and
`placeOf(...)` answer "who is in this house now" from the plan, indoors or
out, whether or not an actor is spawned (infants included, players left out).
In Unreal: `UIHNpcLife::GetPeopleAt(BuildingId, Out)` and
`GetPlaceOf(PersonId)` at the sim's current hour, for UI's Nearby and
Gameplay's Autopilot.

**Walkers** (`Walkers.h`, NPC-12): `walkersAt(day, town, streets, tuning,
journeys, minute, &cache)` lists everyone walking or cycling at that plan
minute, on or off screen (drivers only while walking to the car): person,
x/y/z in metres (the frame of the places and `roads.json`), a unit heading,
Walk or Bike, and `onRoad` = inside a carriageway (within `width/2` of a
street's centre line that isn't a footpath), i.e. crossing. The position is
where the town director would put them: the same ends (a pavement spot near
the place they leave, with the director's per-person jitter; the door they go
in at, or a pavement spot where they stop outside; a landmark's spot), the
same `walkRoute`, and `travelAlpha` of the way along it. Cyclists ride the
walking route. The caller keeps a `WalkerCache` (one route per journey, rebuilt
by itself on a new day; `clear()` after a data reload): about 0.03 ms a call
for a 170-person town. Vehicles passes each walker to
`ihveh::Traffic::setObstacles` as `{x, y}`. In Unreal: `UIHNpcLife::GetWalkers(Hour)`
gives `FIHNpcWalker` rows (world cm, the same metres x 100 as the streets).

Randomness is hashed from each person's sim seed, the day and a salt, so a
person's day never shifts because someone else moved to town. GCC and Clang
plan identical days (checked here, also against real sim towns on several
seeds); the tests pin a week hash, so CI fails if MSVC ever disagrees.

## The calendar

A played day is a whole **year** since GPL-14 (Tony, 17 Dec; it was a season
before): a typical working day with weekends averaged in, and the seasons pass
inside it, spring at dawn (05:00-11:00), summer to 17:00, autumn to 23:00,
winter through the night. `Calendar::simDaysPerDay` / `firstYearDay` and
`seasonAt(cal, minute)` give the season at each plan minute (0 = one season all
day, the old clock and the tests' default); the free-time weights, `darkHour`
and greetings read it at the minute in question, a school break at the hour
school opens. In Unreal `fromsim::setPlayedDay` fills them from
`UIHSettings::VisualDaySimDays`; `ihnpc_simday --day-sim-days 91` shows the old
season day. A year's events land in one day: funerals, weddings and new-baby
visits (up to ~8 a day in a 200-person town) are staggered by the planner.
Gossip and chat news reach back `gossipSimDays` (364). So by default there is no week:
everyone works and goes to school every played day, and church is a short
morning service. Tuning switches: `schoolSeasons` (e.g. `"1011"` for a
summer break, agreed with Gameplay first so the player's schedule matches;
on a year-long day a break only bites when school opens in that season)
and `weekdays` (a 7-day week with a rest day, if Tony picks week-per-day).

## Where things are

`TownLayout.h` reads the Town studio's generated plan: `Data/Town/lots.json`
(every sim lot by address, which is the sim's `Building::name`) and the
landmarks in `town_plan.json` + `levels.json`. Landmarks the sim doesn't
model get ids `kLandmarkIdBase + index` in `town_plan.json` order; today the
Undertow (bar), St. Agnes (church) and the Falls (park) take part in town
life. Walking times come from real distances (`detour` x straight line).
Real street routes run about 1.6x the straight line door to door (NPC-03
test), longer than `detour`; the planner keeps 1.3 until Gameplay and the
pinned week hash move together.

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

`Game/Source/ItsHistoryNPC/` (NPC-02, merged in PR #57) wraps the library like
`ItsHistoryCharacters`. Its game-instance subsystem `UIHNpcLife` answers Slice's
`FIHWhereaboutsHooks` (`IHWhereabouts.h`). It sets them in `Initialize`,
because they need the sim, and the module clears them on shutdown. The
director keeps spawning, pathing and the 70-person cap. When the provider
returns false (no plan yet, a baby born today, the time-skip), the director
falls back to its old agenda.

- **One plan per played day** (`FIHDate::DayIndex`), built from the sim with
  `fromsim::town` and the events of the VisualDaySimDays (364) sim days ending today. Data/Town
  places the people; the director's real doors (`DoorOf`) take precedence.
- **Where and what:** `whereabouts` covers the place, the walk, whether the
  person goes in at the end of it, their gathering slot, body and face anims,
  and a crowd priority.
- **Reactions to the player** (`ReactionProvider`): rules in
  `townsfolk.json` "reactions". A rule may require what the NPC is doing
  (`activity`), so funerals and weddings have their own rules.
- **Talk (NPC-04):** each gathering's conversation is planned with the day
  (`Gathering::chat`, `planChats`). It doesn't count toward the plan hash.
  - Only people present at a turn take part, and nobody speaks two turns
    running.
  - The one addressed may answer next turn, may laugh at small talk, or may
    gasp at gossip.
  - The words come from `fromsim::chatLine` and `greetLine`, which the game
    and `ihnpc_simday` share. Gossip words borrow the sim's text RNG and put
    it back, so speech never changes saved epitaphs or event text.
  - Narrative writes every line. Small talk uses the `talk` lines in
    `Data/Narrative/interactions.json`, picked by the opener's band toward
    the other person. `reply[i]` answers `opener[i]`.
  - Gossip is a fact the speaker knows, through `Simulation::gossipLine`
    (`fromsim::gossipFact`: recent, significant, not about the listener, never
    a suicide).
  - At a funeral, mourners mostly stand quiet. When one speaks, it is a
    graveside memory of the dead from npc_lines.json's `remember` bank,
    picked by the speaker's feeling toward the DEAD (child lines for
    under-16s) (NPC-06).
  - A group's last words are a goodbye (`Talk::Farewell`, `farewell` bank,
    `chats[].farewell`; off at funerals). Without the bank it falls back to
    small talk.
  - Gossip never concerns the speaker or the listener, never breaks a death
    to the family, never tells a caused accident from the wrong side, and
    never mentions a suicide.
  - Condolences and wedding congratulations (NPC-05) come from Narrative's
    `Data/Narrative/npc_lines.json`, by the speaker's feeling toward the
    listener (`feelingOf`: loved, liked, neutral, disliked, hated; tuning
    `bandDislikedAffinity`). At a funeral or wedding, guests turn to the
    family or the couple (`principalShare`) to condole or congratulate, and
    they may answer (`condolenceReply`, `weddingCongratsReply`). Lines about
    a child under 16 use the child banks. To anyone else, a funeral turn is
    a silent memory and a wedding turn is small talk.
  - Greetings to the player use `npc_lines.json` greetings by feeling. One
    in five (`greetingAsideShare`) remarks on the time of day or the season
    instead. Without the file, they use the talk lines by band. At the
    player's family funeral or own wedding, the townsfolk's reactions speak
    their condolences or congratulations to the player
    (`fromsim::honourLine`).
  - `UIHNpcLife::GetSpeech(PersonId)` and the `OnSpeech` event are for UI's
    speech bubbles (and Audio, if voices come). Words are made only for
    people on screen.
- **Streets (NPC-03):** `Streets.h` walks the Town studio's street graph
  (`Data/Town/roads.json`). It keeps to the pavement on the walker's side,
  goes round corners (crossing where the turn crosses a street), crosses to
  the goal's side near the end, and never cuts through a house. The test
  walks 399 door-to-door routes across the real town and checks every leg
  against every house footprint. `UIHNpcLife` answers the director's
  `RouteProvider` (whole walks) and `PavementNear` (a spot on the pavement
  near a place); the director falls back to its own rows without roads.json.
  People spawned mid-walk start part-way along the real route, not on a
  straight line through the block. Tuning: `streetLaneInset`,
  `streetVergeMetres`, `streetSnapMetres`, `streetDirectMetres`,
  `streetMiterLimit`.
- **Crowds follow the camera (NPC-03):** the director shows at most 70
  people. People near the camera get up to `priorityNear` extra priority,
  fading to nothing at `priorityNearMetres`, so whichever district the player
  is in stays busy. Everyone else keeps living on the plan off screen and
  appears where the plan says when the player gets close.
- **Console:**
  - `ih.npc.reload`: reload the data and replan.
  - `ih.npc.where <id>`: what a person is doing now.
  - `ih.npc.speech 1`: draw what people say above their heads (debug).

Gossip needs the sim's gossip bank, so the game must call
`Simulation::loadNarrative` (asked of Slice, 16 Dec). Without it, gossip
falls back to small talk.

Cost (GCC -O2, this container): planning 179 people takes about 2.4 ms, once
per visual day (every ~3.6 minutes at Normal), so it can run on the game
thread; `whereabouts` takes about 0.3 µs per person per call.

## Open asks

- **Gameplay:** a summer school break is one setting away (`schoolSeasons`);
  say if the player's school should break too, and both switch together.
- **Town:** more landmarks could join town life (the mall, the drive-in,
  Quarry Lake for teens in summer) once they have roles.

- **Narrative:** more talk lines that need no `{job}` token. A few condolence lines assume the funeral is still to
  come ("Is the service at St. Agnes?", "I'll sign the book at the funeral
  home"), but they're said at the graveside.
- **UI:** speech bubbles are bound (UI PR #116). Topics: SmallTalk, Gossip,
  Remember, Greet, Condole, Congratulate, Farewell.
- **Slice:** when save/load lands in UE, bump the run number on load (or
  call `UIHNpcLife::Reload`) so the town replans for the loaded world.
- **Sim:** nothing required. Nice to have later: a festival fact (town fair,
  Pike Derby) so `EventKind::Festival` fires from the sim, not the game.
- **Characters:** some idles reuse the closest existing id (porch sitting uses
  `idle_sit_chair`; worship too). Dedicated clips for porch, pew, bench,
  umbrella walk and snow shovelling would lift the street a lot.
- **World art:** spots inside places (benches, pews, counter stools, graves)
  as named sockets, so groups and idles land on real furniture.
