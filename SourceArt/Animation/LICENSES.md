# Animation studio: outside assets and their licences

*It's History*, a game by Apoth/TP.

Rule (Tony, 2026-12-16): any source is allowed if it is **free** and we may **sell the game
with it inside**. No NC (non-commercial), SA (share-alike), ND (no-derivatives) or GPL
licences. Record every outside asset here **before** it lands in the repo or the Unreal
project. Source ids match `Data/Animation/sources.csv`.

Status (2026-12-17):
- **GASP:** migrated into `/Game/ItsHistory/Animation/GASP` (2743 packages, 1879 clips). The player body (ANM-10) plays its `M_Neutral_Stand_Idle_Loop`, `M_Neutral_Walk_Loop_F` and `M_Neutral_Run_Loop_F` on `SKM_UEFN_Mannequin`.
- **GASP config:** GASP's gameplay tags were copied from its `Config/DefaultGameplayTags.ini` into ours (Slice, PR #185): `Foley.*` with its `Ragdoll.Hand` redirect. `MotionMatching.*` has been requested for ANM-03 and is still pending. These tags are part of the same Fab content and fall under the same licence.
- **Mixamo:** 48 clips imported and retargeted to MetaHuman, using Tony's own Adobe account.
- **UAL (CC0):** both free Standard packs are downloaded. The import is being redone at FBX scale x100 (`Docs/UAL.md`).

The table below is the approved list,
checked against each licence page on 2026-12-16.

| Source id | Asset | Where from | Licence | Commercial game OK | Repo / redistribution | Notes |
|---|---|---|---|---|---|---|
| `gasp` | Game Animation Sample Project (500+ clips plus the 5.7 additions, https://www.unrealengine.com/tech-blog/explore-the-updates-to-the-game-animation-sample-project-in-ue-5-7; Motion Matching databases, MetaHuman retargeters) | Fab, free: https://www.fab.com/listings/880e319a-a59e-4ed2-b268-b32dac7fa016. Already in Tony's Fab library (checked by the world art studio, 2026-12-16). Brought in by `Editor/ith_anim_migrate.py` into `/Game/ItsHistory/Animation/GASP` | Fab Standard License per the listing, 2026-12-16 (https://www.fab.com/eula); Epic content is also UE-Only under the Epic Content License Agreement | Yes, in our Unreal game | Private repo for the team only. Never a public repo, never redistributed on its own. **Listing says (2026-12-16) "Allows usage with AI: No": never use GASP clips as input to AI generation or training.** | Blog: https://www.unrealengine.com/blog/game-animation-sample |
| `mh_template` | MetaHuman Creator template body and face animations (`/MetaHumanCharacter/Optional/Animation/TemplateAnimations`) | MetaHuman Creator plugin, already enabled (SLC-07) | MetaHuman licence (https://www.metahuman.com/license); its terms changed in 2025, re-read before the first commercial build | Yes, in our Unreal game | Private repo only, never redistributed on its own | Already on the MetaHuman skeleton |
| `mixamo` | Mixamo clips: 64 takes for the P0 list in `Data/Animation/mixamo_downloads.csv`, plus the Y Bot proxy body | https://www.mixamo.com, downloaded by hand on Tony's PC with **his Adobe account (Tony approved, 2026-12-16)**. Clip names and dates are recorded in the CSV's `picked_clip` and `downloaded_on` columns | Adobe General Terms + Mixamo FAQ: royalty-free for personal, commercial and non-profit projects, games included (https://helpx.adobe.com/creative-cloud/faq/mixamo-faq.html) | Yes | Keep raw FBX in the private repo or on Tony's PC only; never redistribute them as files | No death, fall, fight, weapon or suggestive clips: picked by hand under those rules, and the import script refuses clip names with those words |
| `ual` | Quaternius Universal Animation Library 1 and 2, free Standard tier: `Universal Animation Library[Standard].zip` and `Universal Animation Library 2[Standard].zip`, mapped to rows in `Data/Animation/ual_map.csv` | https://quaternius.com/packs/universalanimationlibrary.html and ...library2.html, downloaded from https://quaternius.itch.io/universal-animation-library and https://quaternius.itch.io/universal-animation-library-2 on Tony's PC (steps: `Docs/UAL.md`). Downloaded 2026-12-16 (both Standard zips, Tony's OK) | CC0 1.0 (public domain) | Yes | Anything goes | The paid Pro and Source tiers (itch.io, Patreon) are **not** approved (licence not stated). Death, hit and weapon takes are deleted on import |
| `style100` | 100STYLE locomotion dataset (Old, Depressed, Elated, Angry and similar walk styles) | Zenodo https://zenodo.org/record/8127870 | CC BY 4.0 | Yes, **with a credit line** | OK | Credits must read: "100STYLE dataset by Ian Mason, Sebastian Starke and Taku Komura (CC BY 4.0)". Tell Ops/UI for the credits screen when the first clip lands. |
| `cmu` | CMU Graphics Lab Motion Capture Database | http://mocap.cs.cmu.edu (FBX conversions on 4TU) | CMU's own terms: free to use, including in commercially sold products; the data itself may not be resold | Yes | OK in the private repo | Raw mocap, heavy cleanup. We do **not** use the child subjects (studio rule: never capture or source children's motion) |

## Rejected (do not use)

| Source | Why |
|---|---|
| Bandai Namco Research Motion Dataset | CC BY-NC 4.0 (non-commercial) |
| Ubisoft LAFAN1 | CC BY-NC-ND 4.0 |
| Children gait datasets (e.g. https://huggingface.co/datasets/PediaMedAI/ChildrenGait) | CC BY-NC per its dataset card, and video/keypoints only. Also studio rule: no children's motion sources |
| Third-party Fab re-uploads of GASP/Lyra clips | Epic-owned content with no clear licence on the listing; claim Epic's original instead |
| Mocap Online free demo, Gamma Studio free pack, Rokoko free pack | Possibly fine, but the licence text was not confirmed. Read the EULA before adding a row above. |

Epic samples (Animation Starter Pack, Lyra, City Sample crowds) are UE-Only like GASP. Add a row
here before using any of them.
