"""body_bands -- child, toddler and baby proportions on the adult MetaHuman
skeleton (card CHR-05, It's History, a game by Apoth/TP).

MetaHuman ships adult bodies only. We keep one skeleton for everyone and give
younger people child proportions by scaling joints, then scale the whole actor
to the person's height from Libs/Characters (FIHCharacterLook::HeightCm).

Writes Data/Characters/body_bands.json (the runtime contract) from the
anthropometric tables below. Run from the repo root:

    python3 SourceArt/Characters/Tools/body_bands.py          # write
    python3 SourceArt/Characters/Tools/body_bands.py --check  # exit 1 if stale

The tables are approximate population means (sitting-height ratio, arm, hand
and shoulder breadth as shares of stature) rounded for art use. They set the
silhouette; tune by eye on the PC proof shots, never per person (per-person
variation already comes from the genes: height, shoulder, hip, body mass).
"""
from __future__ import annotations

import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(REPO, "Data", "Characters", "body_bands.json")

# Age grid: the same knots as headsTallFor() in Libs/Characters/Private/Appearance.cpp.
AGES = [0, 1, 3, 6, 10, 14, 18, 25, 70, 90]
# Heads tall, Natural profile (must equal headNatural in Appearance.cpp; a test checks).
HEADS_TALL = [4.0, 4.3, 4.9, 5.6, 6.2, 6.9, 7.3, 7.5, 7.4, 7.1]
# Sitting height / stature: head + neck + trunk share. Legs are the rest.
SITTING_RATIO = [0.670, 0.640, 0.575, 0.550, 0.525, 0.515, 0.520, 0.520, 0.520, 0.520]
# Shoulder (acromion) to fingertip / stature.
ARM_SHARE = [0.400, 0.400, 0.405, 0.415, 0.425, 0.432, 0.435, 0.435, 0.437, 0.440]
# Hand length / stature.
HAND_SHARE = [0.120, 0.118, 0.114, 0.112, 0.110, 0.109, 0.108, 0.108, 0.108, 0.108]
# Shoulder breadth (biacromial) / stature.
SHOULDER_SHARE = [0.235, 0.235, 0.230, 0.225, 0.220, 0.222, 0.225, 0.225, 0.225, 0.225]
# Ankle height / stature on the adult reference: the part of the leg below the
# ankle joint, which the scales below leave alone.
ANKLE_SHARE = 0.045
REFERENCE_AGE = 18  # the MetaHuman body is an adult: factors are 1.0 from here on.
# Elders keep adult joints: their lower heads-tall count is stoop, which posture handles.

# Body bands (same cut-offs as BodyBand in Libs/Characters MetaHuman.h and
# EIHBodyBand in the slice): name, from age, to age, the age a proof shot uses.
BANDS = [
    ("baby", 0.0, 1.0, 0.5),
    ("toddler", 1.0, 4.0, 2.5),
    ("child", 4.0, 13.0, 8.0),
    ("teen", 13.0, 18.0, 15.0),
    ("adult", 18.0, 150.0, 30.0),
]

# Which joints each factor drives. MetaHuman body and the UE5 mannequin share
# these names. "translation" = multiply the joint's local (parent-space)
# translation, which is the length of the segment above it. "scale" = uniform
# bone scale (scales the mesh it skins and everything below it).
JOINTS = {
    "trunk": {"translation": ["spine_01", "spine_02", "spine_03", "spine_04", "spine_05",
                              "neck_01", "neck_02", "head"]},
    "leg": {"translation": ["calf_l", "calf_r", "foot_l", "foot_r"]},
    "arm": {"translation": ["lowerarm_l", "lowerarm_r", "hand_l", "hand_r"]},
    "shoulder": {"translation": ["upperarm_l", "upperarm_r"]},
    "head": {"scale": ["head"]},
    "hand": {"scale": ["hand_l", "hand_r"]},
}


def lerp_table(xs, ys, x):
    """Piecewise linear, clamped at both ends (same as table() in Appearance.cpp)."""
    if x != x or x <= xs[0]:  # NaN or below
        return ys[0]
    if x >= xs[-1]:
        return ys[-1]
    for i in range(1, len(xs)):
        if x <= xs[i]:
            t = (x - xs[i - 1]) / (xs[i] - xs[i - 1])
            return ys[i - 1] + (ys[i] - ys[i - 1]) * t
    return ys[-1]


def shares(age):
    head = 1.0 / lerp_table(AGES, HEADS_TALL, age)
    sit = lerp_table(AGES, SITTING_RATIO, age)
    return {
        "head": head,
        "trunk": sit - head,
        "leg": 1.0 - sit,
        "arm": lerp_table(AGES, ARM_SHARE, age),
        "hand": lerp_table(AGES, HAND_SHARE, age),
        "shoulder": lerp_table(AGES, SHOULDER_SHARE, age),
    }


def factors(age):
    """Joint factors at an age, relative to the adult reference body."""
    if age != age:  # NaN -> youngest, like Appearance.cpp
        age = 0.0
    c, a = shares(min(age, REFERENCE_AGE)), shares(REFERENCE_AGE)
    f = {k: c[k] / a[k] for k in ("head", "trunk", "arm", "hand", "shoulder")}
    # The ankle-to-floor part of the leg is not scaled, so the scaled part must
    # carry the whole change in leg share.
    f["leg"] = (c["leg"] - ANKLE_SHARE) / (a["leg"] - ANKLE_SHARE)
    # Height of the re-proportioned body as a share of the reference body's
    # height, before the actor is scaled. By construction it is ~1.
    f["stature"] = a["head"] * f["head"] + a["trunk"] * f["trunk"] + \
        (a["leg"] - ANKLE_SHARE) * f["leg"] + ANKLE_SHARE
    return f


def build():
    keys = []
    for age in AGES:
        f = factors(age)
        keys.append({"age": age, "headsTall": lerp_table(AGES, HEADS_TALL, age),
                     **{k: round(v, 4) for k, v in sorted(f.items())}})
    bands = []
    for name, lo, hi, shot in BANDS:
        f = factors(shot)
        bands.append({"band": name, "fromAge": lo, "toAge": hi, "proofAge": shot,
                      "factorsAtProofAge": {k: round(v, 4) for k, v in sorted(f.items())}})
    return {
        "about": "Child proportions on the adult MetaHuman skeleton. Generated by "
                 "SourceArt/Characters/Tools/body_bands.py; do not edit by hand. "
                 "A game by Apoth/TP.",
        "version": 1,
        "referenceAge": REFERENCE_AGE,
        "howToApply": [
            "Interpolate every factor linearly in 'keys' by the person's continuous "
            "AgeYears (clamp at both ends). Do not snap to bands: people grow every day.",
            "For each factor, multiply the local translation of each joint in "
            "joints[factor].translation, and set a uniform scale on each joint in "
            "joints[factor].scale, relative to the reference pose.",
            "Then scale the actor uniformly: HeightCm / (BuiltMeshHeightCm * stature), where "
            "BuiltMeshHeightCm is the standing height of that person's own built MetaHuman body in "
            "its reference pose (adults are built at their own height, so their scale is ~1.0; "
            "children are built at the smallest body, so theirs is below 1).",
            "Girth (baby fat) comes from the MetaHuman body type, not from these factors.",
        ],
        "joints": JOINTS,
        "keys": keys,
        "bands": bands,
    }


def dumps(doc):
    return json.dumps(doc, indent=2, sort_keys=False) + "\n"


def main(argv):
    text = dumps(build())
    if "--check" in argv:
        with open(OUT, "r", encoding="utf-8") as f:
            if f.read() != text:
                print("body_bands.json is stale: run SourceArt/Characters/Tools/body_bands.py")
                return 1
        print("body_bands.json is current")
        return 0
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("wrote " + os.path.relpath(OUT, REPO))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
