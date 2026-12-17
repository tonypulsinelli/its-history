# It's History: Audio bible

**A game by Apoth/TP.** Audio direction for the music, ambience, UI and sound effects of *It's History*, the UE5 life sim played across many lives in one town.

Board card: AUD-01. Status: first draft, 2026-12-16. Everything here is a Proposal until Apoth/TP sign it off, except where it restates a decision from the [design bible](https://claude.ai/artifact/4Hkk1g5e699tNYG2ZXzXBu). The [playable demo](Demo/index.html) ([hosted copy](https://claude.ai/artifact/RXbBF8o2531Lz6euVHKoGA)) plays the motif, stingers, adaptive score, town ambience and UI sounds described below, all generated in the browser.

Companion files in this folder:

| File | What it is |
|---|---|
| `Demo/index.html` | Playable sketch: motif across lives, adaptive score, stingers, ambience, UI. Pure Web Audio, no samples. |
| `Libs/Audio/` (repo root) | Engine-independent C++17 for the rules in this bible (motif per life, mood choice, ambience mix). The UE5 audio layer calls it; its tests pin it to the tables below. |
| `Data/Audio/sfx_list.csv` (repo root) | Full sound list: 151 entries with trigger, variation count and build tier. |
| `Data/Audio/audio_params.json` (repo root) | The parameter contract between the sim, the audio layer and MetaSounds. |
| `LICENSES.md` | Allowed sound sources and the licence log. Everything here today is original. |

Build and test the core: `cmake -S Libs/Audio -B build/audio && cmake --build build/audio && ctest --test-dir build/audio --output-on-failure`

---

## 1. The sound of the game in one paragraph

The town should be a place you lose yourself in, and it sounds like one: rich, close and alive, warm and a little worn, like a home recording of a place you used to live. The score is small-ensemble and acoustic at heart (parlour piano, nylon guitar, celesta, a string quartet, a town brass band) with the 80s and 90s woven through it the same way they're woven through the streets: a Juno-style pad under the piano, an FM electric piano for teenagers, cassette wow on everything. One short melody, **The Thread**, belongs to the player's soul and comes back in every life, changed by how the last life ended. The town's own sound tells you how it's doing before anyone says a word: lawnmowers and porch radios when it's thriving, wind, pigeons and an unrung church bell when it isn't. The tone is the game's tone: warm, small-town, and allowed to be darkly funny.

### Pillars

1. **The Thread is you.** One motif, heard in every life, never quite resolving while the run lasts.
2. **The town is audible.** Every building's upkeep, the population, and the town's culture are in the ambience mix. A player with eyes closed should be able to tell a thriving town from a dying one.
3. **The music ages with you.** A life's score starts fresh and picks up tape wear as the character grows old. Rebirth wipes the tape clean.
4. **Immersion first.** Close to your character the town is full-size and detailed: every house, car and voice placed in space. Pull the camera out to street view and the mix calms and tightens so the score and the town's overall health read clearly. Never cute for its own sake.
5. **Ink, pencil, amber.** The three UI colours have three sound materials, so the player hears what their character knows (ink), what only they remember (pencil) and what a past life left behind (amber).
6. **Original everything.** All music is composed for the game. Era colour comes from instruments and production (drum machines, FM keys, tape), never from quoting or imitating existing songs. Porch radios, arcade machines and TV jingles are original pastiche written in-house.

---

## 2. The Thread: the recurring motif

### The head (never changes)

Four notes over a pickup and one bar of 4/4, in the life's key:

| Note | Scale degree | Length | Feel |
|---|---|---|---|
| 1 | low 5 | eighth (pickup) | a breath in |
| 2 | 3 | dotted quarter | up a major sixth: the reach |
| 3 | 2 | eighth | a step down |
| 4 | 6 | half | a leap up and a hold: the question |

The head ends on the 6th, an open, slightly wistful note. It is the soul: it plays identically in every life of the run.

### The tail (how the last life ended)

The second bar answers the head, and its shape comes from how the previous life ended. Every tail fills exactly one bar. **No tail ever lands on the tonic**: the thread doesn't tie off while you're still being reborn.

| Previous death | Tail | Why |
|---|---|---|
| First life of the run | 5 (whole bar) | Nothing to remember yet: an open question |
| Old age | 5, 3 | Settles gently, but not home |
| Illness | 5, 4 | Suspended; it wants to fall and doesn't |
| Accident | flat 6 bending to 5 | A sudden wrong note that corrects itself |
| Killed by another | flat 7, flat 6, 5 | Falling, darker |
| Childbirth | 5, 6, 5 | A turn around the same note: given, not taken |
| Any rebirth through a causal loop | the head's notes backwards (6, 2, 3, low 5) | The loop closes on itself: the melody turns back the way it came |

The game maps the sim's `Person::deathKind` (illness, old age, childbirth, accident, killed, suicide) to these rows with `iha::deathKindFromSimKind()`. Suicide gets the neutral open tail: the music never marks it. `iha::deathKindFromCause()` is a fallback for free cause text.

### Keys walk around the circle

Life 1 is in D. Every new life moves up a perfect fourth (D, G, C, F, B flat, ...), folded into one octave so the melody always sits in the same register. After twelve lives the run is back in D, having visited every key once. Long-run players feel the drift without needing to know why.

### Variants for specific moments

| Variant | Where it plays | What changes |
|---|---|---|
| **Wrong About Me** | Overhearing a story about your past life that gets it wrong | The 2 in the head becomes a flat 2: one note out, like a misremembered tune |
| **The Ledger** | Memory beats (headstone, diary, old house) | The tails of the last four lives, each in its own key, played as a faint counter-line in amber timbre |
| **Here Lies Me** | Standing at your own headstone | That life's tail alone on felt piano, then silence |
| **Nobody left** | The run ends (Extinction) | The head without its last note. The question isn't even asked. |
| **Credits** | End credits | The only time the thread resolves to the tonic |

### Where the motif appears

- **Rebirth:** the new life's full motif on music box, the first thing the player hears in each life.
- **Title theme:** the head on parlour piano, unaccompanied, then the score enters.
- **In the score:** the head is the opening gesture of every main cue, reharmonised by mood. The tail appears in Calm, Tender and Grief cues only, at most once every two minutes, so it stays special.
- **UI:** UI tones are tuned to the life's key and use motif notes (see section 6), so even the menus hum the thread.
- **Achievements:** the town brass band plays the head.

---

## 3. Adaptive score

### Life-stage palettes

Each life stage has its own ensemble and tempo. The motif's lead voice changes with it.

| Stage | Ages | Lead voice | Ensemble | Tempo | Era colour |
|---|---|---|---|---|---|
| Infancy | 0-3 | Music box | Celesta, soft pad, felt piano | 72 | Lullaby, mostly reverb tail |
| Childhood | 4-12 | Toy glockenspiel | Ukulele, recorder, hand claps, pizzicato strings, woodblock | 92 | Saturday-morning cheer |
| Adolescence | 13-17 | FM electric piano | Drum machine, chorused clean guitar, synth bass, Juno-style pad | 100 | The 80s/90s bedroom |
| Adulthood | 18-60 | Parlour piano | Nylon guitar, upright bass, brushed kit, string quartet, Rhodes, occasional brass | 84 | Warm modern chamber with 80s pad underneath |
| Old age | 61+ | Felt piano | Solo cello, sparse harmonium, tape-worn pad | 72 | Home recording, slower, more space |

### Moods

Eight moods. The game scores each one every frame from the sim (who you're with, what you just did, what's in view) and the `MoodSelector` picks one with hysteresis so the music doesn't flicker: a new mood must beat the current one clearly for four seconds before it takes over. Grief and Uncanny take over at once because they mark moments.

| Mood | Comes from | Harmony | Texture |
|---|---|---|---|
| Calm | Default daily life | I, iii, IV, iv (the 80s minor plagal), I/5, vi, ii7, V7sus | Bed plus melody; tail allowed |
| Social | Conversation, crowds | I, V/vii, vi, IV | Rhythm layer up, call-and-response figures |
| Tender | Romance, family warmth (never explicit) | IVmaj7, iii7, vi9, V/IV | Strings, rubato feel, tail allowed |
| Mischief | Sabotage, rumours, pranks | Chromatic walking bass under I to flat VI | Pizzicato, bassoon, woodblock: a sneaky comic patter. This is where the dark comedy lives. |
| Tension | Arguments, feuds, danger | i, flat VI, iv, V | Low pulse, muted piano ostinato |
| Grief | Deaths, funerals, graves | IV, iv, I (slow) | No pulse, piano and cello only |
| Uncanny | Slips, past-life traces in view | Whole-tone wash | Reversed piano, detuned music box, no pulse |
| Celebration | Weddings, festivals | I, IV, V, I | Town brass band, claps |

Tempo follows the life stage, nudged by mood: Mischief +6 BPM, Tension +4, Celebration +8, Uncanny -6, Grief -10 (never below 56). Moods are reharmonisations of the same material, not separate songs, so a switch at a bar line always sounds like the same piece turning.

### Vertical layers

Every cue is built from four stems driven by the mood's intensity, which is 0.2 + 0.8 x the winning mood score (0 to 1):

| Layer | Contents | Fades in at intensity |
|---|---|---|
| Bed | Pad, sustained harmony | always on |
| Melody | Motif and counter-melodies | 0.15 to 0.45 |
| Rhythm | Bass, drums, ostinato | 0.25 to 0.55 (never in Grief or Uncanny) |
| Colour | Brass, bells, the era instrument | 0.6 to 0.9 |

### Time of day

Morning cues are brighter (higher voicings, more glock and guitar). Evening cues drop an octave and add the Rhodes. At night the music thins to the bed and melody and the ambience leads.

### The music ages with you

The music bus runs through a tape-wear chain whose settings follow the character's age (`iha::tapeWearForAge`): wow and flutter deepen, high frequencies roll off from 18 kHz toward 5 kHz, and tape hiss rises. A newborn's score is pristine; an 85-year-old's sounds like a cassette played a thousand times. Rebirth snaps it back to new. This is the audio twin of the era colour grade.

### Silence is a mood too

At most 60% of play time has score. The rest belongs to the town. After any cue ends, the director waits 30 to 90 seconds (seeded, see section 9) before the next unless a stinger or mood change demands one.

---

## 4. Stingers: death, the years, rebirth

All stingers are quantised on the music clock (Quartz) so they land musically, and all of them duck the ambience through a control-bus mix.

| Moment | Cue | Quantised to |
|---|---|---|
| **Death** | The score stops on the next beat. The head plays once on felt piano; its last note slows like a tape machine losing power, then two seconds of silence. | Next beat |
| **The Years** (time-skip) | Tape rewind wash with clock ticks that accelerate; under it the town ambience crossfades from the old state to the new. The town church bell strikes once per decade of the gap (rounded, 1 to 8 strikes), so a 34-year gap is three strikes. Length grows with the log of the gap: about 5 s for 2 years, about 14 s for 80. | Immediate, then bell strikes on beats |
| **N years later** (title card) | One low church bell and the room tone of the new town. | On the card |
| **Rebirth** | The new life's motif on music box, in the new key, then a baby's first breath. | Next bar |
| **Closed loop** (Your Own Father / Mother / Grandchild) | The death stinger played backwards, then the motif forwards with the palindrome tail. The Years is skipped, as the loop skips the gap. | Next bar |
| **Nobody left** (run ends) | Wind, then the music box head without its last note. Then the empty-town ambience, then the last headstone. | Immediate |

The time-skip establishing pan carries no score: it is the town ambience at the new state, so the first thing the player learns about the gap is how the town sounds.

---

## 5. Town ambience

The town is mixed from ten layers whose gains come from the sim every frame (`iha::computeParams`). The per-building layers come from building emitters placed on every lot.

| Layer | Driven by | Thriving town | Dying town |
|---|---|---|---|
| Air | Inverse of population, nearby decay | Light breeze | Hollow wind through empty streets |
| Birds | Time of day; less near decay | Dawn chorus, songbirds | Fewer, wilder |
| Insects | Night, evening, decay | Crickets at night | Crickets by day in empty lots |
| Walla | Population, daytime, trust; less with fear | Main-street chatter in Townspeak | A voice or two, far off |
| Kids | Population, daytime, romance culture; gone with fear | Playground, bikes | None |
| Traffic | Population times prosperity | Steady cars, 80s sedans next to EVs | An occasional old car |
| Upkeep | Occupied, well-kept buildings near you | Lawnmowers, sprinklers, porch radios, TV through windows | None |
| Decay | Decayed buildings near you | None | Flapping tarps, broken-window whistle, dripping gutters |
| Crows | Heavy decay, emptiness | None | Crows on the ruins |
| Landmarks | Fades in with population (full at about 45 people); the church bell only rings with 20 or more people and a church that isn't derelict | School bell, hourly church bell, distant train | Silent: the bell stops |

### Each building's sound follows its wear

Building emitters choose their sound set from the sim's `BuildingStage` (thresholds 80 / 60 / 40 / 20 / 5):

| Stage | Condition | Emitter sounds |
|---|---|---|
| Pristine / kept | 80-100 | AC unit hum, TV through the window, sprinkler, porch radio |
| Worn | 60-80 | Squeaky screen door, gutter drip after rain |
| Shabby | 40-60 | Flapping tarp, loose shutter |
| Derelict | 20-40 | Wind across broken glass, pigeons inside, rattling chain |
| Ruin | 5-20 | Groaning timber, settling rubble, crows |
| Empty lot | 0-5 | Tall grass and insects |

### Culture is audible

| Culture value high | You hear |
|---|---|
| Trust | People greeting each other, doors left open, more walla |
| Romance | Porch radios, laughter, more kids |
| Prosperity | Construction, cash registers, more traffic |
| Fear | Fewer kids, deadbolts, dogs barking more, quieter streets |
| Memory | The church bell rings for anniversaries of deaths |

### Era anchors

The 80s and 90s live in specific objects that keep sounding into the modern day: neon buzz at the video store and diner, rotary phones in older houses, carburetor sedans, an arcade's chiptunes through a door, typewriters at the town hall. Modern objects (EV hum, phone vibrations, smart doorbells) sit next to them. The mix of old and new object sounds is per building and per household, not a global era switch, matching the decision that the era is one blended look.

### The street-view mix

The mix follows the camera. As the camera rises above 40% of its height range, a street-view control-bus mix fades in: dynamic range compresses, stereo width narrows, distant sources lose low end, reverb gets shorter and drier, and the music sits a little more forward, so the town reads as a whole. Close to the character the mix is fully immersive again. Memory beats always force the close mix. (If World art keeps a tilt-shift look, this mix leans further toward a gentle diorama sound; the amount is one control bus.)

---

## 6. UI sound language

Three materials for the three UI colours, plus wood and brass for the toy-town interface.

| Material | Used for | Sound |
|---|---|---|
| **Ink** (blue #2F7FD1) | What this life knows: new Notebook topics, usable dialogue | Fountain-pen nib, close and dry, plus a low tuned ink drop |
| **Pencil** (grey #8B867C) | What only the player remembers | Graphite on paper, airy, distant, slightly filtered |
| **Amber** (#E8A33D) | Objects left by past lives | Vinyl crackle tick and a tape-saturated bell |
| Wood | Radial menu, needs, relationships | Wooden pegs, beads and blocks: a model-town toybox |
| Brass and clockwork | Time controls | Clock escapement and gears |
| Typewriter | Front-end menus | Typewriter keys, carriage-return bell on confirm |

Rules:

- **Tuned to the life.** Every pitched UI sound uses notes of the motif in the current life's key. Hovering the radial menu walks up the head.
- **Short.** Under 150 ms except signature moments (ink from pencil, achievements, omens).
- **Never a buzzer.** "Not allowed" is a pencil eraser. Trying to say something your character can't know is a pencil tap and a held breath.
- **One way to find rare events.** Each new omen in the Notebook plays the same radio-tuning-plus-music-box cue, so the decided rule ("one consistent way to discover them") is audible as well as visible.
- **Signature moment:** pencil turning into ink, when a past-life memory gets a this-life source. The graphite scratch turns into a nib scratch and lands on one motif note.

---

## 7. Voices: Townspeak

Characters speak an invented gibberish language, Townspeak, recorded by a voice cast covering infant, child, teen, adult and elder for at least six adult voices. It carries emotion, never information, which supports knowledge gating: nothing a character says can leak words the player could misread. A character's voice ages with them (same performer recorded at age bands, or pitch and formant shifting from adult takes). Intimacy is never voiced; romance stays at warm, playful flirting.

---

## 8. Full sound list

All 151 entries are in [`Data/Audio/sfx_list.csv`](../../Data/Audio/sfx_list.csv) with ID, category, description, trigger, variation count, build tier (Slice, Early access, Full) and notes. Summary:

| Category | Entries | Vertical slice |
|---|---|---|
| UI | 32 | 24 |
| Music stingers | 17 | 8 |
| Ambience | 29 | 19 |
| Buildings | 17 | 15 |
| Foley | 31 | 19 |
| Voice | 13 | 10 |
| Events | 12 | 1 |

---

## 9. UE5 implementation: MetaSounds, Quartz and Harmonix

Target: UE 5.8 (the version on Tony's PC). The UE5 vertical-slice studio owns integration; the audio studio delivers the MetaSound assets, this spec, the `Libs/Audio` library and the parameter contract in `Data/Audio/audio_params.json`.

### Plugins

| Plugin | Use |
|---|---|
| MetaSounds | Every music, ambience and UI source |
| Quartz (built into the audio mixer) | Sample-accurate music clock; stinger and UI quantisation |
| Harmonix | Music Clock component and MIDI playback inside MetaSounds, for the motif and stems as MIDI driving sampled instruments |
| Audio Modulation | Control buses and bus mixes for the street-view mix, Notebook duck, memory beats, time-skip |
| Audio Gameplay Volumes | Interiors, the cemetery, building emitters |
| Audio Insights | Profiling and debugging in editor |

### Slice first, director second

For the vertical slice, Slice's `UIHAudioSet` data asset maps event names to sounds. `UIHSimSubsystem` fires `Fact.<Kind>`, `Verb.<Verb>`, `Verb.Failed`, `Phase.<Phase>`, `Achievement`, `UI.Focus` and `Speed.<Speed>` (see Slice's `Docs/INTEGRATION.md`, in their vertical-slice PR). Audio fills that asset with the slice sounds from `Data/Audio/sfx_list.csv` (UI events map to the `UI_*` rows, `Phase.*` to the `MS_*` stingers, `Fact.*` and `Verb.*` to foley and voice). The slice set is 87 files (64 in AUD-02, then time-skip and vehicle sounds) listed in `Data/Audio/slice_manifest.json`, rendered by `Tools/render.mjs` and imported by `Game/Scripts/ith_audio_import.py` into `DA_ITH_AudioSet` (card AUD-02). The full director below is a follow-up card after the slice PR merges, binding the same subsystem delegates and seeding its `FRandomStream` from the subsystem's `GetSeed()` plus the life number.

### Architecture

```
Sim (ih::Simulation)                    engine-independent, deterministic
   |  snapshot each frame + events (death, birth, loop, fact, slip)
   v
UIHAudioDirector (UGameInstanceSubsystem, module ItsHistoryAudio, Audio studio; card AUD-03)
   |-- builds iha::Snapshot from the sim + camera
   |-- iha::MoodSelector  -> mood
   |-- iha::computeParams -> layer gains, tape wear, miniature, bpm
   |-- iha::motifForLife  -> motif notes (int array) for this life
   v
 MetaSound parameters + Control Bus values + Quartz-quantised one-shots
   |
   |-- MS_Music_Director     one MetaSound source for the score: 4 stems x 8 moods,
   |                         stage palette selected by int input, crossfades on bar
   |-- MS_Motif              plays an Int32 array of MIDI notes + Int32 array of
   |                         lengths on the clock through the stage's sampler
   |-- MS_Amb_Bed            the town layers with float gain inputs
   |-- MS_Bld_Emitter        one per building, Stage int input picks its set
   |-- MS_Stinger_*          death, years, rebirth, loop, run end
   '-- MS_UI_*               tuned UI one-shots, Tonic int input
```

### Quartz and the music clock

- One clock, `IH_Music`, 4/4, BPM from the life stage. Tempo changes happen only at the start of a bar, ramped over one bar.
- Mood changes queue on the next bar boundary (`PlayQuantized` with Bar quantisation).
- Death stops on the next beat. Rebirth, loop rebirth and achievement fanfares wait for the next bar. UI one-shots are not quantised (latency matters more) but are tuned.
- The time-skip's bell strikes are spaced evenly across the rewind (at least 0.9 s apart) on a temporary clock, so they fill the cue whatever the gap.

### Mixing

| Submix | Contents | Notes |
|---|---|---|
| Music | Score, stingers | Tape-wear chain here (wow/flutter delay mod, low-pass, hiss) |
| Ambience | Bed, building emitters, landmarks | Street-view mix applies here hardest |
| World | Foley, events | |
| Voice | Townspeak | Ducks Music -4 dB and Ambience -3 dB |
| UI | All UI | Never affected by the street-view mix or tape |

Bus mixes: `CBM_Miniature` (street-view mix, camera height), `CBM_Notebook` (music -6 dB, ambience low-passed while the Notebook is open), `CBM_MemoryBeat` (ambience -10 dB, Ledger up, force close mix), `CBM_TimeSkip` (everything but the stinger out), `CBM_Slip` (brief music duck).

Loudness target: -23 LUFS integrated for home play (in line with common console guidance), true peak -1 dBTP. Dialogue (Townspeak) sits around -24 LUFS short-term.

### Budgets

- 48 real voices on PC min spec, 64 recommended; building emitters virtualise beyond 30 m and only the nearest 12 play.
- Audio thread CPU under 1.5 ms per frame on target hardware.
- Streaming: score stems and ambience beds stream; UI, foley and stingers stay resident.

### Determinism

The sim must stay replayable, so **audio must never draw from `World::rng`**. All audio randomness (round-robins, cue spacing, bird timing) uses its own `FRandomStream` seeded from the run seed and life index. The motif itself has no randomness: it's a pure function of the soul's history.

### Content naming

`MS_` MetaSound source, `MSP_` MetaSound patch, `SW_` sound wave, `SC_` sound class, `SCC_` concurrency, `CB_` control bus, `CBM_` bus mix, `SA_` attenuation, `SM_` submix. Folders (inside Audio's own `Game/Content/ItsHistory/Audio/`): `/Game/ItsHistory/Audio/{Music, Stingers, Ambience, Buildings, UI, Foley, Voice, Events}`.

---

## 10. Vertical slice audio scope

The slice proves "two lives, one gap, find your own headstone". Audio needs:

1. Adulthood, old age and childhood palettes; moods Calm, Social, Tension, Grief, Uncanny, Mischief.
2. The Thread for life 1 (first-life tail) and life 2 (tail from life 1's death).
3. Death, The Years (fixed 30-year gap: 3 bell strikes), title card, rebirth, closed-loop rebirth for Your Own Father.
4. Town ambience with all ten layers and the six building stages, for one neighbourhood of 10 buildings.
5. Memory beat, Here Lies Me, Ledger.
6. Ink, pencil and amber UI, radial menu, Notebook, time controls.
7. Townspeak: one child, two adult and one elder voice.

**Slice success test, audio version:** a playtester in life 2 stops walking when they hear a melody they recognise from life 1 at the cemetery, before they've read the headstone.

---

## 11. Open questions for Apoth/TP

1. Is the motif's mood right: wistful with a wink, rather than tragic? (Listen in the demo.)
2. Should the town brass band be a visible in-world band that you can join, or only in the score?
3. Is Townspeak (invented gibberish) right for voices, or should characters be silent with text bubbles?
4. Should the 12-life key cycle get an achievement when it returns home ("Full Circle")?

*A game by Apoth/TP.*
