# Characters: the bible

*It's History*, a game by **Apoth/TP**. Character studio.

This page covers how townsfolk look, how their faces are inherited, how they age, and how
all of it reaches Unreal. Companion pages: `ANIMATION.md` (rig and the 259-clip list),
`WARDROBE.md` (314 garments by era, class and job), `LICENSES.md` (every outside asset).
Visual boards: the character style guide artifact linked from the PR.
Anything marked **(proposal)** is a studio recommendation awaiting sign-off.

## 1. Direction

- **Art style: "Lived-in Real"** (Tony, 2026-12-16): scanned surfaces and real lighting, warmed
  by our own palette and per-life colour grades, with the miniature view as an optional
  overview camera. The bar is maximum quality and immersion. Characters therefore default to
  the **Natural** profile: real proportions, full MetaHuman detail.

  | Profile | Adult heads tall | Baby | Status |
  |---|---|---|---|
  | **Natural** | 7.5 | 4.0 | **Default.** MetaHumans with real proportions |
  | **Stylised** | 6.0 | 3.0 | Kept in code as an option only (larger head); not used by the chosen style |

  `LookProfile::Natural` is the default everywhere in code (`resolve()`, `toMetaHuman()`).
  Genes, colours, aging, wardrobe and animation are identical in both profiles.
- **In the miniature overview camera** characters keep Natural proportions; readability there
  comes from outfit colour blocks, silhouette props and the player marker (section 2), not
  bigger heads.
- **MetaHuman is the base for every adult and teen face and body** (free in the standard
  Unreal licence; see `LICENSES.md`). Children use our own bodies on the MetaHuman skeleton,
  because MetaHuman has no official child bodies (section 6).
- **Original designs only.** No celebrity likenesses, no characters from other games or films.
- **Content:** rated M, but intimate content stays off-screen and out of all public-facing
  text. Deaths are tasteful (cutaway grammar in `ANIMATION.md` section 12).

## 2. Readability from the high camera

The camera sits high and three-quarter. A person is 40 to 60 pixels tall in normal play, and
fills the screen in a close-up. Both must work.

1. **Colour blocks first.** Each outfit has one strong colour and a contrasting second block,
   so people are told apart at 40 px. Palette and rules: `WARDROBE.md` sections 3 and 4.
2. **Silhouette second.** Age, build and job must read in black fill: hats, aprons, bags,
   canes and posture carry this. If two silhouettes match, add a shape, not detail.
3. **Faces for close-ups.** Full MetaHuman detail, pushed expressions at distance (a
   camera-distance remap, `ANIMATION.md` section 6).
4. **The player is always findable (proposal).** A soft rim light and a subtle Ink blue
   (`#2F7FD1`) ground ring on the player's character only, matching the UI token for
   "you / this life knows". Past-life echoes use Echo amber (`#E8A33D`).

## 3. Genetics: kids look like their parents

Code: `Libs/Characters/` (`Genome.h`).

- Every person carries **134 gene sites, two copies each** (one from each parent).
  32 traits are polygenic and blend: skin, hair and eye colour, curl, height, build,
  18 face shape traits, and four aging traits (greying age, balding, beard, skin aging).
  7 traits are all-or-nothing and can skip a generation: dimples, cleft chin, widow's peak,
  freckles, attached earlobes, gap tooth, and a rare heterochromia.
- A child takes one random copy from each parent at every site (tiny mutation rate), so
  children land near the parents' midpoint with real spread, and siblings differ.
- **Founders** (first settlers and newcomers) draw from five looks pools so the town starts
  varied. Pools are art-directed palettes of looks, named neutrally, not real-world groups.
- Measured over 400 test families (likeness 0 to 1): identical twins 1.00, siblings 0.65,
  parent and child 0.62, grandparent 0.51, strangers 0.44.
- **What the town notices:** `sharedFeatures()` lists features alike enough for a neighbour to
  remark on ("she has old Walter's nose"). The sim can turn these into gossip, and into the
  uncanny moment when a reincarnated player meets a descendant of a past life. That needs a
  sim hook (request goes to the Sim studio through Production, not edited here).
- Identity comes from the sim: `Lineage` takes each person's id, seed and parent ids from
  `Sim/Public` and never invents its own, so faces follow the sim's family tree.
- Everything is deterministic from seeds (counter-based hashing, no `<random>`), so a replay or
  a guaranteed causal loop rebuilds the same faces. GCC and Clang print the same
  `Appearance hash` in the tests.

## 4. Aging: a dial, not a swap

Age is continuous; the look is recomputed every in-game day. Stages name bands for animation
sets and wardrobe: baby 0-1, toddler 1-4, child 4-13, teen 13-20, young adult 20-36,
adult 36-60, elder 60+.

| What changes | When (average genome) | Driven by |
|---|---|---|
| Height growth | 0-20, sex-specific curves, elder shrink up to 5 cm after 50 | Height genes |
| Baby face fades, family features emerge | Features 35% expressed at birth, full by 18 | All face genes |
| Hair darkens from childhood blond | 0-14 | Eumelanin genes |
| Puberty: jaw, brow, shoulders, hips | Girls 10-15, boys 11.5-17 | Sex, build |
| Middle-age spread | 30-60 | Build, fitness |
| Lines | From 28-40 to 90 | Skin-aging genes, hardship, sun; deeper skin tones line later |
| Grey | Onset 30-60, full 25 years later | Greying genes, hardship |
| Thinning crown (some men) | Onset 20-45 | Balding genes |
| Nose and ears grow, cheeks and lips thin | 40-90 | Age |
| Stoop | 65-92 | Age, fitness |

## 5. From genome to a character in Unreal (proposal)

`MetaHuman.h` is the contract between the genetics code and the Unreal pipeline.

1. **Face bank, built offline.** A MetaHuman Creator Python script (UE 5.6+) turns face values
   into real MetaHuman faces: each of the 18 face traits is a *landmark recipe* (for example,
   eye spacing moves the eye-corner landmarks apart) applied with
   `translate_face_landmarks`, then `commit_face_state`. We bake a bank of a few hundred faces
   per sex covering the trait space, plus the founders.
2. **Runtime pick plus refine.** Character creation in MetaHuman is an editor step, so at
   runtime each person gets the nearest baked face (`faceKey`), and the remaining difference
   is added with our own shared morph targets. All MetaHuman heads share one topology, so one
   set of morph targets fits every face.
3. **Body.** Height, chest, waist and hips go to the MetaHuman body constraints for adults and
   teens (`set_body_constraints`). For runtime variety across hundreds of townsfolk, a few
   baked body shapes plus Unreal's Mutable (Customizable Object) system blend between them.
4. **Skin, hair, eyes.** Skin tone and undertone, freckles, wrinkle and age-spot masks are
   material parameters. Hair uses the groom's Melanin and Redness parameters straight from
   the genes, and Whiteness from greying. Curl picks the groom family (straight, wavy, curly,
   coily); density and baldness are mask parameters.
5. **Outfit.** Modular garments per age band, fitted to the MetaHuman body, tinted from the
   20 palette colours, merged into one mesh for distant crowds (`WARDROBE.md` section 5).
6. **Stylised profile only:** `headScale` (about 1.25 for adults) scales the head joint, and
   materials switch to the simplified set.

## 6. Children, toddlers and babies (the main risk)

MetaHuman ships adult bodies only, and its face model is adult. Chosen route (CHR-05):

- **One skeleton for everyone.** Every person uses the MetaHuman body skeleton, so every
  animation retargets and the wardrobe fits the same way at every age.
- **Child proportions from joints, at runtime.** `Data/Characters/body_bands.json`
  (generated by `SourceArt/Characters/Tools/body_bands.py`, tests beside it) gives, for any
  age, factors relative to the adult body: head (uniform scale on `head`), trunk and neck
  (length of `spine_01..05`, `neck_01/02`, `head`), legs (`calf`, `foot`), arms
  (`lowerarm`, `hand`), shoulders (`upperarm`) and hands (uniform scale on `hand`). They are
  interpolated by continuous age, so a child grows every day, not in band jumps. The factors
  keep the body's height unchanged, so the actor scale alone sets height:
  `HeightCm / BuiltMeshHeightCm`, where the divisor is that person's own built MetaHuman
  body (adults are built at their height, so they scale by about 1.0; children are built at
  the smallest body and scale down). A newborn has a 1.8x relative head and 0.66x legs; a
  ten-year-old 1.2x and 0.99x; from 18 on, everything is 1.0 (an elder's stoop is posture).
  **In the game (16 Dec):** the same keys are compiled into Libs/Characters
  (`ihc::bodyProportionsFor`, `BodyProportions.h`; a test keeps them equal to the JSON), and
  `UIHAgeBodyComponent` (Game/Source/ItsHistoryCharacters, added to every AIHCharacter by
  `UIHAgeBodyAttachSubsystem`) applies them to whatever skeletal body the person has: a
  `UPoseableMeshComponent` copies the body's animated pose after animation each frame, scales
  the joints, and the original body is hidden but keeps animating. Under 18 only; cvar
  `ih.chr.agebody` (default 1) turns it off, `ih.chr.agebody.tint` tints a material `Tint`
  parameter with the skin colour where one exists. No asset references (cook-safe).
- **Girth** (baby fat, chubby toddler limbs) comes from the MetaHuman body: the cast builder
  makes child entries at the smallest body with the child's chest, waist and hip shares.
- **Teens (13-17):** MetaHuman bodies at teen measurements, with the small teen factors.
- **Faces:** start from a MetaHuman head with a youth recipe (rounder cheeks, larger eyes
  relative to the face, shorter nose, higher forehead); the head factor then gives the
  child's head-to-body ratio. If the PC shots show joint scaling stretching the mesh badly
  at baby age, the fallback is an offline child body: export the DNA, edit joint positions
  with the DNA calibration library (OpenRigLogic, MIT), and conform with
  `conform_body_whole_rig_from_dna`.
- The paid child packs on Fab are out (Tony asked for free, commercially shippable sources),
  so this is studio work. If the look test shows our child faces fall short, it is the first
  place to ask Tony about an outside artist.
- Children are never placed in any intimate or violent context, in-game or in marketing.

## 7. Expressions

Twelve base expressions, blended by the sim's emotion and its strength on a face layer over
any body animation: neutral, joy, laugh, smug, surprise, embarrassed, sad, grief, angry,
afraid, smitten, and **uncanny** (recognising something from a past life, with an amber
rim). Comedy expressions snap in with a held peak; drama expressions arrive slowly and stay.

## 8. Hooking into the Unreal slice

The Slice studio's contract (`Docs/INTEGRATION.md` on their branch, UE 5.8): characters
subclass `AIHCharacter`, one class per stage registered in a `UIHCharacterKit`, updated through
`OnPersonViewChanged`. Requests sent to Slice (2026-12-16):

1. A stable 64-bit person seed plus mother and father ids in the person view (the current
   0..1 `AppearanceSeed` cannot carry inheritance). The sim thread is adding these. The
   wrapper feeds them, in birth order, to `ihc::Lineage::add(id, seed, mother, father)`
   (`Lineage.h`), which keeps one genome per person; identity always comes from the sim.
2. Continuous age in years, so looks change between stage swaps.
3. Five mesh classes by `BodyBand` (baby, toddler, child, teen, adult; elders use the adult
   class with posture), and capsule scale from `heightCm` rather than a fixed per-stage factor.

## 9. MetaHuman pipeline on the PC (CHR-01)

Editor scripts in `SourceArt/Characters/Editor/`, run on Tony's PC by the runner's
`run_script` step through thin entries in `Game/Scripts/` (`ith_chr_probe`, `ith_chr_cast`).
All of them need the engine's **MetaHuman Character** plugin enabled in the project.

1. `ith_chr_probe`: reports what this engine's MetaHuman plugin offers (API names, body
   constraint names and ranges, skin/eyes/hair settings, every built-in wardrobe item and
   groom) and copies Epic's MetaHuman Python examples into `Game/Saved/ITH/Characters/`.
   Read-only apart from one scratch asset it deletes. Run it first.
2. `ith_chr_cast`: builds the proof cast (`Data/Characters/cast.json`, from
   `SourceArt/Characters/Tools/make_cast.py`: one family at a family-photo moment plus one
   child at eight ages) as `MetaHumanCharacter` assets in
   `/Game/ItsHistory/Characters/MetaHumans/Cast/`: body constraints (height 135-220 cm in
   UE 5.8.4, so children use 135 cm plus `body_bands.json`), skin tone and freckles, grooms
   (hair by curl family, eyebrows, eyelashes, beards on bearded men) with melanin, redness and
   whiteness, and one outfit tinted with our palette.
   It only edits assets it made (metadata tag `ITH.Generated=cast`). Building rigged
   Blueprints is off unless `ITH_CHR_BUILD=1`, because auto-rigging uses Epic's cloud
   service and a signed-in Epic account.
3. Wardrobe: MetaHuman dresses a character in one whole outfit (slot `Outfits`, items under
   `/MetaHumanCharacter/Optional/Clothing`). `wardrobe_sets.json` turns a person's garments
   into one keyword list and tints the outfit's `PrimaryColor*` / `SecondaryColor*` with our
   palette. Matching by keyword keeps working if Epic renames an item. Headwear and props are
   studio-built later. The probe (UE 5.8.4, 16 Dec) confirmed the plugin, the factory, the
   slots and the body ranges, and the first cast run built all 14 people. **UE 5.8.4 ships one
   built-in outfit** (shirt and shorts). Variety comes from Epic's free "MHC Web App to
   Parametric Clothing Set" on Fab, imported under `/Game`: each of a person's garments gets its
   own wardrobe item, layered in the `Outfits` slot and tinted with that garment's palette colour.
   Items named for one sex go only to that sex. The default garment is the fallback. Grooms are plentiful (38 hair, 18 brows, 16 beards, 16 moustaches) and are
   picked conventionally by sex, curl family and age. Built-in items cover teen and adult shapes; child garments follow the
   body's joints, which is fine for the proof but real child garments are studio work.
4. Proof shots come from the game (`-ihcastproof`), once Slice registers the built MetaHuman
   classes in the character kit and applies `body_bands.json`.

The scripts are marked *untested in UE* until a runner log shows a pass.

### 9.1 Face bank and the townsfolk line-up (CHR-02)

MetaHuman starts every new character from one archetype face, so without help the whole
town would be clones. `Data/Characters/face_bank.json` lists the 29 MetaHuman Character
presets that ship with the engine plugin (`/MetaHumanCharacter/Optional/Presets`, UE EULA,
nothing copied into the repo). Each person's face is a blend of three of them:

- Each preset has a fixed direction in our face-value space (sha256 of its name). The
  person's **adult** face values (`faceAdult`, at age 27) point most toward some presets;
  the top three win, weighted by how strongly (`sharpness`), the first at least
  `minBaseWeight`. Only presets of the person's sex (or `any`) are used.
- Because it uses adult values, one person has one face at every age; children wear it on
  the child body proportions of section 6. Kin have similar genes, so similar blends
  (Cleo and her daughter Edie both lean on Sunita).
- `ith_chr_cast` reads every preset once per run (the plugin asset, or an unsaved copy in
  `/Game/ItsHistory/Characters/MetaHumans/FaceBank` that is deleted after reading, so no copy
  of the presets lands in the repo). It blends the presets' **face model coefficients** (a
  fixed-size vector, 1397 values in 5.8.4: patch count, then 22 patches of 8 pose values, a size
  and the coefficients; the patch count and sizes must match and are kept
  exactly, so a preset with another structure is skipped), sets them
  on the new character and calls `commit_face_state`. Landmarks are only a fallback: the
  first PC run (16 Dec) showed 5.8.4's presets carry 79 to 94 landmarks, so most can't be
  blended that way.
- The report's `faceBank` block records each preset's body sex slider, skin tone and texture
  indices. The first run confirmed + on the Masculine/Feminine slider is feminine and
  corrected four guessed preset sexes (Aoi, Bo and Cameron are men; Asha is borderline).

Skin detail follows the face: each person takes the face and body texture index of their
blend's base preset (MetaHuman synthesises the texture from that index and our own tone), so
townsfolk no longer share texture 0. PC run 7 (16 Dec): all 38 faces blended by coefficients,
13 different blends for 13 people.

The cast now has a **townsfolk line-up**: the player (Edie) and six townsfolk from two
other families (three women, three men; in one family a parent is the grandparents'
child) at 8, 16, 45 and 72. 38 MetaHuman assets in all.

Aging in the MetaHuman build today: height, girth and fat, sex shape, grey (groom
Whiteness), elder and balding cuts, beards from 18, and posture at runtime. Not yet: lines
and age spots (needs an age-ordered face texture choice; we pick it once the report shows
the presets' textures), and a babyish face for the youngest (the `youth` value).

## 10. Next steps

- Run the probe on the PC, then fix the cast builder's marked guesses against its report.
- Slice: enable the MetaHuman Character plugin, apply `body_bands.json` in the character
  animation (Modify Bone on the listed joints, by `AgeYears`), and register MetaHuman classes.
- Face bank: check the first PC run's landmark blend and preset sexes, then pick
  age-ordered face textures for lines and age spots.
- Sim hook for appearance: `sharedFeatures` events for gossip and uncanny moments (the sim
  defines the interface; the game layer plugs `Libs/Characters` into it).
