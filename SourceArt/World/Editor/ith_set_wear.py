"""ith_set_wear -- set building Wear from a sim condition (A game by Apoth/TP).

*** UNTESTED IN UE: written against the UE 5.4+ Python API in a cloud
*** container that cannot run Unreal. Check the Output Log on first run.

Wear (0..100, Data/wear_stages.json) = 100 - sim condition. In materials the
scalar parameter 'Wear' is 0..1 (= Wear/100), which is the engine contract in
Docs/INTEGRATION.md: at runtime AIHBuildingActor::ApplyWear writes it into a
dynamic material instance of every material on the actor. This editor helper
does the same so a building can be previewed at any stage without playing.

MODE='dmi' (default) matches the runtime. MODE='cpd' also writes Custom
Primitive Data index 0, for masters that opt in (see Docs/Materials.md).

Usage (select building actors in the level first):
    py "<repo>/SourceArt/World/Editor/ith_set_wear.py" 35       # condition 35 -> Wear 65 (derelict)
    py "<repo>/SourceArt/World/Editor/ith_set_wear.py" 35 cpd   # Custom Primitive Data instead
From other scripts:
    import ith_set_wear; ith_set_wear.set_actor_condition(actor, 35)
"""
from __future__ import annotations

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ith_common as C  # noqa: E402

try:
    import unreal  # type: ignore
except ImportError:
    unreal = None

MODE_CPD = "cpd"
MODE_DMI = "dmi"


def _primitive_components(actor):
    return list(actor.get_components_by_class(unreal.PrimitiveComponent))


def set_actor_wear(actor, wear: float, mode: str = MODE_DMI) -> int:
    """Set Wear (0..100) on every primitive component of an actor. Returns count.
    Materials receive Wear/100 (0 new .. 1 ruin), as the runtime does."""
    wear = max(0.0, min(100.0, float(wear))) / 100.0
    n = 0
    for comp in _primitive_components(actor):
        if mode == MODE_CPD:
            # default CPD is serialised with the level (editor); the runtime
            # value is what the sim/C++ sets during play.
            if hasattr(comp, "set_default_custom_primitive_data_float"):
                comp.set_default_custom_primitive_data_float(C.WEAR_CPD_INDEX, wear)
            comp.set_custom_primitive_data_float(C.WEAR_CPD_INDEX, wear)
        else:
            for i in range(comp.get_num_materials()):
                mid = comp.create_dynamic_material_instance(i)
                if mid is not None:
                    mid.set_scalar_parameter_value(C.PARAM_WEAR, wear)
        n += 1
    return n


def set_actor_condition(actor, condition: float, mode: str = MODE_DMI) -> dict:
    """Sim condition (100 = pristine) -> Wear; returns the wear stage dict."""
    wear = C.wear_from_condition(condition)
    stage = C.wear_stage(wear)
    n = set_actor_wear(actor, wear, mode)
    C.log(f"{actor.get_actor_label()}: condition {condition} -> Wear {wear:.0f} ({stage['id']}), {n} components")
    return stage


def set_selected(condition: float, mode: str = MODE_DMI) -> int:
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_selected_level_actors()
    if not actors:
        C.warn("no actors selected")
    for a in actors:
        set_actor_condition(a, condition, mode)
    return len(actors)


if __name__ == "__main__":
    args = C.script_args()
    cond = float(args[0]) if args else float(os.environ.get("ITH_CONDITION", "100"))
    mode = args[1] if len(args) > 1 else MODE_DMI
    if unreal is None:
        w = C.wear_from_condition(cond)
        print(f"condition {cond} -> Wear {w} ({C.wear_stage(w)['id']})")
    else:
        set_selected(cond, mode)
