"""Lists the parameters of the volumetric cloud material our sky uses (LGT-14 probe).

Lighting studio, It's History, a game by Apoth/TP. Read-only: loads assets and
logs, saves nothing. Writes the same lines to <ITH_RUNNER_OUT>/Lighting/cloudprobe.txt.
"""
import os

import unreal

CANDIDATES = [
    "/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst",
    "/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud",
    "/Engine/EngineSky/VolumetricClouds/m_VolumetricCloud",
]
LINES = []


def log(msg):
    LINES.append(msg)
    unreal.log(f"[ITH LGT cloudprobe] {msg}")


def describe(path):
    asset = unreal.load_asset(path)
    if asset is None:
        log(f"{path}: not found")
        return
    log(f"{path}: {asset.get_class().get_name()}")
    MEL = unreal.MaterialEditingLibrary
    for kind, getter in (("scalar", "get_scalar_parameter_names"), ("vector", "get_vector_parameter_names"),
                         ("texture", "get_texture_parameter_names")):
        try:
            names = getattr(MEL, getter)(asset)
        except Exception as ex:  # noqa: BLE001
            log(f"  {kind}: unreadable ({ex.__class__.__name__}: {ex})")
            continue
        for n in names:
            value = ""
            try:
                if kind == "scalar":
                    if isinstance(asset, unreal.MaterialInstance):
                        value = MEL.get_material_instance_scalar_parameter_value(asset, n)
                    else:
                        value = MEL.get_material_default_scalar_parameter_value(asset, n)
                elif kind == "vector":
                    if isinstance(asset, unreal.MaterialInstance):
                        value = MEL.get_material_instance_vector_parameter_value(asset, n)
                    else:
                        value = MEL.get_material_default_vector_parameter_value(asset, n)
            except Exception as ex:  # noqa: BLE001
                value = f"? ({ex.__class__.__name__})"
            log(f"  {kind} {n} = {value}")
    if isinstance(asset, unreal.MaterialInstance):
        try:
            log(f"  parent: {asset.get_editor_property('parent').get_path_name()}")
        except Exception as ex:  # noqa: BLE001
            log(f"  parent: unreadable ({ex.__class__.__name__})")


def main():
    try:
        comp = unreal.VolumetricCloudComponent.get_default_object()
        mat = comp.get_editor_property("material")
        log(f"VolumetricCloudComponent default material: {mat.get_path_name() if mat else None}")
    except Exception as ex:  # noqa: BLE001
        log(f"VolumetricCloudComponent default material unreadable ({ex.__class__.__name__}: {ex})")
    for path in CANDIDATES:
        describe(path)
    out = os.environ.get("ITH_RUNNER_OUT")
    if out:
        os.makedirs(os.path.join(out, "Lighting"), exist_ok=True)
        with open(os.path.join(out, "Lighting", "cloudprobe.txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(LINES) + "\n")
    log("IH_LGT_CLOUDPROBE done")
