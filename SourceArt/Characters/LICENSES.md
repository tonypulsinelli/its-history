# Character studio: outside assets and their licences

*It's History*, a game by Apoth/TP.

Rule (Tony, 2026-12-16): any source is allowed if it is **free** and we may **sell the game
with it inside**. No NC (non-commercial) or SA (share-alike) licences, no GPL. Record every
outside asset here before it lands in the repo: what it is, where from, the licence, and a
link to the licence text.

| Asset | Source | Licence | Commercial game OK | Notes |
|---|---|---|---|---|
| MetaHuman faces, bodies, grooms, rig | Epic Games, MetaHuman Creator in Unreal Engine | Unreal Engine EULA (MetaHuman included) | Yes. Free under $1M revenue, then standard UE terms | https://www.metahuman.com/license. Re-check the FAQ before the first commercial build. |
| MetaHuman Creator built-in wardrobe (clothing), grooms and the 29 character presets | Epic Games, MetaHuman Character plugin shipped with Unreal Engine 5.6+ | Unreal Engine EULA / MetaHuman licence | Yes, same terms as above | Used by `Data/Characters/wardrobe_sets.json`, `Data/Characters/face_bank.json` (preset face landmarks, CHR-02) and `ith_chr_cast`. Nothing is copied into the repo; assets stay in the engine plugin and the game's cooked content. |
| Epic's free MetaHuman clothing ("MHC Web App to Parametric Clothing Set"), 20 items: Jeans, Slim Jeans Variants, Boots, Chelsea Boots, Hoodie, Sweater, Techwear Outfit, Shorts, Cargo Pants, T Shirt Variants, Tucked T Shirt Variants, Crop Top Variants, Yoga Pants Variants, Oxfords, Loafers, Flats, FlipFlops, Hightops, Running Shoes, Casual Sneakers | Epic Games on Fab (e.g. https://www.fab.com/listings/07dc895c-7402-411c-a74a-e1c47b33ac68 ; listing ids 07dc895c, c5ed3971, c6596c37, b910abee, fae6467c, d401d47a, 9e04c752, 1904a7ee, 586d2fd4, 1b1009ae, 839b9239, 39bcebb4, 518ee338, 25b79aec, 2f631109, 735c8256, 73272acc, 0bdf37d3, c79be75e, 7e58d5c5) | **Fab Standard License** (https://www.fab.com/eula), $0 on both the Personal and Professional tiers. Confirmed on each listing when claimed to Tony's Fab library, 16 Dec 2026. | Yes: the Standard License allows use in a sold game. The assets ship only inside the built game, never as source files. | Listed by Fab for MetaHuman in UE 5.6/5.7; our project is 5.8, so check the import. Imported into `/Game/Fab` through the editor's Fab panel (Slice, on Tony's PC). Crop tops and yoga pants are for women and girls from 13 only; flats are for women. |
| OpenRigLogic (RigLogic and DNA libraries) | Epic Games, MetaHuman Devkit | MIT | Yes | Only if we use the DNA libraries outside the engine. |

Our own data and code (body proportions, wardrobe mapping, cast) are original work.
Body proportion tables in `Tools/body_bands.py` are rounded population averages (facts,
not copied tables). Nothing else is in use yet. No assets from Fab or other stores have been added; each one
must be listed here (with its Fab licence type) before it is.
