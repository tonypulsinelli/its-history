# It's History: Animation Pipeline

Creator: Apoth/TP
Owner: Character Studio, Animation
Data: `Data/Characters/animations.csv` (259 rows: 117 P0, 138 P1, 4 P2)
Engine: Unreal Engine 5 (Motion Matching, Animation Blueprint, IK Retargeter, Motion Warping, Contextual Animation, Animation Budget Allocator)

Anything marked **(proposal)** is a studio recommendation that has not been signed off yet. Everything else follows from the brief: one character lived from birth to death across a 12-24 hour life, reincarnation into a new family in the same small town, a high three-quarter camera, MetaHuman-based characters with natural proportions (head about 1/7.5 of adult height; art style "Lived-in Real", Tony 2026-12-16; a Stylised profile stays in code as an option, see `CHARACTERS.md`), comedy and drama, M rating with all intimacy off-screen and all deaths handled tastefully.

---

## 1. Goals

1. **Readable from 15-25 m up.** The camera lives high and three-quarter. If a pose doesn't read as a silhouette the size of a thumbnail, it doesn't ship.
2. **One body, a whole life.** The same person is a baby, a teen and an elder. Animation has to keep their personality (traits, mood) readable at every stage.
3. **Immersive first, readable always.** Motion must hold up in close-up (the bar is maximum quality and immersion, Tony 2026-12-16) and still read from the high camera: clear poses, clean mocap, no floaty noise. If the Stylised profile is chosen, timing gets snappier (section 8).
4. **Comedy and drama side by side.** Comedy beats get snappy anticipation. Drama beats (funerals, uncanny recognition, the soul lift) get held poses and stillness.
5. **Tasteful by construction.** The rules on intimacy and death are part of the clip list and camera grammar, not left to polish later.

---

## 2. Rig strategy

### 2.1 Recommendation: one shared skeleton for all seven stages, plus proportion profiles

**Recommendation:** use a single UE5 skeleton, `SK_IH_Human`, for every stage from baby to elder. Get each stage's proportions from bone-length offsets (**proportion profiles**) plus mesh morphs. Do **not** build a separate baby skeleton.

The skeleton is the MetaHuman body rig. Adults and teens use MetaHuman bodies and faces directly; children, toddlers and babies use studio-built bodies on the same skeleton (MetaHuman has no official child bodies). Whether proportions are Natural or Stylised is a per-stage profile on top (see `CHARACTERS.md`), so the animation set does not fork.

Why one skeleton:
- Every pose asset, montage, notify, IK rig, Control Rig and Motion Matching schema is authored once.
- Paired interactions (hug a toddler, carry a baby, hold an elder's arm) only need socket and height maths. Cross-skeleton syncing isn't needed.
- Aging transitions can cross-fade proportion profiles under VFX without swapping actors. See 2.4 for the one exception.
- The Animation Sharing and Budget Allocator setups (section 10) work best with one skeleton.

Why not a separate baby skeleton: a baby's range of motion (crawl, wobbly sit, being held) is narrower but not structurally different. A second skeleton doubles the retarget, IK and paired-scene maintenance for only 2 of the 7 stages.

**The one caveat (proposal):** babies (0-1) get their own *animation set* and their own Motion Matching database (crawl, lie, sit, held poses), authored on the shared skeleton with the `baby` profile applied. They play none of the walking locomotion.

### 2.2 Bone structure

- Body: MetaHuman-derived spine (5), neck (2), head, clavicles, arms with twist bones, hands with full fingers (3 joints by 5), legs with twist bones, ball joints.
- Added (proposal): `prop_r`, `prop_l`, `carry_chest`, `carry_hip_l`, `cane_r`, `spine_belly` (morph driver only, never skinned for shape), `root_motion`.
- Face: driven by ARKit-style curves on the head mesh (section 6). No extra face bones on the body skeleton beyond `jaw` and `eye_l`/`eye_r`, which stay for look-at.
- Virtual bones: `VB_hand_r_to_prop`, `VB_foot_l_ik`, `VB_foot_r_ik`, `VB_hand_l_ik`, `VB_hand_r_ik` for IK and Motion Warping targets.

### 2.3 Proportion profiles

Each stage has a `UIH_ProportionProfile` data asset. It holds per-bone length scales, which are applied as translation offsets on the reference pose in a post-process AnimBP. The profile also stores the matching mesh morph targets.

| Stage | Height vs adult | Head share | Key bone offsets (proposal values) |
|---|---|---|---|
| baby | 0.32 | ~1/3 | thigh/shin 0.45, upperarm 0.5, spine 0.55, neck 0.4 |
| toddler | 0.48 | ~1/4 | thigh/shin 0.6, upperarm 0.62, spine 0.65 |
| child | 0.66 | ~1/5 | thigh/shin 0.72, spine 0.75 |
| teen | 0.92 | ~1/5.7 | limbs 0.95, clavicle 0.92 (narrow) |
| young_adult | 1.00 | ~1/7.5 (Stylised ~1/6) | reference |
| adult | 1.00 | ~1/7.5 (Stylised ~1/6) | spine_03 +3% forward curve, pelvis width +4% |
| elder | 0.95 | ~1/7.3 (Stylised ~1/5.8) | spine curve +12% (stoop), neck forward, knees soft bias |

Rules:
- Proportion profiles change bone **lengths** only, never rotations. Stage-specific posture (an elder's stoop, a toddler's wide base) is done with additive pose layers so it can be blended or removed per trait. A spry elder stands straighter, for example.
- The IK Retargeter maps MetaHuman-proportioned mocap onto each profile with one IK Rig per profile: `IKR_IH_Baby`, `IKR_IH_Toddler`, `IKR_IH_Child`, `IKR_IH_Teen`, `IKR_IH_Adult`, `IKR_IH_Elder` (young_adult and adult share one). Retarget chains are pelvis, spine, neck, head, arms, legs and fingers. Foot and hand goals are pinned so contacts stay planted after the stride changes.
- Offline batch retarget produces stage-specific variants only when the notes column says "per-stage variants". Everything else retargets live at runtime with the profile applied.

### 2.4 Aging transitions

1. The sim emits `Event.Aging.StageAdvance(from, to)`.
2. Play the `aging_*` montage (about 3 s). At the VFX peak (a sparkle twirl, which hides the silhouette for about 0.4 s), lerp the proportion profile and morphs over 8 frames, swap the clothing set, and switch the stage tag the Motion Matching database queries use.
3. **Baby to toddler** is the only transition that swaps the animation set (baby database to toddler database). It still uses the same skeleton.

---

## 3. Locomotion: Motion Matching

- One **Pose Search Schema** for walking stages (`PSS_IH_Biped`): trajectory at -0.3, 0, 0.3, 0.6 and 1.0 s, plus foot positions and velocities, pelvis velocity and a stage tag channel. Babies use `PSS_IH_Crawl`.
- **Databases** are split by stage and gait: `PSD_Child_Walk`, `PSD_Adult_Walk`, `PSD_Elder_Walk`, `PSD_Elder_Cane`, `PSD_Toddle`, `PSD_Crawl` and so on. Mood is a **tag** inside each database (happy, sad, angry, tired, neutral), not a separate database. The sim's mood channel biases the cost function, and the additive mood layer (section 4) covers the remaining difference.
- **Coverage pack** for each walking stage (`loco_start_stop_set`): starts, plants and stops, 45/90/180 pivots, a circle strafe at walk speed, and a short idle-to-walk. This pack is what makes Motion Matching look intentional instead of mushy.
- **Speeds are stylised (proposal):** walk 1.35 m/s, jog 2.6 m/s, run 3.8 m/s for adults, scaled by profile height. The town is small and the camera is high, so speeds sit slightly above real-world values to keep scenes lively.
- **Stairs** use a fixed 18 cm riser grid so stair cycles stay authored loops, not IK-stretched walks. Elders get a railing-hand IK target from the stair actor.
- **Sit and stand** are not Motion Matching. They are montages started by the interaction system with Motion Warping to the seat socket (section 5).
- **Cane:** the `cane_r` socket carries the prop. The cane tip has a planting IK goal that matches the left foot's contact phase. If the cane trait is removed, the elder falls back to `PSD_Elder_Walk`.

---

## 4. Animation Blueprint layering

`ABP_IH_Character` uses Linked Anim Layers so each stage and situation can swap pieces without touching the main graph.

```
[Motion Matching locomotion | Interaction montage slot (FullBody)]
        |
   Stage posture additive (elder stoop, toddler wide base)
        |
   Layered blend per bone, from spine_01 up  <-- UpperBody slot (carry baby, carry box, phone, tray)
        |
   Mood additive (happy/sad/angry/stressed; weight from sim mood intensity)
        |
   Personality fidget additive (nervous/proud/goofy/grumpy; random interval 6-20 s)
        |
   Breathing additive (rate driven by exertion/fear)
        |
   Look-at (head/neck/chest; targets: conversation partner, gossip subject, recognised object)
        |
   Foot IK + hand IK (Control Rig: props, railing, handshakes)
        |
   Proportion profile post-process
        |
   Face: ARKit curve layer (separate head AnimBP, copy pose from body)
```

Slots:
- `FullBody`: interactions, life events, aging, deaths.
- `UpperBody`: carries, phone, reading while walking, tray. These ride on top of Motion Matching locomotion.
- `Additive`: one-shot reactions (gasp, shrug, startle) layered over anything.
- `Face`: emotion one-shots and talk loops.

Mood additives are clamped to 0.7 weight on paired scenes so contact poses don't drift.

---

## 5. Paired and group interactions

### 5.1 Contextual Animation Scenes

Every `sync = paired` or `group` row is a **Contextual Animation Scene Asset** (`CAS_<id>`) with named roles:
- Two roles (for example `initiator` and `receiver`): hug, handshake, high five, slow dance, propose, comfort, gossip whisper, shove.
- Three or more roles: wedding vows (`partner_a`, `partner_b`, `officiant`), birthday cheer (`celebrant` plus up to 8 `guest` roles), funeral console circle.
- Carry scenes use `carrier` and `carried`. The baby attaches to `carry_chest` or `carry_hip_l` for the duration and its root motion is disabled.

### 5.2 Height pairing

Characters at different stages need specific variants. Each scene defines **height bands**: same height, adult-child (adult kneels or bends), adult-toddler (adult kneels), and adult-elder (slower, smaller amplitude). The scene picks the band from the profile height difference. Hug, kiss on cheek, comfort and high five need all four bands. Handshake needs only same height and adult-child.

### 5.3 Motion Warping

- Every paired montage has a `MotionWarping` notify window covering the approach. Warp targets come from the scene's alignment section, which the scene computes from both actors.
- Smart objects (chair, bed, stove, register, headstone, crib) expose warp sockets. The interaction system warps the character to the socket instead of pathing to the exact spot. Path to within 60 cm, then warp the rest.
- Contact frames (handshake grip, high-five slap, ring on finger) are marked with `AN_IH_Contact` notifies. Both actors' contact frames must line up within 1 frame at 30 fps, and review checks this (section 14).

### 5.4 Talk loops

Conversations use `social_chat_talk_loop` and `social_chat_listen_loop` at three gesture intensities. The speaker role swaps every sim "line" (2-4 s). Faces run the talk-loop curves (jaw and lip curves on a noise-driven loop, not lip sync, because the town speaks gibberish). Group chat is a ring formation of up to 6 people, with look-at rotating to the current speaker.

---

## 6. Facial animation

- Faces use the MetaHuman face rig (RigLogic). We author and drive it through the **52 ARKit-style curves**, which MetaHuman maps onto its own controls; that keeps facial mocap from an iPhone or MetaHuman Animator usable. The curves are the usual set (eye blink/look/squint/wide, brow down/inner up/outer up, jaw open/forward, mouth smile/frown/pucker/funnel/stretch/press, cheek puff/squint, nose sneer, and so on), plus our extras (proposal): `IH_BlushAmount` (material parameter), `IH_EyeSparkle`, `IH_TearFlow`.
- **Emotion state drives curves.** The sim sends `{emotion, intensity 0-1}`. The head AnimBP blends emotion pose assets (`emote_face_*`) by intensity, with a 0.25 s ease. One-shot spikes (surprised, gasp, joy peak) play as face montages that override the base emotion and then decay back.
- **Push for distance (proposal):** at gameplay distance a realistic smile disappears, so a camera-distance curve remaps face poses: 1.0x in close-ups, rising to about 1.3x (Natural) or 1.4x (Stylised) at the far gameplay camera. Eyes and brows carry most of the read, and mouths are kept simple.
- **Babies:** blink, look, cry and smile curves only, with a softer, rounder face. Their cry is a wail pose with tears VFX.
- **Elders:** brow and cheek curves are slightly damped. Crow's-feet comes from the aging morph, not the curves.
- **Recording:** face takes are captured with a phone-based ARKit capture app, then cleaned and exaggerated in Maya or MotionBuilder by curve multiplier. Talk loops are keyframed.

---

## 7. Readability from a high camera

- **Exaggerate 20-30%.** Every hero pose (cheer, slump, point, argue, propose) is pushed 20-30% past the mocap or reference. Shoulders lift higher, heads drop lower and arms reach wider.
- **Silhouette first.** Review every pose as a flat black silhouette from the gameplay camera angle (pitch -50 to -60 degrees, 3/4 yaw). If the action can't be named from the silhouette, push it.
- **Keep arms off the torso.** Gestures happen to the side of and above the head line. Hands-in-front-of-chest poses vanish from above.
- **Heads lead.** Head tilts and nods read well from the high camera, more so in the Stylised profile. Use them.
- **Don't rely on feet.** The camera rarely sees foot detail. Spend keyframe time on spine arcs and arm shapes, not toe rolls.
- **Props are oversized (proposal):** about 115% scale for phones, mugs, books, cane, ring box and moving boxes, so actions read.
- **Mood must read at 20 m.** If you can't tell sad from tired from neutral in a wide shot of 10 townsfolk, the mood additive is too weak.

---

## 8. Timing (snappier if the Stylised profile is chosen)

| Beat type | Rule | Example rows |
|---|---|---|
| Comedy | Snappy 3-6 frame anticipation, fast action, 4-8 frame hold on the pose, quick settle. Allow smear frames on the hands. | `loco_slip_fall_comic`, `social_high_five`, `emote_body_facepalm`, `work_tavern_wipe_bar` |
| Social, everyday | Natural mocap timing, cleaned and with poses accented. | `social_chat_talk_loop`, `needs_eat_table` |
| Drama | Slow in, **long held poses** (1-3 s), minimal secondary motion, breathing only. Let stillness work. | `life_funeral_mourn_stand`, `life_uncanny_recognition`, `death_old_age_chair` |
| Ritual | Measured, symmetric, rhythmic. | `life_wedding_walk_aisle`, `life_wedding_vows` |
| Transitions | Under 1 s, readable start and end poses. | `loco_sit_down_chair`, `aging_*` peak |

LOD option (proposal): play secondary NPCs further than about 40 m from the camera at a reduced update rate (UE's animation budget allocator). In the Stylised profile this can be pushed to 15 fps on twos, which also suits that look.

---

## 9. Mocap and keyframe mix

| Source | Share (proposal) | Used for |
|---|---|---|
| Optical or inertial mocap, cleaned and exaggerated | ~55% | Adult and teen locomotion coverage, chat loops, work loops, cooking, dancing |
| Mocap plus keyframe polish (poses pushed 20-30%) | ~25% | Social hero beats, life events, wedding, funeral |
| Pure keyframe | ~20% | Baby and toddler (all), aging transitions, comedy slapstick, ghost and soul lift, face talk loops, cutaway beats |

- Capture child and elder movement with adult performers acting the age (proposal: never capture real children). The retarget profile handles proportions, and animators keyframe the toddler wobble.
- Capture everything at 120 fps and author at 30 fps. Loops must be seamless at 30 fps.
- Cleanup order: retarget, foot and hand contact fix, pose push, timing pass, curve simplify, review.

---

## 10. Crowds and LOD (150-260 townsfolk)

The town holds 150-260 simulated people. At most about 40 are on screen in a wide shot. Most are off-lot and simulated abstractly.

| Tier | Who | Animation |
|---|---|---|
| A: Hero | Player character, up to 3 interaction partners | Full AnimBP, Motion Matching, face curves, all IK, 30-60 Hz |
| B: Near | On-lot or within 25 m, up to 20 | Full AnimBP, face reduced to emotion poses only, no finger IK, Budget Allocator throttles to 15-30 Hz |
| C: Mid | 25-60 m, up to 40 | **Animation Sharing**: shared state machines per state (walk, idle, chat, work loop per workplace, sit), no face, no IK, 15 Hz with interpolation |
| D: Far | Over 60 m, or inside a depth-of-field blur band | Vertex animation textures for walk, idle and sit on a crowd-impostor mesh, or hidden |
| Off-lot | Not visible | No animation. The sim ticks abstractly. |

- **Animation Budget Allocator:** budget 1.5 ms of game-thread animation per frame on target hardware (proposal). Significance comes from screen size times relationship weight to the player, so family and partners stay smooth.
- **Animation Sharing:** about 12 shared states: walk, walk_sad, jog, idle_stand, idle_sit, chat, work loops for General Store, Tavern, Farm, Sawmill and Newspaper, and mourn (funeral crowds).
- **Depth of field helps:** if the final look uses a shallow focus band, anything in the blur can drop a tier. Hook the post-process focus distance into significance.
- **Mesh LODs:** LOD2 and below drop finger and twist-bone influence via LOD bone reduction.

---

## 11. How the sim drives animation

The sim owns *what* a character does. Animation owns *how it looks*. They talk through intents and events, never by calling montages directly.

```
Sim layer (needs, relationships, jobs, life events)
   |  emits
   v
FIHAnimIntent { actor, verb, target, objectSocket?, partners[], mood, intensity, stage, urgency }
FIHAnimEvent  { actor, type (Aging.StageAdvance, Death.Begin, Birth.Handoff, Uncanny.Trigger...), payload }
   |
   v
UIHAnimRouter (per character, C++ component)
   - resolves verb + stage + mood -> row id in animations.csv (imported as DataTable DT_IH_Animations)
   - if sync=paired/group -> builds Contextual Anim Scene bindings, picks height band
   - sets Motion Matching tags (stage, mood, gait from urgency)
   - sets AnimBP vars: MoodWeight, Fidget trait, CarryState, LookAtTarget
   - plays montage in correct slot with Motion Warping targets
   |
   v
Gameplay tags back to sim: Anim.Contact, Anim.Complete, Anim.Interrupted, Anim.CutawayBegin/End
```

Rules:
- The router resolves `verb` against the `id` prefix and the `stages` column. If a row doesn't cover the actor's stage, it uses the nearest stage's variant, logs a warning in dev builds, and adds the gap to the coverage report.
- **Interrupts:** urgency 3 (fire, death event) cancels anything. Urgency 2 waits for the next blend-safe notify. Urgency 1 queues.
- **The sim never waits on animation timing for correctness.** Durations in the CSV are approximate. The sim gets `Anim.Complete` but has a timeout fallback of duration × 1.5.
- **Cutaway events** (`Anim.CutawayBegin/End`) let the sim advance time skips (bathroom, intimacy, birth, death) while the camera is faded.
- **Mood mapping:** sim mood -> `{MM tag, additive pose, face emotion}` through one table, `DT_IH_MoodAnimMap`.

---

## 12. Content rules and camera cutaway grammar

### 12.1 Non-negotiables

1. **Intimacy is off-screen, always.** There is exactly one row: `social_intimate_fade_offscreen`. The couple walks to a bedroom door, the door closes, the camera fades to black, time skips, and both return to idles. No animation exists past the door. No file in the project, including source, mocap, keyframe or reference, contains anything explicit.
2. **Bathroom and shower are private.** `needs_toilet_door_close` closes the door and plays audio only. `needs_shower_curtain` uses an opaque curtain with only a head and arm silhouette, and characters stay clothed under the curtain mesh. Diaper changes put the character's back to the camera.
3. **Birth is a cutaway.** Hold on the clinic doors (`camera_moment_birth_doors`), time skip, then the swaddled-baby handoff (`life_birth_baby_handoff`). No labour or delivery is depicted.
4. **Deaths are tasteful.** No blood, gore, wounds or injury poses.
   - Old age: a peaceful settle in a chair or bed, with eyes closing. The fade starts before the body is still for long.
   - Illness: a bedridden loop, a hand squeeze with a visitor, and either a gentle stylised collapse with a cut mid-motion or a fade.
   - Accident: a startle pose, then a hard cut to the sky or a wide shot of the town, with a sound sting. Nothing happens on screen.
   - Killed by another person: a confrontation stare, then a cutaway to an exterior. No weapon, no contact and no method is ever shown.
   - The player's own choice: a quiet moment (the character sits by a window), then the camera drifts away and fades. Never show or suggest a method. Animation never contains instructional detail. The UI shows a support-resources card (owned by the UX team, not animation).
   - After every death the body is hidden during the fade, and the ghost (`death_ghost_rise`) leads into `camera_moment_soul_lift`.
5. **No real-world obscene gestures.** Insults use original, project-specific mocking gestures (proposal: a "flapping-hand chatter" and a "dismissive dust-off").
6. **Shoves don't escalate to falls or injury.** Feud tier 2 is the physical ceiling.

### 12.2 Cutaway grammar

| Cut | Use | Spec (proposal) |
|---|---|---|
| **Door Close Fade** | Bathroom, intimacy, private moments | Hold on the door 0.5 s after it shuts, fade to black over 0.6 s, black 0.4-1.5 s (time skip), fade up on the exterior |
| **Sky Cut** | Accidents, violent death | Hard cut to sky or clouds above the town, sound sting, 2 s hold, dissolve into the soul lift |
| **Drift Away** | Player-chosen end, sad news | Camera slowly pulls up and away from the character toward the town, desaturates 20%, fade |
| **Doors Hold** | Birth, clinic outcomes | Static shot on swinging clinic doors, a clock-tick time skip, then cut inside to the handoff |
| **Soul Lift** | Every death | Follow the ghost up over the town, whiteout, descend on the new family's house (`camera_moment_reincarnate_arrival`) |
| **Uncanny Push-In** | Past-life recognition | Slow dolly in, focus band tightens on the character, a faint echo VFX of the past-life figure or object, a 1.5 s hold, release |
| **Polaroid Freeze** | Birthdays, death montage | Freeze frame with paper-print border, 3-6 memories at 0.8 s each |

---

## 13. Naming conventions

| Asset | Pattern | Example |
|---|---|---|
| Row id | `<categoryprefix>_<action>[_<qualifier>]` | `social_hug_long_comfort` |
| Anim sequence | `AS_IH_<id>__<stage>[__<mood>]` | `AS_IH_loco_walk__elder__sad` |
| Montage | `AM_IH_<id>[__<stage>]` | `AM_IH_life_birthday_blow_candles__elder` |
| Contextual scene | `CAS_IH_<id>__<band>` | `CAS_IH_social_hug__adult_child` |
| Pose asset (face) | `PA_IH_Face_<emotion>` | `PA_IH_Face_Grief` |
| Pose Search DB | `PSD_IH_<stage>_<gait>` | `PSD_IH_Elder_Cane` |
| Blend space (if any) | `BS_IH_<id>` | `BS_IH_carry_baby_walk` |
| Mocap take | `MC_<date>_<performer-code>_<id>_t<take>` | `MC_20270114_P03_social_propose_t04` |
| Anim notify | `AN_IH_<Purpose>` | `AN_IH_Contact`, `AN_IH_CutawayBegin` |

Prefixes in `animations.csv`: `loco_`, `idle_`, `needs_`, `social_`, `emote_`, `work_`, `school_`, `life_`, `aging_`, `death_`, `carry_`, `object_`, `camera_moment_`. Stage names in asset names use the appearance system's exact tokens: `baby`, `toddler`, `child`, `teen`, `young_adult`, `adult`, `elder`.

---

## 14. Budgets

The CSV has 259 rows. A row is one logical animation. One row can mean several source clips: per-stage variants, mood variants, height bands and mirrors.

| Milestone | Rows | Est. unique source clips (proposal) | Notes |
|---|---|---|---|
| Vertical slice (P0) | 117 | ~260 | Covers one full life arc: birth, toddler, child at school, teen, adult with a job in the General Store, Tavern, Farm or Newspaper, wedding, a baby, elder, peaceful death, soul lift, reincarnation, uncanny recognition |
| Alpha (P0 + P1) | 255 | ~650 | All workplaces, all age stages fully varianted, all death types, full social set |
| Ship (all + expansion) | ~350-400 | ~1,100-1,400 | More variants per trait, seasonal and festival sets, more comedy beats, more work loops |

Per-clip memory target: under 150 KB compressed average (ACL, high-accuracy for hero and face, default elsewhere). Face pose assets are shared across all characters.

Team throughput assumption (proposal): one animator delivers about 6-10 finished mocap-based clips a week, or 3-5 keyframed clips. VS needs about 2 animators plus a technical animator for 10-12 weeks.

---

## 15. P0 vertical-slice shot list

The VS demo runs one compressed life in about 45 minutes. Shots are in story order. Each must play end-to-end in-engine from sim intents.

1. **Soul arrives.** `camera_moment_soul_lift` (descending half), then `camera_moment_birth_doors`, `life_birth_baby_handoff`, `life_birth_parent_first_hold` and `camera_moment_reincarnate_arrival`.
2. **Baby days.** `idle_baby_lie`, `carry_baby_pickup`, `carry_baby_hold_idle`, `carry_baby_rock`, `carry_baby_feed_bottle`, `carry_baby_walk`, `needs_sleep_crib`, `loco_crawl`, `emote_face_cry`, `emote_face_happy`.
3. **Grow up.** `life_birthday_blow_candles` (parent holds baby), then `aging_baby_to_toddler`.
4. **First steps.** `life_first_steps` (paired with parent kneeling), `loco_toddle`, `needs_eat_highchair`, `needs_play_blocks`.
5. **Child.** `aging_toddler_to_child`, `school_desk_sit_listen`, `school_raise_hand`, `school_homework_table`, `loco_walk`/`loco_jog`, `social_high_five` with a friend.
6. **Teen drama.** `aging_child_to_teen`, `social_gossip_whisper` and `social_gossip_gasp`, `social_insult`, `social_insult_receive`, `social_argue_loop`, `social_shove`, `social_apologise`, `social_hug`.
7. **First job.** `aging_teen_to_young_adult`, `work_store_register` (General Store) or `work_tavern_pour`, `needs_read_newspaper`.
8. **Courting.** `social_chat_talk_loop`/`listen_loop`, `social_laugh`, `social_kiss_cheek`, `social_slow_dance` at the Tavern, `social_propose`, `social_propose_accept`.
9. **Wedding.** `life_wedding_walk_aisle`, `life_wedding_vows`, `life_wedding_kiss_cutaway`.
10. **Move in.** `life_move_carry_box`, `loco_door_open_through`, `needs_cook_stove`, `needs_eat_table`, `needs_watch_tv`, `needs_shower_curtain`, `needs_toilet_door_close` (cutaway check).
11. **Family.** A second birth: `life_birth_baby_handoff`, then the player parents: `carry_baby_*` from the player's side.
12. **Middle age.** `aging_young_adult_to_adult`, `needs_write_diary`, a mood swing demo (walk happy, then sad, with matching additives and face).
13. **Loss.** A parent NPC dies of old age: `death_old_age_bed`, `life_funeral_mourn_stand`, `emote_face_grief`, `social_comfort`, `life_grave_visit_kneel`, `life_read_headstone`.
14. **Elder.** `aging_adult_to_elder`, `loco_elder_walk`, `loco_elder_shuffle_cane`, `idle_elder_stand_cane`, `loco_sit_down_chair` (elder variant).
15. **Passing.** `death_old_age_chair`, `death_ghost_rise`, `camera_moment_soul_lift`, `death_ghost_dissolve`.
16. **Next life.** Reincarnate as a child in a different family: `camera_moment_reincarnate_arrival`. Years later, they walk past the old house: `life_uncanny_recognition`, `emote_face_uncanny`, `camera_moment_uncanny_push`. Then they find their own old diary: `life_read_diary_found`.

---

## 16. Review checklist

Run this on every clip before it is marked Done in the tracker.

**Readability**
- [ ] Reads as a black silhouette from the gameplay camera (pitch -55, 3/4 yaw, 20 m).
- [ ] Key pose pushed 20-30% past reference. Arms clear of the torso on the beat.
- [ ] Mood variant is distinguishable from neutral in a wide shot.

**Technical**
- [ ] Correct `AS_`/`AM_`/`CAS_` name and stage token. The row id exists in `animations.csv`.
- [ ] Plays on every stage listed in `stages` with that stage's proportion profile, with no foot sliding over 2 cm and no hand-prop drift.
- [ ] Loops are seamless at 30 fps (first and last frames match, velocity continuous).
- [ ] Paired: contact frames align within 1 frame. All required height bands exist. Motion Warping window set.
- [ ] Notifies present: `AN_IH_Contact`, `AN_IH_BlendSafe`, `AN_IH_CutawayBegin/End` where relevant.
- [ ] Root motion correct (in place for loops unless locomotion).
- [ ] Compression error under 0.5 mm on hands and feet for hero clips.
- [ ] Holds up at the C and D crowd tiers (shared state or VAT bake exists if it's a crowd state).

**Style**
- [ ] Comedy beats have snappy anticipation and a readable hold. Drama beats hold long enough to land.
- [ ] Personality survives across stages (the same trait fidget reads on child and elder).
- [ ] Original: not traced from or recognisably imitating another game's animation.

**Content**
- [ ] No explicit content in the clip, its source take or its reference video.
- [ ] Private actions cut away using the grammar in 12.2.
- [ ] Death clips: no gore, no injury, no weapon, no method. The camera cuts or fades as specified. The body is hidden before the ghost rises.
- [ ] Insults and gestures are original and contain no real-world obscene gestures.

**Sign-off**
- [ ] Animator, technical animator (in-engine test map `L_IH_AnimGym`), animation lead, and for any `death_`, `camera_moment_` or cutaway row, the narrative director.

---

## 17. Open questions (proposals awaiting decision)

1. Stepped "on twos" timing for far NPCs: is it a style win or does it read as a bug? Prototype in the VS.
2. Whether the Spirit Guide escort figure (`death_reaper_original_escort`, P2) exists at all, or whether the ghost always travels alone.
3. Pregnancy belly via morph only: confirm with the character art team that clothing morphs follow.
4. The VAT crowd tier needs a perf test with 260 townsfolk at the Founders' Day festival layout.
5. Lip flaps vs a fully abstract gibberish face loop for talk: test both from the gameplay camera.
