"""ith_audio_import -- bring the slice sound set into Unreal (card AUD-02, It's History,
a game by Apoth/TP).

Reads Data/Audio/slice_manifest.json and, for every sound:
  * imports SourceArt/Audio/Renders/<folder>/<asset>.wav to /Game/ItsHistory/Audio/<folder>/<asset>
    (re-import replaces it; loops get Looping on),
then creates or updates /Game/ItsHistory/Audio/DA_ITH_AudioSet (UIHAudioSet):
  * Events      every manifest "events" name -> its sound (the names UIHSimSubsystem fires)
  * StageMusic  "StageMusic.<Stage>" fields, by life stage
  * AmbienceDay / AmbienceNight from their audioSetField
TimeSkipMusic is left empty on purpose: Phase.TimeSkip already plays the time-skip
stinger, so filling both would play it twice.

All sounds are original (synthesised by SourceArt/Audio/Demo, rendered by
SourceArt/Audio/Tools/render.mjs); see SourceArt/Audio/LICENSES.md.

Last line: ITH_AUDIO_IMPORT=<imported>,<events>,<missing>
Run: runner run_script with Game/Scripts/ith_audio_import.py.
*** UNTESTED IN UE until the PC runner logs a pass.
"""
from __future__ import annotations

import json
import os

import unreal  # type: ignore

REPO = os.environ.get("ITH_REPO_ROOT") or os.path.abspath(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
MANIFEST = os.path.join(REPO, "Data", "Audio", "slice_manifest.json")
# The WAVs are not in git (see SourceArt/Audio/Renders/README.md). Point ITH_AUDIO_RENDERS
# elsewhere if they were copied somewhere other than SourceArt/Audio/Renders.
RENDERS = os.environ.get("ITH_AUDIO_RENDERS") or os.path.join(REPO, "SourceArt", "Audio", "Renders")
ROOT = "/Game/ItsHistory/Audio"
SET_NAME = "DA_ITH_AudioSet"

STAGES = {
    "Infant": "INFANT",
    "Child": "CHILD",
    "Adolescent": "ADOLESCENT",
    "Adult": "ADULT",
    "Elder": "ELDER",
}


def log(msg):
    unreal.log("ITH_AUDIO_IMPORT " + msg)


def import_wav(path, dest_dir, name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest_dir)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset_path = "%s/%s" % (dest_dir, name)
    if not unreal.EditorAssetLibrary.does_asset_exist(asset_path):
        return None
    return unreal.EditorAssetLibrary.load_asset(asset_path)


def load_or_create_set():
    path = "%s/%s" % (ROOT, SET_NAME)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    if not unreal.EditorAssetLibrary.does_directory_exist(ROOT):
        unreal.EditorAssetLibrary.make_directory(ROOT)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.IHAudioSet)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(SET_NAME, ROOT, unreal.IHAudioSet, factory)


def main():
    with open(MANIFEST, "r", encoding="utf-8") as f:
        manifest = json.load(f)
    sounds = manifest["sounds"]
    # Keys the manifest says must stay silent here (e.g. moved to the audio
    # director) are removed from the set, so an older import can't double them.
    unmapped = set(manifest.get("eventsNotMapped", {}).keys())

    imported, missing = {}, []
    for s in sounds:
        wav = os.path.join(RENDERS, s["folder"], s["asset"] + ".wav")
        if not os.path.isfile(wav):
            missing.append(s["id"])
            unreal.log_warning("ITH_AUDIO_IMPORT missing file %s" % wav)
            continue
        asset = import_wav(wav, "%s/%s" % (ROOT, s["folder"]), s["asset"])
        if asset is None:
            missing.append(s["id"])
            unreal.log_error("ITH_AUDIO_IMPORT import failed for %s" % wav)
            continue
        if s.get("loop"):
            asset.set_editor_property("looping", True)
            unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
        imported[s["id"]] = (s, asset)
    log("imported %d of %d sounds" % (len(imported), len(sounds)))

    audio_set = load_or_create_set()
    if audio_set is None:
        unreal.log_error("ITH_AUDIO_IMPORT could not create %s/%s" % (ROOT, SET_NAME))
        print("ITH_AUDIO_IMPORT=error")
        return 1

    # Merge into what the asset already holds, so a partial run or hand edits survive.
    # Keys come back as unreal.Name: key by plain str so a re-import replaces
    # entries instead of adding a second key for the same event.
    events = {str(k): v for k, v in (audio_set.get_editor_property("events") or {}).items()}
    for key in [k for k in events if k in unmapped]:
        del events[key]
    stage_music = dict(audio_set.get_editor_property("stage_music") or {})  # keys are IHLifeStage enum values
    for sid, (s, asset) in sorted(imported.items()):
        for ev in s.get("events", []):
            events[ev] = asset
        field = s.get("audioSetField") or ""
        if field.startswith("StageMusic."):
            stage_music[getattr(unreal.IHLifeStage, STAGES[field.split(".", 1)[1]])] = asset
        elif field == "AmbienceDay":
            audio_set.set_editor_property("ambience_day", asset)
        elif field == "AmbienceNight":
            audio_set.set_editor_property("ambience_night", asset)
    audio_set.set_editor_property("events", events)
    audio_set.set_editor_property("stage_music", stage_music)
    unreal.EditorAssetLibrary.save_loaded_asset(audio_set, only_if_is_dirty=False)

    log("events: %s" % ", ".join(sorted(str(e) for e in events)))
    log("stage music: %d stages" % len(stage_music))
    if missing:
        log("missing: %s" % ", ".join(missing))
    result = "ITH_AUDIO_IMPORT=%d,%d,%d" % (len(imported), len(events), len(missing))
    unreal.log(result)
    print(result)
    return 0 if not missing else 1
