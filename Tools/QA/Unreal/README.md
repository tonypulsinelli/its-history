# QA on the PC (Unreal)

*It's History* — a game by **Apoth/TP**. Tony's PC is the only Unreal machine
and its runner queue belongs to Slice: QA never starts a job there itself, it
asks Slice (through the coordinator) to run the steps below.

## 1. Automation tests (`ItsHistory.QA.*`)

Module `Game/Source/ItsHistoryQA/` (editor-only). Slice registers it once:

- `ItsHistory.uproject` → `Modules`: `{"Name": "ItsHistoryQA", "Type": "Editor", "LoadingPhase": "Default", "AdditionalDependencies": ["Engine", "ItsHistorySim"]}`
- `Source/ItsHistoryEditor.Target.cs` → add `"ItsHistoryQA"` to `ExtraModuleNames`.

Run (proposed runner step `qa_automation`):

```bat
"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" C:\ItsHistory\Game\ItsHistory.uproject ^
  -ExecCmds="Automation RunTests ItsHistory.QA; Quit" -unattended -nullrhi -nosplash -nop4 ^
  -log -ReportExportPath=<logs>\QA\automation
```

Copy `<logs>\QA\automation\index.json` and the log lines matching
`IH_QA_` to `logs\QA\`. What the tests prove:

| Test | Passes when |
|---|---|
| `ItsHistory.QA.Sim.HashStable` | two no-player towns hash the same; logs the hash to compare with Sim CI |
| `ItsHistory.QA.Sim.Playthrough.<policy>` (11) | no world invariant breaks, no soft-lock, and the MSVC hash equals `Tools/QA/Expected/runs-seed1.csv` (GCC = Clang) |
| `ItsHistory.QA.Sim.Probes` | every player-API probe passes. **Expected to fail today** on the known sim bugs (QA cards) until they are fixed |

## 2. Performance capture (proposed runner step `qa_perf`)

One capture per build, same town, same camera path, so numbers compare:

```bat
"%UE%\Engine\Binaries\Win64\UnrealEditor.exe" C:\ItsHistory\Game\ItsHistory.uproject -game ^
  -ihseed=1 -ihshots -windowed -ResX=2560 -ResY=1440 -nosplash -csvGpuStats ^
  -ExecCmds="r.VSync 0, t.MaxFPS 0, sg.ViewDistanceQuality 3, CsvProfile Frames=3600"
```

`-ihshots` drives the shot director's fixed camera path (street, close-up,
night, time-skip, rebirth), so the capture covers Lumen at day and night and
the time-skip. Close the game after the profile is written
(`Saved\Profiling\CSV\*.csv`) or after 5 minutes, whichever is first. Also
record `memreport -full` once at the end (`Saved\Profiling\MemReports`).

Then, on any machine:

```sh
python3 Tools/QA/Unreal/perf_report.py <capture.csv> > perf.md   # exits 1 if over budget
```

Budgets are in `budgets.json` (QA proposal: 60 fps at 1440p with Lumen,
Nanite and Virtual Shadow Maps; revised at each gate). The sim-step row needs
a `CSV_SCOPED_TIMING_STAT(GameThread, IHSimStep)` around the subsystem's
`stepDay()` call (Slice card).

## 3. Functional checks still to build (after the module lands)

- Play-in-editor smoke: start a run at seed 1, `ih.weeks 520`, `ih.die`, wait
  for `Reborn`; fail on any `Error` log, a hang longer than `TimeSkipSeconds`
  + 10 s, or `GetPhase()` stuck.
- Rebirth-choice smoke: a run where omens are met, `ChooseBirth(-1)` with no UI
  bound must not hang (the fate fallback).
- Long soak: 2 hours at Ultra speed, memory sampled every minute; fail on
  growth above 5% per hour once the town population is stable.
