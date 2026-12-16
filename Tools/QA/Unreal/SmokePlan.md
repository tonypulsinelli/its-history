# First-playable smoke test (OPS-13)

Owner: QA. Run 03:00–03:45Z on 17 Dec against the packaged Windows build, through Slice's runner
queue. Until the package exists, run the same checks on the editor's `-game` mode after each Slice
batch. Blocking bugs go straight to the owning studio, with a cc to Ops.

**Pass bar.** Every **Must** row passes and nothing crashes. A failed **Should** row is filed but
doesn't block the hand-off to Tony.

## A. Automated pass (log-checked, about 6 minutes)

The build must be **Development**, not Shipping: the `ih.*` console commands don't exist in
Shipping.

Command, run by the runner on the PC:

    ItsHistory.exe -windowed -ResX=1920 -ResY=1080 -log -ihsmoke -abslog=<logs>\smoke.log

Slice added `-ihsmoke` (PR #185, `IHShotDirector::BuildSmoke`); each step logs `IH_SMOKE step ...` and the log goes to `logs\ih-smoke.log`. It plays this script with
real-time waits, saving a screenshot after each step to `shots\smoke\NN.png` with HighResShot 1:

| # | Step | Wait |
|---|---|---|
| 1 | Title screen up | 5 s |
| 2 | New game, Wren Street loads, follow cam on the player | 20 s |
| 3 | Pan W/A/S/D for 3 s each, rotate Q/E, zoom in and out | 15 s |
| 4 | Queue one needs action through the day plan (eat or sleep) and let it play at Normal | 30 s |
| 5 | One dare through the wheel's Take a risk confirm (any danger; the sim decides) | 10 s |
| 6 | `ih.speed 3` for 20 s, then `ih.age 30` | — |
| 7 | `ih.die` (Slice's debug path) | — |
| 8 | Let the death scene, time-skip sequence and rebirth play. If the rebirth choice appears, take the first option | up to 120 s |
| 9 | Play the next life at Normal; pan the camera | 60 s |
| 10 | Quit through the menu (RequestExit) | — |

Then `python Tools/QA/Unreal/smoke_check.py <logs>\smoke.log` checks the log:

| Check | Level | Log evidence |
|---|---|---|
| Narrative data loaded | Must | `IH_NARRATIVE loaded ... life events` |
| A run started | Must | `New run: seed` |
| The first life ended through the debug path | Must | `Life 1 ends:` |
| The time-skip ran | Must | `Time-skip A -> B (N years)` |
| A second life started | Must | `Phase ... -> Reborn` or `-> Living` after the skip |
| Clean exit, no crash | Must | `LogExit: Exiting.` (or a closing log line), and no `Fatal error`, `Assertion failed`, `Unhandled Exception` or `appError` lines |
| No ensures | Should | No `Ensure condition failed` lines |
| Error lines | Should | Fewer than 50 `Error:` lines; the top 10 are listed for triage |
| Narrative complete | Should | No `IH_NARRATIVE missing` warnings |

## B. Eyes-on pass (computer use on the PC, about 15 minutes)

Run this after A passes, on the same build. Release full-screen control when done. Keep RAM under
80%.

| # | What to look at | Level |
|---|---|---|
| 1 | Title and menus readable; the "Apoth/TP" credit shows | Must |
| 2 | Wren Street has ground, houses and people; no default grey checker; no missing-texture pink | Must |
| 3 | The player moves and the camera follows; no falling through the ground | Must |
| 4 | The needs panel shows; a needs action visibly plays (anim or at least a move to the spot) | Should |
| 5 | The dare confirm shows the sim's chance before anything happens | Should |
| 6 | Speeds 1–4, pause (Space) and Autopilot (P) work | Should |
| 7 | Death, time-skip (years roll, headlines) and descent into the new life play without a black screen over 10 s | Must |
| 8 | The new life's HUD shows the new name and age; the old house or headstone is findable (Should) | Must / Should |
| 9 | Frame time looks playable (no multi-second hitches) at 1080p | Should |
| 10 | Quit returns to desktop with no crash reporter | Must |

## C. Where results go

- `logs\smoke.log`, `shots\smoke\`, and the checker output, copied to `/mnt/project-files/qa/smoke/<time>/`
- Each failure becomes a bug card (`Tools/QA/bug-template.md`) sent to the owning studio and cc'd to Ops:
  - Slice: game mode, maps, packaging glue, debug commands
  - UI: title, menus, HUD, wheel
  - Cinematics: death, time-skip and rebirth scenes
  - Sim: life, death and rebirth logic
  - Pipeline: package, launch
  - Lighting / World / Characters: black or grey scenes, missing assets
