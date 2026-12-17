# World art tools — It's History

*A game by Apoth/TP.*

These tools turn the art contract in `Data/World/*.json` into files Unreal can import:
placeholder kit meshes, per-life colour-grade LUTs, and the editor scripts that bring both
into the project. They need Python 3, numpy and Pillow. Nothing else is required.

Do not edit generated files. Change the JSON in `Data/World/` and run the tools again.
Everything is written to `SourceArt/World/Generated/`, which git ignores (`SourceArt/World/.gitignore`).

## Run

From the repo root:

```sh
python3 SourceArt/World/Tools/kitgen.py       # -> SourceArt/World/Generated/Meshes/*.glb + kit_manifest.json
python3 SourceArt/World/Tools/kitpreview.py   # -> SourceArt/World/Generated/Meshes/kit_preview.png (contact sheet)
python3 SourceArt/World/Tools/lutgen.py       # -> SourceArt/World/Generated/LUTs/*.png, PP_ITH_*.json, grade_preview.png
python3 SourceArt/World/Tools/dressgen.py     # -> SourceArt/World/Generated/Dressing/wren_street.json + .png (--all: town)
python3 -m unittest discover SourceArt/World/Tools/tests     # or: python3 -m pytest SourceArt/World/Tools/tests
```

Every tool takes `--help`. Use `--out DIR` to write somewhere else.

## kitgen.py: placeholder modular kit

For each module in `kit.json`, kitgen writes `<id>.glb` as binary glTF 2.0. It writes the
file by hand and uses no external libraries. A module that lists `variants` also gets
`<id>_<Variant>.glb` for each variant (for example `SM_Headstone_Obelisk` or
`SM_Wall_Door_1x1_HalfGlass`). The plain `<id>.glb` is the first variant.

- **Size and pivot.** Each mesh fills `[0,sx] x [0,sy] x [0,sz]` cm with its pivot at the
  bottom-left-back corner, as `kit.json` specifies. Small chamfered tips, such as picket
  points and the obelisk apex, can sit up to one bevel short of the box.
- **Shapes.** Every part is a convex solid built as an intersection of half-spaces. Each
  convex edge gets one extra bisecting plane, which gives the chunky chamfer: 4 cm, and
  8 cm on roofs. Wall slabs, base boards and roof sections that continue into the next
  module along Y keep sharp ends so neighbouring modules join without a groove.
- **Material slots.** Each material slot gets one glTF primitive. The material is named
  after the slot (`Wall`, `Trim`, `Roof`, `Glass`, `Metal`, `Sign`, `Ground`), so Unreal
  creates slots with the same names. Primitives follow the slot order in `kit.json`.
  The base colours in the glb are for preview in glTF viewers only.
- **Attributes.**
  - `POSITION`, plus a flat-shaded `NORMAL`.
  - `TEXCOORD_0`: an object-space box projection where 1 UV = 100 cm.
    - X-facing faces: (Y, -Z)
    - Y-facing faces: (X, -Z)
    - Z-facing faces: (X, Y)
  - `COLOR_0` (linear RGBA float):
    - **R**: edge-ness. 1 on chamfer faces, 0 on flat faces. Use it as the edge-wear mask.
    - **G**: height in the module, Z / size_z. Use it for grime or damp rising from the ground.
    - **B**: per-part random (WLD-09): one stable value in 0.02..0.98 per convex solid, written for the
      slots in `kitgen.PART_RANDOM_SLOTS` (Foliage: one leaf clump = one solid, so `M_ITH_Foliage` colours
      and drops leaves clump by clump); 0 on every other slot. `ModuleMesh.add(..., part=v)` sets it explicitly.
    - **A**: 1.
- **`kit_manifest.json`.** Lists every mesh with its slots, triangle count and measured
  bounds. `ith_import_kit.py` reads it.

### Coordinate conversion (UE ↔ glTF)

| | Unreal (kit.json) | glTF 2.0 |
|---|---|---|
| units | cm | m |
| up | +Z | +Y |
| handedness | left | right |
| facade normal | +X | +X |

```
gltf.x = UE.X * 0.01
gltf.y = UE.Z * 0.01
gltf.z = UE.Y * 0.01        (normals: same swap, no scale)
```

Swapping two axes is a reflection (determinant −1). That single swap is the whole
left-handed → right-handed change, so no axis needs negating. This should be the mapping
Unreal's glTF importer and exporter use (glTF `(x, y, z)` ↔ UE `(x, z, y)`, m ↔ cm),
although it was not checked inside Unreal. Imported meshes should come back with the
`kit.json` pivot and facing. Blender reads these files as UE-with-Y-mirrored, which is the
usual Blender/UE relation. The mirror reverses triangle winding, so kitgen orders each
triangle counter-clockwise around its outward normal *after* conversion. The tests check
this for every triangle.

### Known placeholder compromises

- **`SM_Wall_Window_1x1` variant `bay`.** A real bay window projects out of the facade,
  and a 20 cm-deep module cannot hold one. The placeholder is a wide triple light.
- **`SM_Roof_Hip_Corner`.** This is built as a hip **end**: two side slopes plus a hipped
  slope facing −Y, with the +Y end open to join `SM_Roof_Gable_1x1`. An L-shaped corner
  would be concave and needs a different contract.
- **`SM_Corner_Round`.** A quarter cylinder whose axis is at X=0, Y=150. The curve runs
  from the back-left (0,0) to the front-right (150,150).

## lutgen.py: per-life colour grades

lutgen produces one LUT per entry: `neutral`, each entry in `grades[]`, and the memory
grade `echo`. Missing keys inherit from `neutral`.

- **`LUT_ITH_<id>.png`.** A 256×16 RGB Unreal LUT strip in the layout of UE's neutral
  `RGBTable16x1`:
  - The slice index is blue (`x // 16`).
  - Red is `x % 16` inside the slice.
  - Green is `y`.

  The neutral LUT is the identity to within 1/255, and the tests check this.
- **`PP_ITH_<id>.json`.** A sidecar holding the non-LUT post-process settings, using UE
  `FPostProcessSettings` names: `ColorGradingLUT`, `ColorGradingIntensity`,
  `VignetteIntensity` and `FilmGrainIntensity`, each with its `bOverride_*`. Grain and
  vignette are not LUT effects.
- **`grade_preview.png`.** A contact sheet with one row per grade. Each row shows a
  procedural test card built from `art_tokens.json` (a toy street, every palette group,
  plus grey, hue and warm ramps). The card is put through the actual 16³ LUT with trilinear
  lookup, the same way the GPU samples it, next to a neutral|graded split. It shows the LUT
  only, without vignette or grain.

### Maths

Unreal indexes the LUT with the display-referred, sRGB-encoded colour after tonemapping,
so a LUT maps sRGB to sRGB. Steps run in this order, and each one is an identity for
`neutral`:

1. Decode sRGB to linear.
2. **White balance** (linear). Multiply by `K(T)/K(6500)`, where K is the black-body
   colour from the Kang et al. 2002 Planckian-locus fit, taken to XYZ and then to linear
   Rec.709. The gains are normalised to luminance 1, so they shift hue but not exposure.
   **Lower Kelvin gives a warmer picture** (a "colour of the light" reading).
3. **Contrast** (linear, log-space pivot). `y = 0.18 * (x/0.18)^contrast`. This changes the
   slope in log exposure around 18 % mid-grey, which is UE's own pivot. Black stays black
   and mid-grey stays put. This was chosen over "around 0.5 in display space" because it
   matches what UE's `ColorContrast` does.
4. Encode back to sRGB and clip.
5. **Saturation** (display space, Rec.709 luma). `y = L + s(x − L)`.
6. **Split toning** by luma (display space). `y += strength · w(L) · L · (tint/luma(tint) − 1)`.
   This adds hue without changing luma. `w_shadow = 1 − smoothstep(0, .55, L)` and
   `w_highlight = smoothstep(.45, 1, L)`.
7. **Lift/gamma/gain** per channel (display space). `y = (gain·(lift + y(1 − lift)))^(1/gamma)`.
8. Clip and quantise to 8 bit.

Steps 5 and 6 deliberately skip clipping, so each output channel stays monotonic in its
input channel. The tests check this.

**Do not also set `WhiteTemp` in UE.** UE's `WhiteTemp` is the temperature the camera
treats as white, so `5000` there makes the picture *cooler*, the opposite of the
`grades.json` mood text. White balance is baked into the LUT, and the sidecar
intentionally leaves `WhiteTemp` unset.

## Editor scripts (`SourceArt/World/Editor/`)

> **UNTESTED IN UE.** These scripts were written against the UE 5.4+ Python API in a
> container that cannot run Unreal. They compile, and they import against a stub `unreal`
> module in the tests. Watch the Output Log the first time you run them.

Enable the **Python Editor Script Plugin** and the glTF importer (Interchange is on by
default in 5.4). Run each script in one of two ways:

- From the Output Log in `Python` mode: `py "<repo>/SourceArt/World/Editor/<script>.py" [args]`
- Headless: `UnrealEditor-Cmd.exe <Project>.uproject -run=pythonscript -script="<repo>/SourceArt/World/Editor/<script>.py"`

If the scripts can't find the repo, set the environment variable `ITH_REPO_ROOT`.

Run them in this order:

1. **`ith_make_materials.py`**
   - Creates `MI_ITH_<Slot>` and the palette variants `MI_ITH_<Slot>_<Group>_<Colour>` in
     `/Game/ItsHistory/World/Materials`. The parent comes from `kit.json`
     `material_slots`, looked up at `/Game/ItsHistory/World/Materials/Masters/M_ITH_*`.
   - If a master is missing, the script logs it and skips that master's instances. Run the
     script again after authoring the master.
2. **`ith_import_kit.py [names…]`**
   - Imports the glbs to `/Game/ItsHistory/World/Kit/<name>`.
   - Assigns `MI_ITH_<Slot>` by slot name.
   - Enables Nanite. **`M_ITH_Glass` must be Opaque or Masked for Nanite**; otherwise set
     `ENABLE_NANITE = False`.
3. **`ith_import_luts.py [grade_id]`**
   - Imports the LUTs as `/Game/ItsHistory/World/LUTs/T_LUT_ITH_<id>` with these
     settings:
     - LOD group `TEXTUREGROUP_ColorLookupTable`
     - No mipmaps
     - **sRGB on**
     - `TC_EditorIcon` (uncompressed BGRA8)
     - Clamp addressing
   - With a grade id, it also applies that LUT and its sidecar settings to the selected
     PostProcessVolume(s).
4. **`ith_set_wear.py <condition> [dmi|cpd]`**
   - Sets material Wear = (100 − condition)/100 on the selected actors.

Shared paths and JSON loading live in `ith_common.py`.

### What the masters should expose (for the master spec)

- **`BaseColor`**: vector, linear colour.
- **`LayerIndex`**: scalar. siding 0, brick 1, stone 2, stucco 3, paint 4, metal 5.
- **`Wear`**: plain scalar parameter, **0..1** (0 new .. 1 ruin) = Wear/100. This is the
  engine contract (Docs/INTEGRATION.md): `AIHBuildingActor::ApplyWear` writes it into a dynamic
  instance of every material on the actor. `ith_set_wear.py` does the same in the editor
  (`dmi`, default); `cpd` writes Custom Primitive Data[0] instead, for masters that opt in.
  See `Docs/Materials.md`.
- Use vertex colour R as the edge-wear mask and G as the height (grime) mask.
- Wear stages are `[wear_min, wear_max)`, and `empty_lot` also includes 100: a value exactly on a
  boundary belongs to the *higher* stage, as in Build's `ihb::wearStage`, so Wear 80 counts as `ruin`.
  (Sim `Building::stage()` keeps condition 20.0 exactly in Derelict; only exact edges differ.)
