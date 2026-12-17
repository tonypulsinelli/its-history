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
| `shotdiff.py` | Shot diff (PIP-02): compares two folders of runner screenshots view by view (below) | PC (Unreal's Python) or containers |
| `Runner/package.bat`, `Runner/package.ps1` | Runner step `package`: editor build, `BuildCookRun` Win64, then a smoke run of the packaged game | Tony's PC (`tools\`) |
| `Runner/ih_loop.ps1` | Runner loop v2 (PIP-03): the v1 request file plus a priority job queue, per-step time caps, an editor-open guard and `runner-status.json` (below) | Tony's PC (`tools\`), tested under pwsh |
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

## Shot diff

```sh
python3 Tools/Pipeline/shotdiff.py BASELINE_DIR NEW_DIR --out diff/   # exit 0 match, 2 differ, 1 bad input
```

Per view (PNG name) it averages 8x8 blocks and counts the blocks whose colour moved more than 12
(0-255). Over 2% of blocks moved marks the view CHANGED. That passes TAA and particle noise, and
catches a moved camera, a missing house, a black frame or a lighting break. It also reports views
that are MISSING, NEW or a different SIZE, plus brightness before and after. `--out` writes
`report.md`, `report.json` and `<view>.diff.png` heat maps (red = changed blocks). Tune with
`--threshold` and `--block-delta`. It's pure Python, about 3 s per 1080p shot.

Use it to compare a slice build's `shots\` with the last good set, `shots-packaged\` with
`shots\` (does the packaged game look like the editor build?), or the same views before and
after a lighting or art PR.

## Packaged build (runner step `package`)

Install: Slice copies `Runner/package.bat`, `Runner/package.ps1`, `Runner/package_report.py` and
`shotdiff.py` into the runner's `tools\` folder (`Claude outputs\ItsHistory\tools\`). Then queue `package` like any step.

1. `build.bat` (sync + editor compile). Stops here if that fails.
2. `RunUAT BuildCookRun -platform=Win64 -clientconfig=Development -build -cook -stage -pak -iostore -compressed -archive`
   into `packaged\` (the last package moves to `packaged-prev\`; older ones are deleted). Killed after 4 h.
3. Smoke: the packaged game runs the slice's `-ihshots` tour into `shots-packaged\` and quits. Killed after 10 min.
4. `package_report.py` writes `logs\package-summary.json`, appends `logs\package-history.csv`
   and puts the summary under the `exit=N` line of `logs\package.result.txt`.
5. If `shotdiff.py` is installed, it compares `shots-packaged\` with the editor build's `shots\`
   into `logs\shotdiff-packaged\` and `logs\shotdiff-packaged.txt`. This is information only and doesn't change the exit.

The report also counts cooked packages (.uasset/.umap) per content folder (`ItsHistory/<Studio>`, and any
other top-level folder such as Megascans) against the source in `Game\Content`. It flags a folder that has
source assets but nothing cooked: the packaged game won't have them (only soft-referenced and outside
`DirectoriesToAlwaysCook`). Step `package_report` (`Runner/steps/package_report.bat`) re-runs only the report on the
last package output.

`logs\package.txt` containing `shipping` makes a Shipping package instead (no logs in the smoke run).
Nightly means: Slice queues `package` once a day in the QA nightly slot (queue order 5 in
`Docs/STUDIOS.md`), while Tony is away from the PC. Nothing is scheduled on the PC itself.

### Publishing a playable build (step `publish_playable`, PIP-09)

Install `Runner/steps/publish_playable.bat` and `Runner/how_to_play_launch.txt` into `tools\`.
The step publishes only when the last `logs\package.result.txt` starts with `exit=0`. It mirrors
`packaged\Windows` into `builds\FirstPlayable\`, replacing any older copy, and writes `HOW-TO-PLAY.txt`
beside `ItsHistory.exe`. That file is built from `how_to_play_launch.txt` (how to launch, where the logs go,
the console), Gameplay's controls in `logs\how_to_play_controls.txt` if that file exists, and the package's
result line. The step never starts the game. Queue it right after `package`:
a job file with the two lines `package` and `publish_playable`.

## Runner loop v2 and the job queue (PIP-03)

`Runner/ih_loop.ps1` is a drop-in replacement for the runner's `tools\ih_loop.ps1`. Slice installs it
after a dry run. Everything v1 does stays the same: `logs\build-request.txt` takes one step name
(and `stop_loop`), `runner.txt` keeps its `run X` / `done X exit=N` lines, and each step still writes
its own `logs\<step>.result.txt`. What v2 adds:

- **Job queue:** `logs\queue\<prio>-<yyyyMMddHHmmss>-<studio>-<slug>.txt` holds 1 to 12 plain step names, one per
  line (`#` lines are comments). Steps run in order, and the job stops at the first failing step. Prio 1 to 5 follows the
  STUDIOS.md queue order. Lowest prio runs first, then the oldest, and the request file always goes first.
  Step inputs stay in their own files (`script.txt`, `views.txt` and so on). Finished jobs move to `queue\done\`
  with their results added. Bad names or steps move to `queue\rejected\`. Only Slice, or jobs Slice approves,
  write to the queue.
- **Failure:** a step fails if its process exits non-zero or if the first line of the result file it wrote
  this run is `exit=N` with N not 0.
- **Editor guard:** a `build*` step fails at once with `exit=90 editor open` when an `UnrealEditor.exe`
  has `ItsHistory.uproject` on its command line. It doesn't wait.
- **Time caps:** `tools\caps.txt` takes lines of `step=minutes` (the default is 180). A step over its cap has its
  process tree killed and gets `exit=124` in `runner.txt` and in its result file.
- **Status:** `logs\runner-status.json` (written atomically, no BOM) shows the running job, step and start
  time, the queue, and the last 20 jobs with exit, failed step and minutes.
- The loop waits for the step's own `cmd.exe` to exit, not for everything it started. So a step
  that `start`s a long-lived program no longer blocks the runner. Steps should still never do that.

### Memory guard (PIP-05)

Tony's rule (16 Dec): keep his PC under about 75% RAM, and use that whole budget. Don't throttle below it.

- **Start:** a heavy step (anything not in the light list: `loggrep`, `close_editor`,
  `enginefile`, `listdl`, `findfab`, `wait_no_editor`) waits while RAM use is over 70% (`max_used_pct` 75 minus
  `start_margin_pct` 5), or while any other Unreal process runs (editor, commandlet, shader workers, UBT,
  AutomationTool, UnrealPak, the packaged game), so two never run at once. It fails with `exit=91` after `wait_max_min` (120).
- **Sizing:** right before each heavy step, the room left under 75% sets the UBT parallel actions (2.5 GB each)
  and the shader workers (1.5 GB each). They're written to `C:\ItsHistory\Game\Saved\UnrealBuildTool\BuildConfiguration.xml`
  (UBT reads it on its own) and `tools\_limits.bat` (`IH_UE_LIMITS=-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=N`).
  Slice's step .bat files call `_limits.bat` and append `%IH_UE_LIMITS%` to Unreal command lines. `package.ps1` passes it to the cook.
- **While running:** RAM over 75% for `over_sec` (60) stops the step's process tree with `exit=92`. Later runs then
  size themselves 30% smaller (`tools\limits-shrink.txt`), and each clean heavy step grows them back 10%.
- **Settings:** set any of these as numbers in `tools\caps.txt`: `max_used_pct`, `start_margin_pct`, `over_sec`, `wait_max_min`,
  `per_action_gb`, `per_shader_worker_gb`, `max_build_actions`, `max_shader_workers` (the last two pin the
  counts). A hand-written `BuildConfiguration.xml` without the `ih-pipeline` marker is never overwritten.

### Parallel jobs (v3, PIP-06)

Tony, 16 Dec: "you can do more than one at a time just dont go over 80% ram usage". Slice set
`max_used_pct=80` in `caps.txt`. The loop now runs several jobs at once under that ceiling.

- **Step classes** come from `tools\steps.txt`, one `name=class[,peak]` per line:
  - `light`: never gated (the built-in light list is always light).
  - `exclusive`: runs alone. Nothing of ours runs beside it, and it waits for foreign Unreal processes to end.
    **Every step not listed is exclusive**, so an empty `steps.txt` behaves like v2. `build*`, `sync*`,
    `unpack*` and `package*` are always exclusive, whatever `steps.txt` says. They change the one shared tree in
    `C:\ItsHistory`, or relink DLLs that a running editor or game holds.
  - **How overlap actually happens:** there's one working tree, so a job that unpacks its own delta always runs
    alone. Overlap comes from splitting work into one exclusive `unpack`/`sync`/`build` job, followed by several
    shared jobs that only read that tree. `Runner/steps/job_script.bat` and `job_shots.bat` are ready-made shared steps.
  - `shared,N`: may overlap other shared steps. N is its expected RAM peak in percentage points
    (MetaHuman editor about 30, a build about 20, `-game` shots about 10; default 20).
    Only list a step as shared once it reads its inputs per job (`%IH_JOB%`) and writes its verdict to
    `%IH_RESULT%`. Shared steps' results come only from `%IH_RESULT%` (or their exit code).
- **Per job:** each step gets `IH_JOB` (the job file name without `.txt`) and
  `IH_RESULT` (`logs\jobs\<job>\<step>.result.txt`). The loop's own verdicts (90, 91, 92, 124, 126) go to
  that file and to the v1 `logs\<step>.result.txt`.
- **Admission:** at most `max_jobs` (3) jobs, and one job per studio (the 3rd part of the job name), so two
  editors never save into the same studio folder. A step starts only if RAM use is under
  `max_used_pct - start_margin_pct` and **RAM now + peaks of steps started in the last `ramp_sec`
  (180) + its own peak ≤ `max_used_pct`**. An exclusive job waiting at the head of the queue holds back the jobs
  behind it, so it can't starve. The request file still goes first.
- **Over the ceiling** for `over_sec` (60): only the **newest** running step is stopped (`exit=92`). If other
  jobs were running, its job goes back into the queue once, from the stopped step (`# requeued after RAM stop`;
  the stopped run goes to `queue\done\`). If it was alone, it fails as in v2. Limits shrink 30% either way.
- `runner-status.json` `running` is now a list: job, step, class, est_pct, started, waiting.

Dry run: `powershell -NoProfile -ExecutionPolicy Bypass -File ih_loop.ps1 -Once` handles what's pending and
then exits. The tests (`tests/test_ih_loop.ps1`) run under pwsh on Linux with sh scripts standing in for the steps.

Run the tests: `.github/local-ci.sh Tools/Pipeline` (or `ctest` in a build of this folder).

## Editor asset audit (PIP-04)

`Game/Scripts/ith_pipeline_audit.py` (Slice OK'd the name) runs under `run_script` or `job_script` in the commandlet.
It reads the asset registry only. It never loads, saves or dirties an asset, so it is light on RAM even with GASP's
~2,700 assets. The rules are in `Editor/asset_audit.py` and are tested on Linux by `tests/test_asset_audit.py`. The PC
needs that file at `C:\ItsHistory\Tools\Pipeline\Editor\` (include it in the sync delta).
The report goes to `logs\Pipeline\asset-audit.{json,md}` (or `Saved\Pipeline\`) and lists:

| Code | Meaning |
|---|---|
| BROKEN-REF | a /Game package hard-references a /Game package that doesn't exist |
| TEX-BIG | texture side over 4096 |
| TEX-NPOT | texture side not a power of two (no mips or streaming) |
| MESH-HEAVY | static mesh over 100k triangles with Nanite off |
| NOT-COOKED | top-level folder outside /Game/ItsHistory that nothing in /Game/ItsHistory hard-references (a packaged game lacks it unless it is in DirectoriesToAlwaysCook) |

A missing registry tag never produces a finding. It is counted under "unknown". Material compiles are not checked.

## One-exe link check (PIP-11, `symclash.py`)

The packaged game links every studio lib and the sim into one exe. The editor builds one DLL per module,
so it never sees two libs that define the same global symbol, but the package link fails on it
(Vehicles and VFX both defined `ihv::dumpConfig`/`ihv::defaultConfig`, 16 Dec). After the libs stage, `.github/local-ci.sh`
runs `symclash.py`. It reads the objects of every static-library target in `build-ci-Libs-*` and `build-ci-sim-g++`,
maps each object back to its source file, and reports strong global symbols (nm T/D/B/R) defined by two
different source files. A lib that compiles another lib's or the sim's sources is the same source, so that is not a clash.
A full run fails on a clash. A partial run only warns, because it can read older build dirs.
Fix a clash with a studio-unique namespace, or make the symbol `static`/`inline`/anonymous-namespace.

## Nightly package (PIP-12)

The nightly package runs by itself. ih_loop v3.3 reads `tools\schedule.txt`, with lines in the form
`HH:mm[-HH:mm] <prio> <studio>-<slug> step[,step...]`. It drops that job into the queue once per day, inside the window.
The window defaults to start + 3 h and may cross midnight. Last fire dates are kept in `tools\schedule-state.txt`.
`-Once` dry runs never fire it, so the loop's install check can't start a package.

Install into `tools\`: `Runner/steps/nightly.bat`, `Runner/nightly_status.py`, `Runner/package_budget.json`,
plus the updated `package.ps1` and `package_report.py`. Then add:

```
schedule.txt:  03:30-06:00 5 pipeline-nightly nightly
caps.txt:      nightly=330
```

`nightly` does three things:
1. It runs `package`: build, cook, the packaged shot tour, a shot diff against the last package, and budgets.
2. If `package` passed and `pkgsmoke` is installed, it runs Slice's `pkgsmoke`.
3. It rewrites only the Pipeline section of `Claude outputs\ItsHistory\STATUS.md`, between the PIP-12 markers. The rest of the file is kept.

The section shows the verdict, package and cook minutes, the smoke results, pictures changed since the last package,
sizes, warnings, budgets and flags. The tree label comes from the first line of `logs\tree.txt`. Slice writes the
batch or main sha there when it syncs.

Budgets are in `Runner/package_budget.json`. Each is a maximum, except `*_min`:
`cook_minutes`, `package_minutes`, `archive_mb`, `containers_mb`, `warnings` and `smoke_pictures_min`.
`package_report.py --budget` checks them, and anything over shows as "PASSED, over budget". Cook minutes come from
UAT's "Took Ns to run ..." lines inside the cook phase.
The first values are generous. Pipeline tightens them after the first passing nightly runs.

## Why did the PC restart? (PIP-13)

`Runner/whyreboot.ps1` reads the Windows System event log, which needs no admin, and writes the last 48 h of
restart evidence to `logs\reboots.txt`, newest first. Its first line is a one-line `VERDICT`. The events it reads:

| Event | Meaning |
|---|---|
| 1074 | Restart requested by a process or person, e.g. Windows Update's TrustedInstaller/MoUsoCoreWorker, or the user |
| 6008 | The previous shutdown was unexpected |
| 41 | Kernel-Power: no clean shutdown (power or crash) |
| 1001 | Blue screen, with its stop code |
| 19 / 20 / 43 | Windows Update installed, failed, started |
| 12 / 13 | Boot and shutdown times |

The loop (v3.3+) runs it once at startup and logs `restart check: VERDICT ...` in `runner.txt`, so every restart
leaves its reason. Step `whyreboot` (light) runs it on demand. Install `whyreboot.ps1` and `steps/whyreboot.bat` into `tools\`.
