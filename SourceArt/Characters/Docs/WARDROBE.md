# Wardrobe: how the town dresses

*It's History*, created by Apoth/TP. Character studio, costume design.

The data lives in `Data/Characters/wardrobe.csv`: 314 garments in 7 slots, 3 eras, 3 classes and 7 age stages.
This document explains how the outfit picker reads the CSV, the colour rules that keep people readable from the high gameplay camera, the 20 palette tokens, the UE5 mesh plan, and how clothes wear over time.
Anything marked **(proposal)** is a design invention that has not been signed off yet. Tune it in playtests.

All garments are original. There are no brands, logos, mascots or copies of outfits belonging to real people or other games. Printed tees use generic motifs (rocket, comet, lightning bolt) that a texture artist can redraw freely.

---

## 1. CSV contract (summary)

`id,slot,name,eras,classes,jobs,stages,cut,seasons,formality,weight,palette,dress`

- There are no quotes, no commas inside fields, no blank lines and no comments. Multi-value fields are pipe-separated.
- `slot`: top, bottom, fullbody, outer, shoes, headwear, accessory. A `fullbody` garment fills both top and bottom (dresses, overalls, scrubs, onesies, swaddles, pyjama sets).
- `jobs`: `any` means everyday wear that anyone can pick. A job tag such as `farm` or `clinic` marks a uniform or workwear piece. `student` marks school uniform for children and teens.
- `cut`: fitted, straight or any. This is a body-fit hint for the mesh.
- `dress`: `f`, `m` or `any`. Townsfolk dress conventionally (Tony, 2026-12-16): the game asks for
  `conventionalDress(sex)`, so women never get `m` pieces and men never get `f` pieces (dresses,
  skirts, gowns, blouses, heels, pearls; suits with ties, waistcoat sets, flat caps). Trousers,
  jeans, knitwear, coats, sneakers and every uniform are `any`. 61 rows are `f`, 11 are `m`. Every
  stage, era, class and formality still has a complete outfit for both, and every job a uniform.
- `weight`: relative pick weight, from 0.3 (wedding gown) to 3 (staples).
- `palette`: the colour tokens the garment may be tinted with (section 4). The picker chooses one per garment.

---

## 2. How an outfit is picked

The picker runs once per character per **context**: daywear, work, formal event or sleep. It is re-run on a season change or a big life event. The order is:

1. **Filter by stage.** Only rows whose `stages` include the character's current stage.
2. **Filter by formality** from the context:
   - Ordinary day: `casual`.
   - On shift: `work` rows for that job, padded with `casual` rows for any empty slot.
   - Wedding, funeral or church: `formal`.
   - Bedtime and mornings at home: `sleep`.
3. **Filter by class.** The household's class must appear in `classes`.
4. **Filter by season.** Keep `any` plus the current season (`warm` in late spring and summer, `cold` in late autumn and winter, both in between). In cold weather the outer slot is mandatory outdoors. In warm weather it is optional at 20% **(proposal)**.
5. **Era-weight the remaining rows.** See the era mix below.
6. **Pick by slot** with weighted random choice, in this order: fullbody *or* top+bottom, then outer, shoes, headwear (about 35% chance), and accessory (about 50% chance, at most 2) **(proposal)**.
7. **Tint.** Choose palette tokens using the colour rules in section 3.

> **What the code does today** (`Libs/Characters/Private/Wardrobe.cpp`, checked 2026-12-16). Steps 1 to 5 and 7
> as written, with these differences: outer in warm weather 10%; headwear 12% warm, 35% cold; accessory 20%,
> at most one; a job's uniform pieces always win their slot at work, and a job's formal pieces (such as the
> mayor's chain) are worn only at formal events. Era weight is 0.6 if a garment carries the formative era plus
> 0.4 if it carries the current era (sum, not max). The retro spice, the elder 75/25 split and the parents'
> taste for children in 2.1 are **not in code yet**; children use the formative era the caller passes.

### 2.1 Era mix: the "formative era" **(proposal)**

Every person has a **formative era**: the era in which they were a teen. It comes from their birth year relative to the town's fixed "now" (modern day).

| Teen years fell in | Formative era | Typical stage today |
|---|---|---|
| 2010s onward | modern | teen, young_adult |
| 1990s | 90s | adult |
| 1980s or earlier | 80s | elder (and older adults) |

The weights per garment are:
- **About 60%** of the outfit's pick weight goes to the formative era and **about 40%** to `modern`, which is the era everyone currently shops in.
- For a garment tagged with several eras, the multiplier is the max of its era weights.
- Modern-formative people (teens and young adults) still get a **retro spice** of about 25% split across 80s and 90s, because thrifted windbreakers and 90s denim are back. This gives the teen in a 90s windbreaker next to a modern hoodie.
- **Elders keep their era.** Elders move to 75/25 formative/modern, and their own era's pieces get an extra 1.3x weight. Elders change their clothes the least.
- Babies, toddlers and children follow the **parents'** taste. They use the 60/40 split based on the primary carer's formative era, because parents buy the clothes.

### 2.2 Class

- **Working:** workwear, denim, work boots, flannel, sherpa-lined denim, trucker caps. These are durable, heavy pieces in earthy colours.
- **Middle:** catalogue casual. Oxford shirts, chinos, trench coats, peacoats, cardigans, polos and clean sneakers.
- **Wealthy:** tailored pieces. Camel overcoats, cashmere, tailored trousers, loafers, silk blouses, pearls, structured bags and deck shoes.
- Rows tagged with a single class (for example `adult_camel_coat` for wealthy and `adult_work_boots` for working) are the class signatures. Give them weight ≥2.5 so they show up often and the class reads at a glance.
- A class mismatch is allowed as a rare event (about 5%, such as a wealthy teen in thrifted work boots) **(proposal)**.

### 2.3 Jobs

- Job rows carry high weights (2.5 to 3). While a worker is on shift, the picker fills each slot from that job's rows first and falls back to `any` casual rows.
- Every job has a full work outfit in every era, plus a signature item that reads from the camera:

| Job | Work outfit | Signature piece |
|---|---|---|
| Farm Cooperative | bib overalls, or check shirt with work jeans | co-op cap, straw hat, muck boots |
| Sawmill | heavy flannel with double-knee trousers | hard hat, ear defenders, hi-vis vest (orange bib in the 80s) |
| General Store | store polo, or shirt and tie (80s/90s), with khakis | shop tabard, name badge, price gun |
| Tavern | bar shirt or waistcoat with black trousers; cook's whites | long bar apron, bar towel |
| Clinic | scrubs (90s/modern), nurse's tunic dress (80s), tunic and trousers | white coat, stethoscope, clogs |
| Newspaper | press shirt with chinos | reporter's vest with notebook, satchel, eyeshade (80s) |
| Workshop | zip coveralls, or pocket tee with double-knee trousers | tool belt, ear defenders, goggles |
| School (teacher) | shirt and knit tie or blouse, with cords or long skirt | elbow-patch cardigan, PE whistle |
| Town Hall (clerk/mayor) | office shirt with trousers or pencil skirt | town hall blazer, ID lanyard, mayoral chain (formal) |
| Student | school polo or jumper, trousers or skirt, pinafore (80s/90s) | backpack, school blazer |

Off shift, workers can still keep one job piece, for example a farmer's cap or a reporter's satchel. The chance is 15% **(proposal)**.

### 2.4 Formality by context

- **Funeral:** formal rows whose palette is only black, charcoal, navy or ink. Every stage from child up has one in every era: `child_dark_dress`, `child_dark_formal_jacket` with trousers, `adult_dark_suit_*`, `adult_black_sheath` and `adult_black_overcoat`. The colour rules are suspended at a funeral, because the whole crowd reading as one dark mass is the intended effect.
- **Wedding:** formal rows in any colour. Exactly one person wears `adult_wedding_gown` or a dark or linen suit as the couple. Guests are blocked from white.
- **Church:** formal rows plus `adult_sunday_dress`, with a hat at 40% for elders.
- **Sleep:** pyjamas, nightgowns, swaddles and sleep sacks. Add a dressing gown or housecoat in the outer slot when the character is out of bed.

---

## 3. Colour rules for a high three-quarter camera

From the high gameplay camera (roughly 30 m up), a person is about 40 to 60 pixels tall, whatever the final art style. They read as **two or three colour blocks** (head, torso, legs), not as garments. These rules exist to make those blocks legible.

1. **One hero block per outfit.** Exactly one garment carries a saturated token (cherry, mustard, teal, coral, plum, sky). Everything else draws from the neutrals (cream, sand, charcoal, navy, denim, white, black, ink, olive, sage). The hero is usually the top or outer layer, because that is what the camera sees most.
2. **Top and bottom must contrast.** Require a luminance (L*) difference of at least 20 between the visible upper body (outer if worn, else top) and the lower body. If the pick fails this, re-roll the bottom's token. Matching colours are allowed only for fullbody pieces and suits.
3. **Shoes and headwear stay quiet** unless they are the hero. A cherry beanie on a charcoal coat is great, but not as well as a cherry coat.
4. **Era flavour through saturation.** The 80s skew to coral, teal, plum and mustard, used loudly. The 90s skew to brick, forest, denim and navy in heavier tones. Modern skews to sage, sand, cream, black and olive in quiet tones. The palettes in the CSV already follow this.
5. **Family colour echoes (proposal).** Each household rolls one **family accent token** when it is created. Every member has a 50% chance that their hero block uses that token. Babies and toddlers get 70%, because parents dress them to match. From above, families walking together read as a unit, and photos at weddings look composed. Spouses who marry in keep their own accent for a season and then drift towards the household's.
6. **Workplace colour.** Uniforms keep their listed palette, so each workplace has a recognisable colour (forest and cherry for the store, teal for clinic scrubs, mustard and coral for sawmill safety wear). Store, tavern and town hall can lock one token for every employee so the staff read as a team.

---

## 4. Palette tokens (proposed hex values)

The values are tuned for a warm, sunlit small town. They are slightly desaturated and slightly warm, so cloth reads as real dyed fabric rather than digital RGB, and they hold up in near-photoreal and stylised looks alike. Avoid pure #000 and #FFF, because they clip under bloom and exposure.

| Token | Hex | Role |
|---|---|---|
| cream | #F1E6CF | light neutral, knits, baby wear |
| ink | #23263A | near-black with a blue lean, mourning and leather |
| rust | #B5552E | autumn hero, leather, cords |
| mustard | #D9A33A | 80s and 90s hero, safety wear, co-op cap |
| teal | #2F8C8A | 80s hero, clinic scrubs |
| sage | #9DB08A | modern quiet hero |
| plum | #7A3E63 | 80s and 90s hero, velvet, formal |
| denim | #4E6D93 | jeans and jackets (gets a fade map) |
| brick | #9A3B30 | flannel, workwear |
| olive | #6F7340 | utility, parkas, field jackets |
| coral | #E9775F | 80s neon stand-in, baby wear, hi-vis |
| sky | #8EB8D6 | shirts, baby wear, scrubs |
| charcoal | #4A4A4F | suits, slacks, neutrals |
| blush | #E5B3A8 | soft hero, sleepwear |
| forest | #2F5A3E | 90s hero, school uniform, store staff |
| sand | #CDB48C | camel coats, khakis, workwear |
| navy | #273B5C | uniforms, peacoats, neutral dark |
| cherry | #C2303A | strongest hero, sparingly |
| white | #F5F2EA | shirts, cook's whites, white coat (warm white) |
| black | #2A2828 | formal, funeral, boots (warm black) |

Check every hero token against the four most common ground surfaces (grass, cobble, road and wooden floor) at the gameplay camera distance. Hero tokens must keep ΔE ≥ 25 against all four **(proposal)**.

---

## 5. UE5 modular mesh plan **(proposal)**

- **Shared bodies.** One skeleton across all stages, with **7 stage body meshes** (baby to elder). Proportion differences come from the body mesh and a per-stage retarget profile. They do not come from separate skeletons. Within a stage, use 2 to 3 morph targets for build (slim, average, broad) instead of extra meshes.
- **Garments per stage fit.** Each CSV row maps to a garment mesh **per stage that it lists**, named `SK_<id>_<stage>`, for example `SK_adult_parka_teen`. Garments are skinned to the shared skeleton, and their vertices follow the build morphs through a copied morph target, so one garment fits every build of its stage.
- **Cut.** `fitted` garments carry the build morphs at full strength. `straight` garments carry them at 50% and hang from the shoulders and hips. `any` uses the default.
- **Slot masking.** Every garment carries a body-hide mask, which is a per-section material visibility flag on the body. Torsos are never drawn under tops. `fullbody` hides torso and legs. `outer` hides the top's sleeves.
- **Mesh merge for crowds.** At spawn, `USkeletalMergingLibrary` merges body plus garments into **one skeletal mesh per character**. Each character uses one material per texture-atlas page, targeting 1 to 2 draw calls. Hero characters near the camera stay modular so they can change clothes live. Re-merge on an outfit change. This is cheap because it happens off-screen or during the change animation.
- **Material per palette token.** Use one master cloth material, `M_Cloth`, which has a greyscale albedo and a separate tint mask. Create **20 material instances**, `MI_Cloth_<token>`, one per palette token. A garment's material slot is swapped to the chosen token's instance. Two-tone garments (varsity jacket, rugby shirt, colour-block sweatshirt) use the tint mask's R and G channels for primary and secondary tokens. Both come from the same palette list, and the secondary token is always a neutral.
- **Readable silhouettes.** Each garment needs at least one shape that reads from the camera: shoulder pads, puffer volume, wide trouser legs, a hard hat dome or an apron's long rectangle. Put the detail budget into silhouette, not texture. Tiny prints are dropped at LOD1.
- **LODs.** LOD0 for close interactions. LOD1 for the gameplay camera, which is where nearly everyone is seen. LOD2 for crowds and distant streets, with flat tint and no normal map.

---

## 6. Aging and wear **(proposal)**

Clothes visibly age, and their condition reflects household wealth.
- Every owned garment has a **wear value** from 0 to 1. It rises with days worn, and work and outdoor jobs make it rise faster (farm, sawmill and workshop ×2).
- `M_Cloth` reads wear through a scalar parameter:
  - It desaturates towards a warm grey by up to 25%.
  - It lifts darks, so black fades to charcoal.
  - It blends a fabric-specific fade map at the knees, elbows and seat (denim fades to sky).
  - Above 0.8 it adds a patch decal on the knees or elbows. This is charming, not grim.
- **Wealth drives replacement.** Wealthy households replace garments at wear 0.4, middle-class households at 0.65, and working households at 0.85, with patches before replacement. So a working-class street reads warmer and more faded, and the wealthy hill reads crisp and saturated without anyone being labelled.
- **Hand-me-downs.** When a child moves up a stage, siblings inherit outgrown garments at their current wear. The garment's own era tag goes with it. This lets a modern child turn up in an older sibling's 90s windbreaker.
- **Elders' wardrobes.** Elders replace slowly, so their formative-era pieces build up and stay. This keeps the town's history visible on its oldest residents.

---

## 7. Coverage summary (from the CSV)

The CSV has **314 rows**.

| Slot | Rows |
|---|---|
| top | 61 |
| bottom | 53 |
| fullbody | 53 |
| outer | 49 |
| shoes | 36 |
| headwear | 25 |
| accessory | 37 |

The era counts below include multi-era rows. Era-exclusive rows are 80s 24, 90s 19, modern 24.

| Era | Total | top | bottom | fullbody | outer | shoes | headwear | accessory |
|---|---|---|---|---|---|---|---|---|
| 80s | 236 | 41 | 39 | 40 | 38 | 26 | 21 | 31 |
| 90s | 262 | 46 | 45 | 44 | 42 | 31 | 22 | 32 |
| modern | 243 | 42 | 42 | 41 | 40 | 28 | 21 | 29 |

Rows usable per stage:

| Stage | top | bottom | fullbody | outer | shoes | headwear | accessory | formal | sleep |
|---|---|---|---|---|---|---|---|---|---|
| baby | 1 | 1 | 10 | 3 | 2 | 2 | 2 | 2 | 3 |
| toddler | 5 | 5 | 11 | 5 | 4 | 4 | 1 | 4 | 4 |
| child | 11 | 11 | 8 | 11 | 12 | 4 | 5 | 7 | 4 |
| teen | 23 | 20 | 14 | 18 | 18 | 8 | 15 | 8 | 5 |
| young_adult | 43 | 36 | 28 | 32 | 23 | 16 | 28 | 17 | 7 |
| adult | 40 | 34 | 25 | 33 | 22 | 19 | 27 | 17 | 6 |
| elder | 34 | 27 | 19 | 30 | 20 | 17 | 25 | 15 | 6 |

- **Formality:** casual 200, work 71, formal 28, sleep 15.
- **Seasons:** any 210, cold 65, warm 39.
- **Jobs:** 240 rows are `any`. Job-tagged rows are farm 11, student 9, tavern 9, sawmill 9, workshop 9, clinic 8, school 8, store 6, newspaper 6 and town hall 6. Some rows are shared, for example steel-toe boots, work gloves and ear defenders.

The validator script checked the following guarantees for every stage and every era:
- a casual top or fullbody
- a casual bottom or fullbody
- shoes
- a cold-weather outer
- a formal top or fullbody
- a sleep option
- from child up, a dark-only formal option for funerals

Every job has a complete work outfit in every era.

### Gaps worth filling next **(proposal)**
- Baby and toddler accessories are thin (1 to 2 per stage). Add a dummy clip, sun visor and teething ring.
- Add swimwear for summer at a lake or pool, if the town gets water.
- Add a mayor-specific formal sash or ceremonial robe for town festivals.
- Add rain sets (mac, wellies and rain hat) for elders and adults as a single fullbody-plus-outer bundle.
