# Interiors studio: asset licences

*It's History*, a game by **Apoth/TP**.

Every asset Interiors ships is listed here with its source and licence. Only licences that
allow a sold game: Fab Standard licence (Megascans, free since 12 Nov 2026), CC0 (Poly Haven,
ambientCG) or our own work. No GPL, no NC (non-commercial), no SA (share-alike), no paid
assets without Tony's OK. No real brands, logos, band names or products on any prop.

| Asset | Used for (props.csv ids) | Source | Licence | Date |
|---|---|---|---|---|
| INT-01 blockout: Unreal engine basic shapes (`/Engine/BasicShapes`) and our own material `M_INT_Blockout` | fallback for any prop without a mesh | Unreal Engine content, our own material | engine content used in-editor; material owned by the project | 2026-12-15 |
| `SM_INT_<propId>` meshes, all 255 rows of `Data/Interiors/props.csv` (furniture, fittings, clutter, readable records) | every props.csv id | Original work, generated procedurally by `SourceArt/Interiors/Tools/propgen.py` (INT-02), using World art's own `kitgen.py` as a library; no third-party meshes, scans, textures, brands, logos or real text | Owned by the project (Apoth/TP) | 2026-12-16 |
| `M_INT_Prop` master and `MI_INT_<Slot>[_<RRGGBB>]` instances | every `SM_INT_` mesh | Original work, made by `SourceArt/Interiors/Editor/ith_int_import_props.py` | Owned by the project (Apoth/TP) | 2026-12-16 |

The `source` column of props.csv still names the scanned surfaces (Megascans, Poly Haven) a later
card may put on these meshes; each one is added here before it is committed.
