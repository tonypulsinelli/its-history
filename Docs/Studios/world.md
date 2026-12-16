# World art studio

*It's History, a game by Apoth/TP.* Owns `SourceArt/World/` and `Game/Content/ItsHistory/World/`.

- Art bible: [SourceArt/World/Docs/ArtBible.md](../../SourceArt/World/Docs/ArtBible.md)
- Contract data (palette, Wear stages, life grades, kit, decay rules, lighting): `Data/World/`
- Tools and tests: `python3 -m unittest discover SourceArt/World/Tools/tests`
- Unreal editor scripts: `SourceArt/World/Editor/`, driven by `Game/Scripts/ith_world_house.py` (Slice-approved), which builds the placeholder masters, imports the kit and assembles `BP_ITH_House_A` for the Wear proof. Proven on Tony's PC through the runner (16 Dec); set `ITH_REBUILD_MASTERS=1` to force-rebuild placeholder masters.
- Look-dev page: `SourceArt/World/Preview/index.html` (open in a browser)
- Licences: `SourceArt/World/LICENSES.md`

Contracts we read: `AIHBuildingActor`, `UIHBuildingKit`, `UIHEraLook`/`FIHGrade` (Slice, Docs/INTEGRATION.md).
Contracts we own: the look of Wear stages, the life grades, the palette.

Open items for Ops: `Docs/STUDIOS.md` still lists era LUTs for 1985/1996/2011/2026 and "7 condition stages".
Grades now follow the years between lives (no calendar), and the sim has 6 stages (art splits Pristine
into new and kept, so the art table has 7). Board card WLD-04 needs the same wording.
