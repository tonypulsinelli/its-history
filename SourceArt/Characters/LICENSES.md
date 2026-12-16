# Character studio: outside assets and their licences

*It's History*, a game by Apoth/TP.

Rule (Tony, 2026-12-16): any source is allowed if it is **free** and we may **sell the game
with it inside**. No NC (non-commercial) or SA (share-alike) licences, no GPL. Record every
outside asset here before it lands in the repo: what it is, where from, the licence, and a
link to the licence text.

| Asset | Source | Licence | Commercial game OK | Notes |
|---|---|---|---|---|
| MetaHuman faces, bodies, grooms, rig | Epic Games, MetaHuman Creator in Unreal Engine | Unreal Engine EULA (MetaHuman included) | Yes. Free under $1M revenue, then standard UE terms | https://www.metahuman.com/license. Re-check the FAQ before the first commercial build. |
| MetaHuman Creator built-in wardrobe (clothing) and grooms | Epic Games, MetaHuman Character plugin shipped with Unreal Engine 5.6+ | Unreal Engine EULA / MetaHuman licence | Yes, same terms as above | Used by `Data/Characters/wardrobe_sets.json` and `ith_chr_cast`. Nothing is copied into the repo; assets stay in the engine plugin and the game's cooked content. |
| OpenRigLogic (RigLogic and DNA libraries) | Epic Games, MetaHuman Devkit | MIT | Yes | Only if we use the DNA libraries outside the engine. |

Our own data and code (body proportions, wardrobe mapping, cast) are original work.
Body proportion tables in `Tools/body_bands.py` are rounded population averages (facts,
not copied tables). Nothing else is in use yet. No assets from Fab or other stores have been added; each one
must be listed here (with its Fab licence type) before it is.
