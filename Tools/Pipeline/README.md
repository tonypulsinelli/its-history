# Pipeline and performance tools

*It's History* — a game by **Apoth/TP**. Owner: Pipeline studio (cards `PIP-`).
Packaged builds, asset and licence checks, shot diffs and PC runner improvements, so the
studios wait less for Tony's PC. Shares perf budgets with QA (`Tools/QA/Unreal/budgets.json`, QA-12).
No paid services and no GitHub-hosted runners: everything here runs in a thread's container
(through `.github/local-ci.sh`) or on Tony's PC runner (through Slice's queue).

## What's here

| Path | What it is | Runs where |
|---|---|---|
| `validate_assets.py` | Asset and licence validator over the git index (below) | containers, `local-ci.sh` |
| `tests/` | Its unit tests, each on a throwaway git repo | `local-ci.sh` |
| `Runner/package.bat`, `Runner/package.ps1` | Runner step `package`: editor build, `BuildCookRun` Win64, then a smoke run of the packaged game | Tony's PC (`tools\`) |
| `Runner/package_report.py` | Summarises a packaged build: exit, minutes, sizes, warnings by category, smoke result, growth vs last run | PC (Unreal's bundled Python) or anywhere on a copied log |

## Asset and licence validator

```sh
python3 Tools/Pipeline/validate_assets.py              # exit 1 on any error; prints ASSET CHECK PASSED/FAILED
python3 Tools/Pipeline/validate_assets.py --json a.json
```

| Check | Fails when |
|---|---|
| `LIC-BANNED` | A licence in use in any `SourceArt/<Studio>/LICENSES.md` table is GPL/AGPL/LGPL, NC, SA, ND, or personal/editorial use only. Tables under a "Rejected"/"Not allowed" heading, and rows that say "Not allowed", are skipped: they are our lists of what we refuse. |
| `LIC-MISSING` | An art, audio, font or mesh file in `SourceArt/<Studio>/` or `Game/Content/ItsHistory/<Studio>/` is not named in that studio's `LICENSES.md`: by file name, by stem, or by its folder written as `Folder/` (use that for files our own tools generate). `.uasset`/`.umap` are exempt: log the source asset instead. |
| `LFS-NOT-POINTER` | A type `.gitattributes` sends to Git LFS was committed raw (`git lfs install` was skipped). |
| `BLOB-TOO-BIG` | Any other blob is over 5 MB. |
| `LFS-QUOTA` | LFS content passes 80% (warning) or 100% (error) of GitHub's free 1 GiB. The budget is $0, so going over blocks pushes. |
| `JUNK` | Unreal/IDE output (`Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, `.vs/`), Python caches (`__pycache__/`, `.pyc`) or `.exe/.dll/.pdb/.lib/.so/.dylib` is committed. |
| `UE-PATH` | A `.uasset`/`.umap` sits outside `Game/Content/ItsHistory/<Studio>/`, or a map is outside Slice's `Core/`/`Slice/` or a studio's `Levels/` (maps belong to Slice). |
| `DATA-PARSE` | JSON under `Data/` or `Config/` doesn't parse (whole-line `//` comments are allowed, as the sim allows them), or a `Data/` CSV row has a different column count from its header (`#` lines are comments). |
| `CREDIT` | `README.md` lacks the creator credit "Apoth/TP". |

It reads only the git index, so check what you are about to commit: `git add` first.

## Packaged build (runner step `package`)

Install: Slice copies `Runner/package.bat`, `Runner/package.ps1` and `Runner/package_report.py`
into the runner's `tools\` folder (`Claude outputs\ItsHistory\tools\`). Then queue `package` like any step.

1. `build.bat` (sync + editor compile). Stops here if that fails.
2. `RunUAT BuildCookRun -platform=Win64 -clientconfig=Development -build -cook -stage -pak -iostore -compressed -archive`
   into `packaged\` (the last package moves to `packaged-prev\`; older ones are deleted). Killed after 4 h.
3. Smoke: the packaged game runs the slice's `-ihshots` tour into `shots-packaged\` and quits. Killed after 10 min.
4. `package_report.py` writes `logs\package-summary.json`, appends `logs\package-history.csv`
   and puts the summary under the `exit=N` line of `logs\package.result.txt`.

`logs\package.txt` containing `shipping` makes a Shipping package instead (no logs in the smoke run).
Nightly means: Slice queues `package` once a day in the QA nightly slot (queue order 5 in
`Docs/STUDIOS.md`), while Tony is away from the PC. Nothing is scheduled on the PC itself.

Run the tests: `.github/local-ci.sh Tools/Pipeline` (or `ctest` in a build of this folder).
