#!/usr/bin/env python3
"""Build Data/Animation/sources.csv: where every planned animation comes from.

It's History, a game by Apoth/TP. Animation studio.

Reads Data/Characters/animations.csv (the character studio's list of 259 rows)
and writes one line per row saying how we get that animation:

  method   retarget   free mocap or Epic clips retargeted onto the MetaHuman skeleton
           keyframe   authored by us in Control Rig (babies, aging, ghosts, cutaways)
           face_pose  MetaHuman face rig poses driven by ARKit-style curves
           procedural Control Rig / AnimBP maths (breathing, look-at), no clip
           camera     a camera move or cutaway; the body holds an idle or is hidden
  primary  the first source we try (ids are defined in SOURCES below and in LICENSES.md)
  fallback the source we use if the primary has nothing good enough
  hint     what to look for inside the source; NOT an exact asset name until the
           inventory script (Editor/ith_anim_inventory.py) has listed the real clips

Deterministic: same input, same output. Run from the repo root:
    python3 SourceArt/Animation/Tools/build_sources.py
CI-free check: Libs/Animation tests fail if a row is missing here.
"""
import csv
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
SRC = os.path.join(REPO, "Data", "Characters", "animations.csv")
DST = os.path.join(REPO, "Data", "Animation", "sources.csv")

# Source ids. Every one must have a row in SourceArt/Animation/LICENSES.md.
SOURCES = {
    "gasp": "Epic Game Animation Sample (UE-Only content, Fab)",
    "mh_template": "MetaHuman Creator template animations (UE-Only)",
    "mixamo": "Adobe Mixamo (royalty-free incl. games)",
    "ual": "Quaternius Universal Animation Library 1+2 (CC0)",
    "style100": "100STYLE locomotion styles (CC-BY 4.0, credit)",
    "cmu": "CMU Graphics Lab mocap (free incl. commercial products)",
    "studio": "Authored by the It's History animation studio",
}

# Hand decisions first (id -> method, primary, fallback, hint). Everything not
# listed falls through to the category rules below.
OVERRIDES = {
    # Locomotion: GASP is the Motion Matching backbone.
    "loco_walk": ("retarget", "gasp", "mixamo", "GASP walk loops + MM database"),
    "loco_jog": ("retarget", "gasp", "mixamo", "GASP jog loops + MM database"),
    "loco_run": ("retarget", "gasp", "mixamo", "GASP run loops + MM database"),
    "loco_start_stop_set": ("retarget", "gasp", "studio", "GASP starts, stops, pivots, turn-in-place"),
    "loco_walk_happy": ("retarget", "style100", "mixamo", "100STYLE Elated/Happy walk; tag in MM DB"),
    "loco_walk_sad": ("retarget", "style100", "mixamo", "100STYLE Depressed walk; tag in MM DB"),
    "loco_walk_angry": ("retarget", "style100", "mixamo", "100STYLE Angry walk; tag in MM DB"),
    "loco_walk_tired": ("retarget", "style100", "mixamo", "100STYLE tired/heavy walk; tag in MM DB"),
    "loco_walk_sneak": ("retarget", "gasp", "mixamo", "GASP crouch walk, raised"),
    "loco_elder_walk": ("retarget", "style100", "mixamo", "100STYLE Old walk + elder stoop additive"),
    "loco_elder_shuffle_cane": ("retarget", "mixamo", "studio", "Mixamo old-man cane walk; cane IK from studio"),
    "loco_crawl": ("keyframe", "studio", "", "Baby crawl keyframed in-house; the free UAL packs have no crawl to block with"),
    "loco_toddle": ("keyframe", "studio", "cmu", "Wide base, arms up; adult walk retarget as blocking"),
    "loco_toddle_stumble_recover": ("keyframe", "studio", "", "Sit-down stumble"),
    "loco_stairs_toddler_climb": ("keyframe", "studio", "", "Hands-and-knees stair climb"),
    "loco_stairs_up": ("retarget", "gasp", "mixamo", "GASP traversal/stairs"),
    "loco_stairs_down": ("retarget", "gasp", "mixamo", "GASP traversal/stairs"),
    "loco_sit_down_chair": ("retarget", "gasp", "mixamo", "GASP 5.7 bench sit (Smart Objects)"),
    "loco_stand_up_chair": ("retarget", "gasp", "mixamo", "GASP 5.7 bench stand"),
    "loco_sit_down_sofa": ("retarget", "mixamo", "gasp", "Mixamo sit on low seat"),
    "loco_stand_up_sofa": ("retarget", "mixamo", "gasp", "Mixamo stand from low seat"),
    "loco_sit_floor": ("retarget", "mixamo", "studio", "Mixamo sit on ground; not in the free UAL packs"),
    "loco_slip_fall_comic": ("retarget", "gasp", "mixamo", "GASP fall + land; pushed by studio"),
    "idle_stand_neutral": ("retarget", "gasp", "mh_template", "GASP idle + MM idle set"),
    "idle_breath_additive": ("procedural", "studio", "", "Control Rig spine/chest breathing driven by exertion"),
    "idle_fidget_look_around": ("procedural", "studio", "gasp", "Look-at sweep in AnimBP"),
    "idle_elder_stand_cane": ("retarget", "mixamo", "studio", "Mixamo old idle + cane IK"),
    "idle_toddler_stand": ("keyframe", "studio", "", "Sway, wide base"),
    "aging_back_ache": ("keyframe", "studio", "", "Additive: hand to lower back"),
    "life_pregnancy_belly_idle_add": ("keyframe", "studio", "", "Posture additive only"),
    "work_farm_hoe": ("retarget", "ual", "mixamo", "UAL2 farming hoe"),
    "work_farm_harvest": ("retarget", "ual", "mixamo", "UAL2 farming harvest"),
    "work_farm_feed_animals": ("retarget", "ual", "mixamo", "UAL2 farming"),
    "work_cemetery_tend_grounds": ("retarget", "ual", "mixamo", "UAL2 farming rake/kneel"),
    "needs_garden_water": ("retarget", "ual", "mixamo", "UAL2 watering can"),
    "school_recess_tag": ("retarget", "gasp", "mixamo", "GASP run + tag touch additive"),
    "social_intimate_fade_offscreen": ("camera", "studio", "", "Door Close Fade; no clip past the door, ever"),
    "needs_toilet_door_close": ("camera", "studio", "", "Door Close Fade; audio only"),
    "needs_potty_training": ("camera", "studio", "", "Door Close Fade"),
    "carry_baby_change_cutaway": ("keyframe", "studio", "", "Back to camera, then fade"),
    "needs_shower_curtain": ("keyframe", "studio", "", "Opaque curtain, head and arm silhouette only, clothed"),
    "death_accident_cutaway": ("keyframe", "studio", "", "Startle pose only, then Sky Cut"),
    "death_by_person_cutaway": ("keyframe", "studio", "", "Confrontation stare only, then cut to exterior. No weapon, contact or method"),
    "death_choice_cutaway": ("keyframe", "studio", "", "Quiet sit by a window, then Drift Away. Never a method"),
    # Not on Mixamo (Slice's download pass, 16 Dec): seated/standing prop work is the
    # Mixamo sit/stand idle plus a keyframed arm-and-prop layer; paired contact is
    # keyframed as one two-person scene so the contacts line up.
    "needs_eat_table": ("keyframe", "studio", "mixamo", "Sit idle + keyframed fork/cup arm layer (Mixamo Sitting Drinking as blocking)"),
    "needs_cook_stove": ("keyframe", "studio", "ual", "Stand idle + keyframed stir/pan arm layer"),
    "needs_sleep_bed_wake": ("keyframe", "studio", "", "Lie-to-sit in bed, keyframed on the bed mark"),
    "needs_read_book_sit": ("keyframe", "studio", "mixamo", "Mixamo sit idle + keyframed book-hold arm layer"),
    "needs_read_newspaper": ("keyframe", "studio", "mixamo", "Mixamo sit idle + keyframed newspaper arm layer"),
    "needs_watch_tv": ("keyframe", "studio", "mixamo", "Mixamo sofa sit idle + small keyframed head/remote layer"),
    "social_insult": ("keyframe", "studio", "ual", "Dismissive gesture + face pose; no contact"),
    "social_insult_receive": ("keyframe", "studio", "ual", "Recoil/hurt gesture + face pose"),
    "social_hug": ("keyframe", "studio", "", "Two-person scene keyframed together, contacts aligned"),
    "social_propose": ("keyframe", "studio", "", "Kneel + ring offer and reply as one two-person scene"),
    "social_shove": ("keyframe", "studio", "", "Two-person shove/stagger scene; no fall"),
    "life_birthday_blow_candles": ("keyframe", "studio", "", "Lean + blow over the cake mark"),
    "life_read_diary_found": ("keyframe", "studio", "mixamo", "Mixamo sit idle + keyframed open-book layer"),
    "object_handoff_give": ("keyframe", "studio", "", "Two-person give/take scene, hands meet on the prop"),
    "life_wedding_kiss_cutaway": ("keyframe", "studio", "mixamo", "Guests clap while the camera cuts away (Mixamo seated clapping if it downloads)"),
}

CAMERA_IDS = {
    "camera_moment_soul_lift", "camera_moment_reincarnate_arrival", "camera_moment_uncanny_push",
    "camera_moment_fade_door", "camera_moment_life_montage", "camera_moment_wedding_wide",
    "camera_moment_birth_doors", "camera_moment_headstone_read", "camera_moment_first_steps",
}

BABY_ONLY = {"baby", "toddler"}


def stages_of(row):
    s = row["stages"]
    return {"baby", "toddler", "child", "teen", "young_adult", "adult", "elder"} if s == "all" else set(s.split("|"))


def rule(row):
    rid, cat, layer = row["id"], row["category"], row["layer"]
    if rid in OVERRIDES:
        return OVERRIDES[rid]
    if rid in CAMERA_IDS or cat == "camera_moment":
        return ("camera", "studio", "", "Sequencer camera; body holds idle or is hidden")
    if layer == "face":
        return ("face_pose", "studio", "mh_template", "MetaHuman face pose asset from ARKit curves")
    st = stages_of(row)
    if st <= BABY_ONLY:
        return ("keyframe", "studio", "", "Baby/toddler: keyframed on its own body band (never capture children)")
    if cat == "aging":
        return ("keyframe", "studio", "", "Twirl + VFX peak hides the proportion lerp")
    if cat == "death":
        if rid.startswith("death_ghost") or rid.startswith("death_reaper"):
            return ("keyframe", "studio", "", "Ghost: keyframed float, no body")
        # No outside fallback: free death clips are falls and injuries, which the content rules forbid.
        return ("keyframe", "studio", "", "Tasteful: held poses, fade before stillness. Never a fall or injury clip")
    if layer == "additive":
        return ("keyframe", "studio", "mixamo", "Additive pose layer authored from a neutral base")
    if rid.startswith("carry_baby") or rid in ("needs_bath_baby", "life_birth_baby_handoff", "life_birth_parent_first_hold"):
        return ("keyframe", "studio", "mixamo",
                "Adult arms keyframed around the swaddled baby prop on carry_chest/carry_hip_l; Mixamo carry as blocking only")
    if row["sync"] in ("paired", "group"):
        return ("retarget", "mixamo", "studio", "Pair two Mixamo takes, align contacts in a Contextual Anim Scene")
    if cat in ("work", "needs", "object", "school", "carry"):
        return ("retarget", "mixamo", "ual", "Everyday action")
    if cat in ("social", "emotion", "life_event", "idle"):
        return ("retarget", "mixamo", "ual", "Gesture / body emote")
    return ("retarget", "mixamo", "studio", "")


def child_route(row):
    st = stages_of(row)
    young = st & {"baby", "toddler", "child"}
    if not young:
        return "adult_only"
    if st <= BABY_ONLY:
        return "own_clip"
    return "body_band_runtime"  # adult clip, retargeted live onto the child body band


def main():
    with open(SRC, newline="") as f:
        rows = list(csv.DictReader(f))
    out = []
    for r in rows:
        method, primary, fallback, hint = rule(r)
        for s in (primary, fallback):
            if s and s not in SOURCES:
                sys.exit("unknown source id %r on %s" % (s, r["id"]))
        out.append({
            "id": r["id"], "priority": r["priority"], "method": method,
            "primary": primary, "fallback": fallback, "child_route": child_route(r),
            "status": "planned", "hint": hint.replace(",", ";"),
        })
    os.makedirs(os.path.dirname(DST), exist_ok=True)
    with open(DST, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(out[0].keys()), lineterminator="\n")
        w.writeheader()
        w.writerows(out)
    by = {}
    for o in out:
        by.setdefault((o["priority"], o["method"]), 0)
        by[(o["priority"], o["method"])] += 1
    print("wrote %d rows to %s" % (len(out), os.path.relpath(DST, REPO)))
    for k in sorted(by):
        print("  %s %-10s %d" % (k[0], k[1], by[k]))


if __name__ == "__main__":
    main()
