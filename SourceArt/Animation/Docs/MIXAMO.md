# Downloading the Mixamo clips

*It's History*, a game by Apoth/TP. Animation studio.

Tony approved using his Adobe account for Mixamo (2026-12-16). The downloads happen on his PC,
in Brave where he is signed in, through the Slice studio's computer-use queue. If Adobe asks for
a password or a code, stop and ask Tony; never type credentials for him.

The list is [`Data/Animation/mixamo_downloads.csv`](../../../Data/Animation/mixamo_downloads.csv):
65 takes (the proxy body plus 64 clips) covering every must-have (P0) row whose main source is Mixamo.

## Folder

Save every file to one folder outside the synced repo copy, for example
`Claude outputs\ItsHistory\mixamo\`, and write that folder as one line to
`logs\Animation\mixamo_dir.txt`. Use the exact name in the CSV's `file` column.

## Steps

1. **Proxy first.** On mixamo.com > Characters, pick **Y Bot**. Download: Format **FBX Binary (.fbx)**,
   Pose **T-pose**. Save as `mixamo_ybot.fbx`.
2. **Each clip.** With Y Bot selected, open Animations and search the `search` text (if nothing fits,
   the `alt_search` text). Preview and pick the most natural, calm take; avoid exaggerated or comic
   versions unless the row is a comedy beat.
   - Leave the sliders at their defaults, except tick **In Place** when the CSV's `in_place` is `yes`.
   - Download: Format **FBX Binary (.fbx)**, Skin **Without Skin**, Frames per Second **30**,
     Keyframe Reduction **none**.
   - Save as the CSV's `file` name.
3. **Write down what you picked.** Fill `picked_clip` (Mixamo's clip name) and `downloaded_on`
   (YYYY-MM-DD) for each line, and send the CSV back with the folder listing.

## Never download

Anything not on the list. In particular: no death, dying, falling, injury, fight, weapon or zombie
clips, and nothing suggestive. Deaths, private moments, babies and aging are made in-house.
The import script refuses clip names with those words, but it can't see the motion: check by eye. For `social_insult`, avoid Mixamo's "Taunt" clips (some use rude gestures).

## After the downloads

Runner: `run_script ith_anim_import_mixamo`. It imports the proxy and the clips into
`/Game/ItsHistory/Animation/Source/Mixamo`, builds `IK_IH_Mixamo` and `RTG_IH_Mixamo_to_MetaHuman`,
and writes `logs\Animation\mixamo_import.json`. Run it after the GASP migrate, because it borrows the
MetaHuman IK Rig that GASP brings (or set `ITH_MH_IKRIG` to another one). Then the
`mixamo_everyday` retarget job can be enabled.
