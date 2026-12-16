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

MetaHuman ships adult bodies only, and its face model is adult. Plan (proposal):

- **Teens (13-17):** MetaHuman bodies at teen measurements and a youth face recipe.
- **Children, toddlers, babies:** studio-built bodies on the MetaHuman skeleton, with
  per-age bone-length profiles (`ANIMATION.md` section 2), so all animation retargets.
  Faces start from a MetaHuman head with a dedicated youth recipe (rounder cheeks, larger
  eyes relative to the face, shorter nose, higher forehead) scaled to child proportions.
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

## 9. Next steps

- **CHR-01 look test:** one adult and one child in Unreal, both profiles, driven by this code,
  turntable at four ages. Needs the Unreal project skeleton (SLC-01) and the PC runner (OPS-04).
- Face bank script (MetaHuman Python) and the landmark recipes.
- Unreal wrapper: Slice owns `Game/Source/`, so the module that calls this library is a
  request to Slice, not built here.
- Sim hook for appearance: a person seed and genome per birth, and `sharedFeatures` events
  for gossip and uncanny moments (request to Sim via Production).
