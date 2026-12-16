# The first life, as the slice plays it (NAR-02)

> Baseline taken before NAR-12 (35 new life events). Re-run `python3 Data/Narrative/tools/first_life.py --seeds 20` for current numbers; NAR-12 targets the gaps listed below.

*It's History*, a game by **Apoth/TP**.

What the vertical slice's first life actually says to a player, read from seeded headless
runs, and what the Narrative studio should write next. Everything here comes from
`Data/Narrative/tools/first_life.py` on the runner built from this tree; nothing in
`Data/Narrative/` was changed to get these numbers.

```
python3 Data/Narrative/tools/first_life.py                    # seed 1 digest
python3 Data/Narrative/tools/first_life.py --seed 7 --check   # one seed, exit 1 on a problem
python3 Data/Narrative/tools/first_life.py --seeds 20 --check # table + coverage, seeds 1..20
```

The tool runs `its_history_runner --seed N --lives 1 --narrative Data/Narrative --verbose`,
maps each printed moment back to its `life_events.json` id (the event's text, variants and
building-stage text with `{tokens}` stripped, the choice label breaking ties), and buckets
it by the sim's ages (`World::stageOf`: Infant under 4, Child under 13, Adolescent under 18,
Adult under 61, Elder after). The runner prints years, not days, so ages are good to a
year. `--check` fails a life when a stage it reached has no life event, when it goes more
than 8 years between moments (counting from birth), or when one event id fires more than
4 times.

## Seed 1: Kyle Ives

Born on Mill Road in the town's first year, died on the Co-op bench at 74 of heart failure.
66 moments from 35 different events; never more than 5 years without one.

**Infant (3).** He stands up holding the coffee table, "sways like the Iron Bridge when the
gravel trucks cross", and walks to the dog ("The dog does not consent to the game"). He
swallows a quarter from the jar by the door. His first word is "Mama"; Dad demands a recount.

**Child (5).** The barrel legend at the kitchen table ("Something unrelated," says the
storyteller, which is somehow worse). First day under the WELCOME LITTLE PIKES banner,
clinging to a parent's leg. Michelle behind the portables, twice: once he pays the tax,
once he makes her laugh. A sled run down Church Lane meets a funeral coming up it; he
waves at the hearse.

**Adolescent (6).** A crush on Gary (a mixtape, side B too honest), then on Kayla (CHECK YES
OR NO, MAYBE circled). The video counter at the Big Dipper, where he makes the mayor pay a
late fee in pennies. He cancels the house party and cleans the gutters. He fails his
driving test at the blinking yellow light, waving at a Kettle. He paints a word for
Brandon Hale on the water tower.

**Adult (36).** The best of it: seen leaving the Riverbend Mall with Kayla Udall while Kim
is expecting ("Nobody in Marrow Falls has ever just walked anywhere after midnight"); naming
Dale something nobody in town has; jury duty over a stolen lawn flamingo; three pages of
"heretofore" to Marcus Nash over a fence line; eulogies at St. Agnes. The weak part is the
loop: from 25 to 58 the same handful comes round again and again. the kitchen-table talk about
trying for a baby 5 times (three of them ending in the same adoption pamphlet), the no-note
casserole 5 times over the life, the snowed-in neighbour 4, the attic box 4, the anniversary walk to the Falls Overlook three times in a row with the same
choice, and 5 funerals at St. Agnes.

**Elder (15).** The strongest stretch. At 61 he writes to the town in the archive's drawer of
dead letters, leaves the house "to the first child born in it after you're gone" (the
lawyer: "My grandmother used to say something like that"), and chooses BACK SOON. for his
stone. The pill organizer ("Some days are Tuesday twice"), the school-project interview,
a retirement party at Lucky's where he tells Corner Store what he really thinks, the
Co-op bench, losing the eye-test letter in the fruit bowl. Seven of the 15 are adult
events still firing (casserole, snow, attic, anniversary, teenager, old friend).

**Death.** "Mid-sentence, on the bench outside the Co-op, while the price of feed was being
decided." His last words: "Don't let them sell the house." The stone reads:

    Back soon.
    Year 1 - Year 76

Achievements in the life: Everybody's Cousin, In Your Own Words. Remembered by 34 people,
2 children, 59 diaries.

`--check` on seed 1: **FAIL** (`adult_funeral_st_agnes`, `adult_good_year` and
`adult_try_for_a_baby` each fire 5 times). Every stage has content and the longest quiet
stretch is 5 years (about ages 7 to 12).

## Seeds 1 to 20

`first_life.py --seeds 20 --check`. Counts are life events per stage; `-` is a stage the life
didn't reach; quiet is the longest gap in years; maxrep is the most-fired event's count.

| seed | first life | died | cause | Inf | Chi | Ado | Adu | Eld | Dth | total | distinct | quiet | maxrep | check |
|---:|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
| 1 | Kyle Ives | 74 | Heart failure | 3 | 5 | 6 | 36 | 15 | 1 | 66 | 35 | 5 | 5 try_for_a_baby | FAIL |
| 2 | Josh Ellery | 75 | Heart failure | 3 | 4 | 6 | 33 | 16 | 1 | 63 | 32 | 6 | 5 good_year | FAIL |
| 3 | Amber Ellery | 93 | Illness | 3 | 5 | 6 | 37 | 30 | 1 | 82 | 37 | 5 | 6 good_year | FAIL |
| 4 | Renee Pike | 96 | Cancer | 3 | 4 | 4 | 29 | 30 | 1 | 71 | 30 | 6 | 6 good_year | FAIL |
| 5 | Chris Calloway | 79 | Drowning | 3 | 5 | 6 | 31 | 22 | 1 | 68 | 33 | 6 | 5 shovel_the_walk | FAIL |
| 6 | Erin Kettle | 97 | Fire | 3 | 5 | 6 | 28 | 31 | 1 | 74 | 32 | 6 | 6 good_year | FAIL |
| 7 | Kevin Abernathy | 102 | Old age | 3 | 6 | 6 | 34 | 34 | 1 | 84 | 36 | 6 | 6 good_year | FAIL |
| 8 | Chad Ives | 7 | Illness | 3 | 4 | - | - | - | 1 | 8 | 8 | 3 | 1 | ok |
| 9 | Troy Whitlock | 7 | Fall | 3 | 3 | - | - | - | 1 | 7 | 7 | 2 | 1 | ok |
| 10 | Stacy Calloway | 76 | Old age | 3 | 5 | 6 | 36 | 18 | 1 | 69 | 33 | 5 | 9 funeral_st_agnes | FAIL |
| 11 | Stacy Udall | 90 | Old age | 3 | 7 | 6 | 33 | 27 | 1 | 77 | 34 | 6 | 6 good_year | FAIL |
| 12 | Kelly Yoder | 67 | Illness | 3 | 4 | 6 | 43 | 8 | 1 | 65 | 31 | 4 | 7 funeral_st_agnes | FAIL |
| 13 | Jeff Lowry | 97 | Old age | 3 | 4 | 6 | 30 | 33 | 1 | 77 | 35 | 6 | 6 good_year | FAIL |
| 14 | Jeff Thorne | 103 | Heart failure | 3 | 4 | 6 | 40 | 36 | 1 | 90 | 38 | 7 | 6 good_year | FAIL |
| 15 | Mike Garrow | 75 | Influenza | 3 | 4 | 5 | 36 | 16 | 1 | 65 | 31 | 7 | 7 funeral_st_agnes | FAIL |
| 16 | Jeff Finch | 83 | Old age | 3 | 7 | 6 | 33 | 24 | 1 | 74 | 36 | 5 | 5 try_for_a_baby | FAIL |
| 17 | Jessica Abernathy | 87 | Influenza | 3 | 4 | 6 | 30 | 28 | 1 | 72 | 34 | 6 | 6 good_year | FAIL |
| 18 | Kyle Abernathy | 98 | Heart failure | 3 | 5 | 6 | 30 | 29 | 1 | 74 | 32 | 7 | 6 good_year | FAIL |
| 19 | Tina Sutter | 71 | Pneumonia | 3 | 4 | 7 | 37 | 11 | 1 | 63 | 31 | 4 | 7 funeral_st_agnes | FAIL |
| 20 | Zoe Udall | 61 | Influenza | 3 | 6 | 5 | 31 | 1 | 1 | 47 | 24 | 5 | 5 try_for_a_baby | FAIL |

**18 of 20 fail, all on repeats only.** No life reaches a stage with zero events and no
life goes more than 7 years without one. The two that pass are the two children who die
at 7. Ids over 4 fires, by number of lives: `adult_good_year` 15, `adult_try_for_a_baby` 12,
`adult_anniversary` 12, `adult_shovel_the_walk` 11, `adult_spring_attic` 10,
`adult_funeral_st_agnes` 9 (9 times in seed 10), `adult_courier_year_review` 1.

Coverage over the same 20 first lives. *Waiting* = needs the sim (`--narrative-report`);
*later life* = a trigger that needs a past life (`soul.lives >= 2`, `soul.previous`, a past
home), so it can never fire in a first life; *pool* = what a first life can draw from.

| stage | authored | waiting | later life | first-life pool | fired at least once | fires per life | distinct per life |
|---|---:|---:|---:|---:|---:|---:|---:|
| Infant | 11 | 4 | 4 | 3 | 3 | 3.0 | 3.0 |
| Child | 22 | 9 | 3 | 10 | 4 | 4.8 | 3.5 |
| Adolescent | 14 | 7 | 1 | 6 | 6 | 5.8 | 4.9 |
| Adult | 44 | 16 | 2 | 26 | 19 | 33.7 | 12.3 |
| Elder | 14 | 2 | 0 | 12 | 12 | 22.7 | 14.6 |
| Death | 15 | 0 | 0 | 15 | 9 | 1.0 | 1.0 |

(Per-life numbers are over the lives that reached the stage: 20 for Infant, Child and Death,
18 for the rest. Elder counts include Adult events that also fire in Elder via `alsoStages`.)

## What's missing, by stage

Ranked by what a player of the slice will feel first.

1. **Adult repeats (all 18 adult lives).** An adult stage averages 33.7 moments but only
   12.3 different events, so each comes round about 2.7 times. Six events do most of it:
   `adult_good_year` 95 fires in 18 lives, `adult_anniversary` 91, `adult_try_for_a_baby` 84,
   `adult_shovel_the_walk` 82, `adult_funeral_st_agnes` 81, `adult_spring_attic` 79. Seed 1
   takes the same anniversary choice three times running. Write about 15 more always-live
   adult moments on conditions the sim already tests (job, household, children's ages,
   neighbours, opinions), and give the six a second and third text variant each so a
   repeat at least reads differently. Whether their cooldowns should be longer is a data
   call for the studio lead; this card didn't change them.
2. **The young-adult hole, ages 18 to 25.** The longest quiet stretch of 12 of the 20 lives
   starts at 18 or 19 and runs 5 to 7 years. In the same window: `adult_graduation` fires in
   0 of 18 lives (trigger needs `self.flag.inSchool` at exactly `schoolEndAge`),
   `adult_own_wedding` is waiting on the sim although every adult life has a wedding record,
   `adult_buy_house` fires 0 times, and `adult_baby_born` fires 4 times for about 40 children
   born to these 18 people (its trigger is "a Birth fact today", and the director looks once
   a week). Write leaving home, a first real job, a first place, and a "your friends are
   getting married" beat; ask Sim why graduation and baby_born almost never hold.
3. **Infancy is identical in every life.** All 20 lives get exactly `inf_first_steps`,
   `inf_first_word` and `inf_quarter`, in that age band, and nothing else: the first-life
   pool is 3 (4 more wait on the sim, 4 more need a past life). It's the opening of the
   game. Write 4 to 6 more infant moments on implemented conditions (household size,
   siblings, parents' jobs, house condition, culture) so two runs don't open alike.
4. **Childhood after 7 is thin.** 4 events fire across all 20 lives (`child_first_day_school`
   and `child_barrel_legend` in 20, `child_sled_church_lane` in 20 with 37 fires,
   `child_school_bully` in 11), at 3.5 distinct per life over 9 years. Ages 8 to 12 are
   mostly empty: 4 lives have their longest quiet stretch there (between ages 5 and 12). Six live
   child events never fired (`child_new_sibling` 0 despite siblings being born, so its
   30-day window looks starved like `adult_baby_born`; `child_three_signs`,
   `child_held_back`, `child_late_fee`, `child_halloween_locked`, `child_school_closed`
   are narrow by design), and 9 wait on the sim. Write 5 or so ages 8-12 moments on
   `school.open`, friends, siblings and household.
5. **Elder borrows from Adult.** 193 of 409 Elder moments (47%) are Adult events firing
   through `alsoStages` (the casserole, the snow, the attic, the anniversary). The 12
   elder-only events all fire, but `elder_retirement` reaches only 5 of 18 elders and
   `elder_widowed` 3. Write elder-only versions of the recurring ones (grandchildren,
   the bench, outliving friends) so old age sounds old.

Also seen, smaller: Adolescent is healthy (6 of 6 first-life events fire, 5.8 per life) but
`teen_first_crush` fires about twice a life (35 in 18) with nothing else in its slot; 7 teen events
wait on places (prom at the Rivoli, Quarry Lake, the Iron Bridge). Death is fine for the
slice: one moment per death, every cause seen in these 20 runs has its own scene (9 of 15
fired; the rest are causes that didn't come up: car accident, killed, childbirth, infant
illness, old age alone, a risk death). None of the 20 lives' text failed to map back to an
event id.

## Beat cards: not visible in a headless run yet

The moment-to-moment beat cards (`beats.json`: 8 decks, 127 cards) can't be shown from a
seeded headless tool today. `Libs/Gameplay` has the dealer (`parseBeatBook`, `dealBeat`,
`milestoneText`, `factMilestone` in `ItsHistoryGameplay/Beats.h`), but neither headless tool
calls it: `its_history_gameplay_simrun` plays school and work seasons against the real sim
without loading `beats.json`, and `its_history_gameplay_proto` traces pacing only. The only
code that deals from the shipped file is the `shippedBeatsMatchConfig` unit test.

What it would take (a Gameplay card, `Libs/Gameplay/Tools/GameplaySimRun.cpp`): a
`--beats Data/Narrative/beats.json` flag that parses the book, and at each school or work
played day in the agent's season loop builds a `BeatAsk` (deck `School` or the workplace
name, stage, career level, life number, person seed, played day), prints the dealt card and
the choice the scripted style takes, plus the chapter card at each stage change and
`milestoneText` for facts that pass `factMilestone`. Then this tool can fold beats into the
per-stage digest.

Until then, what a dealt card looks like, straight from the file (not from a run):

> **School (child):** Spelling bee. Your word is 'necessary'. The whole gym is very quiet.
> [Spell it slowly] One C, two S's. Mrs. Kettle nods like you've done her a personal favor.

> **Hollow Creek Farms (levels 1-3):** A cow is calving in the cold and the vet is an hour out.
> [Pull the calf yourself] Both of them live. You don't feel your hands until supper.
