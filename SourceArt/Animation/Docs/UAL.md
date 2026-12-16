# Downloading the Universal Animation Library (UAL)

*It's History*, a game by Apoth/TP. Animation studio.

Quaternius' Universal Animation Library 1 and 2, **free Standard tier only**, licence CC0
(approved in [`LICENSES.md`](../LICENSES.md), source id `ual`). No account or payment is needed.
The paid Pro and Source tiers are **not** approved (their licence is not stated): never pay,
never pick them.

Each pack is one download holding every animation on one rig. The importer splits it into one
clip per catalog row with [`Data/Animation/ual_map.csv`](../../../Data/Animation/ual_map.csv).

## Folder

The browser saves the zips to Tony's **Downloads** folder. Move them to
`C:\Users\tonyp\Music\Homebase\Claude outputs\ItsHistory\ual\` (outside the synced repo
copy), unzip them there, and keep the zips too. Write that folder as one line to
`C:\Users\tonyp\Music\Homebase\Claude outputs\ItsHistory\logs\Animation\ual_dir.txt`.

## Steps (on Tony's PC, in the browser)

1. **UAL1.** Open https://quaternius.itch.io/universal-animation-library (the official page
   https://quaternius.com/packs/universalanimationlibrary.html links there). Click
   **Download Now**, then **No thanks, just take me to the downloads** (enter 0 if it asks for a
   price). Download only **`Universal Animation Library[Standard].zip`** (about 15 MB). Not
   `[Pro]`, not `[Source]`. **If the page shows only a paid button** (no free Standard file, or
   no way to enter 0), stop and ask Tony. Never pay.
2. **UAL2.** Same on https://quaternius.itch.io/universal-animation-library-2: download only
   **`Universal Animation Library 2[Standard].zip`** (about 17 MB).
3. **Move and unzip** both from Downloads into `Claude outputs\ItsHistory\ual\` (keep their inner folders as they are). The importer finds the
   files itself: any `.fbx`, `.glb` or `.gltf` whose name contains `UAL1`/`UAL2` (or
   "Animation Library" / "Animation Library 2"). Other people's projects name them
   `UAL1_Standard.glb` and `UAL2_Standard.glb`. Seen on the PC (2026-12-16): each zip holds
   `Unity\UAL<n>_Standard.fbx` (+`_RM`) and `Unreal-Godot\UAL<n>_Standard.glb` (+`_RM`). The Unity
   FBX is authored in metres at 0.01, so the importer scales it by 100 (`ITH_UAL_FBX_SCALE`).
4. **Log it.** Send back the folder listing (every file, with sizes) and the download date, and
   add the date to the `ual` row of `LICENSES.md`.

## Import

Runner: `run_script ith_anim_import_ual`, after the GASP migrate (it borrows the MetaHuman IK Rig,
like the Mixamo import). It imports into `/Game/ItsHistory/Animation/Source/UAL`:

- `SK_IH_UALProxy` from the UAL1 file, every take of each pack into `_Takes/UAL1` and `_Takes/UAL2`
  on that skeleton, and a copy `AS_UAL_<row>__<role>` of each mapped take;
- `IK_IH_UAL` and `RTG_IH_UAL_to_MetaHuman`;
- the report `logs\Animation\ual_import.json`: `takes` lists **every take name found** in each
  file, `missing_clips` the map lines that found no take, `deleted_banned` the takes it removed.
  The first run's full take list is also kept in `ual_takes_first_run.json` in the UAL folder, so
  later runs still list the takes that were deleted as banned.

Take names are matched case-insensitively, after stripping a prefix every take shares (such as
`Armature_`). If no take is named exactly, the shortest take ending in `_<name>` wins (so
`Dance_Loop` picks `Dance_Loop`, not `X_Dance_Loop`).

**If the proxy loses its skeleton** (the report warns `SK_IH_UALProxy has no skeleton`, or
`clips_without_skeleton` is not empty), close the editor, delete the folder
`Game\Content\ItsHistory\Animation\Source\UAL` on disk, and run the import again.

Formats: `.fbx` (default, the legacy FBX importer proven by the Mixamo run, scaled by
`ITH_UAL_FBX_SCALE`, default 100). Do **not** use `ITH_UAL_FORMAT=glb`: tried on the PC
2026-12-16, Interchange gives each pack its own skeleton, so UAL2's takes never bind to the
UAL1 proxy (0 mapped). After a bad run, wipe `Content/ItsHistory/Animation/Source/UAL` on disk
(editor closed) and `ual_takes_first_run.json`, then run again: the proxy is only imported when missing.

## Fixing the map after the first run

Most clip names in `ual_map.csv` come from other projects' code that lists the Standard files'
clips, not from Quaternius' page (which lists only part of UAL2's free set). The `notes` column
says how sure each line is: `seen:` (in a third-party listing of the Standard file), `official:`
(on Quaternius' free list, exact spelling unknown) or `guess:` (seen only in lists that may be the
paid tier). After the run, fix each `missing_clips` line from the report's `takes`
(write `UAL2:Name` when a name is in both packs), or delete the line if the free tier has nothing
that fits, and run the import again: kept clips are not touched.

Then enable the `ual_cc0` retarget job in `Editor/retarget_manifest.json`. It retargets only the
`AS_UAL_` copies; role `a` becomes `AS_IH_<row>`, role `ual` (an alternate to the Mixamo take)
becomes `AS_IH_<row>__ual`. Role `block` (blocking only) is never renamed: it stays
`AS_IH_AS_UAL_<row>__block`, which the game never looks up.

## Never

No death, hit, fight, weapon, spell or zombie takes are mapped; the importer deletes takes whose
names contain those words anywhere (case-insensitive, so `HitReact` goes too) after listing them
(check the rest by eye). UAL is never used for deaths, intimacy, private
moments, or baby/toddler rows the studio keyframes. The free packs have no crawl, wave, cheer,
ground sit, kneeling pickup or counter give (PC import 2026-12-16), so those rows stay on Mixamo or
in-house keyframes and `loco_crawl` is keyframed outright. A baby/toddler-only
row may never have a final role (`a`/`b`) unless its notes say blocking.
