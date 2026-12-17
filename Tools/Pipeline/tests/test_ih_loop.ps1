# Tests for Tools/Pipeline/Runner/ih_loop.ps1 (It's History, a game by Apoth/TP). Owner: Pipeline (PIP-03).
# Runs under pwsh on Linux (ctest) with sh scripts standing in for the .bat steps; no Pester needed.
#   pwsh -NoProfile -File Tools/Pipeline/tests/test_ih_loop.ps1
$ErrorActionPreference = 'Stop'
$script:fails = 0
function Check($cond, $what) { if ($cond) { Write-Host "ok   $what" } else { Write-Host "FAIL $what"; $script:fails++ } }

$root = Join-Path ([System.IO.Path]::GetTempPath()) ("ihloop-" + [guid]::NewGuid())
$toolsDir = Join-Path $root 'tools'
$logsDir = Join-Path $root 'logs'
New-Item -ItemType Directory -Force -Path $toolsDir, $logsDir | Out-Null
$loop = Join-Path $PSScriptRoot '..' 'Runner' 'ih_loop.ps1'
. $loop -Tools $toolsDir -Library

# Test doubles: steps are sh scripts; the editor check is a flag.
$script:editorOpen = $false
function Test-EditorOpen { return $script:editorOpen }
function Start-StepProcess($bat) { return Start-Process -FilePath '/bin/sh' -ArgumentList $bat -WorkingDirectory $toolsDir -PassThru }
function Stop-StepTree($p) { & pkill -KILL -P $p.Id 2>$null; Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }

function Step($name, $body) { Set-Content -Path (Join-Path $toolsDir "$name.bat") -Value "#!/bin/sh`n$body`n" }
function Res($name) { $f = Join-Path $logsDir "$name.result.txt"; if (Test-Path $f) { (Get-Content $f -TotalCount 1) } else { '' } }
function Ran($name) { return [bool](Select-String -Path (Join-Path $logsDir 'runner.txt') -Pattern "\[loop\] run $name$" -Quiet) }
function Job($file, $lines) { Set-Content -Path (Join-Path $logsDir 'queue' $file) -Value $lines }
New-Item -ItemType Directory -Force -Path (Join-Path $logsDir 'queue') | Out-Null
$L = $logsDir

Step 'ok'      "echo exit=0 > '$L/ok.result.txt'"
Step 'okb'     "echo exit=0 > '$L/okb.result.txt'; echo okb >> '$L/order.txt'"
Step 'okc'     "echo exit=0 > '$L/okc.result.txt'; echo okc >> '$L/order.txt'"
Step 'oka'     "echo exit=0 > '$L/oka.result.txt'; echo oka >> '$L/order.txt'"
Step 'soft'    "echo 'exit=1 compile errors' > '$L/soft.result.txt'"   # fails by result file, process exits 0
Step 'hard'    "exit 3"                                                # fails by exit code, writes nothing
Step 'after'   "echo exit=0 > '$L/after.result.txt'"
Step 'build_x' "echo exit=0 > '$L/build_x.result.txt'"
Step 'slow'    "sleep 30; echo exit=0 > '$L/slow.result.txt'"
Set-Content -Path (Join-Path $toolsDir 'caps.txt') -Value "# minutes`nslow=0"

# 1. v1 request file: one step, same log lines, history entry.
Set-Content (Join-Path $L 'build-request.txt') 'ok'
Check ((Invoke-Pass) -eq 'ran') 'request file is handled'
Check (-not (Test-Path (Join-Path $L 'build-request.txt'))) 'request file is consumed'
Check ((Ran 'ok') -and (Select-String -Path (Join-Path $L 'runner.txt') -Pattern 'done ok exit=0' -Quiet)) 'v1 run/done lines'
Check ((Invoke-Pass) -eq 'idle') 'idle when nothing is pending'

# 2. Queue order: lowest prio first, then oldest; the request file jumps the queue.
Job '3-20261216090000-qa-late.txt' 'okc'
Job '1-20261216120000-slice-b.txt' 'okb'
Job '1-20261216100000-slice-a.txt' 'oka'
Set-Content (Join-Path $L 'build-request.txt') 'ok'
1..4 | ForEach-Object { $null = Invoke-Pass }
Check (((Get-Content (Join-Path $L 'order.txt')) -join ',') -eq 'oka,okb,okc') 'prio then age order'
Check ((Get-ChildItem (Join-Path $L 'queue' 'done')).Count -eq 3) 'finished jobs move to done/'
Check ((Get-Content (Join-Path $L 'queue' 'done' '1-20261216100000-slice-a.txt')) -contains '# oka exit=0') 'done file records results'

# 3. A job stops at the first failing step (result-file failure and exit-code failure).
Job '2-20261216130000-ui-soft.txt' @('ok', 'soft', 'after')
$null = Invoke-Pass
Check (-not (Ran 'after')) 'stops after a step whose result file says exit=1'
Check ($script:History[0].exit -eq 1 -and $script:History[0].failed_step -eq 'soft') 'history names the failed step'
Job '2-20261216130100-ui-hard.txt' @('hard', 'after')
$null = Invoke-Pass
Check (-not (Ran 'after') -and $script:History[0].exit -eq 3) 'stops after a non-zero process exit'

# 4. build* with an ItsHistory editor open: exit=90 at once, nothing else runs.
$script:editorOpen = $true
Job '1-20261216140000-slice-build.txt' @('build_x', 'after')
$null = Invoke-Pass
Check ((Res 'build_x') -eq 'exit=90 editor open') 'build* refuses with exit=90 when the editor is open'
Check (-not (Ran 'build_x') -or (Select-String -Path (Join-Path $L 'runner.txt') -Pattern 'done build_x exit=90' -Quiet)) 'runner.txt says exit=90'
Check (-not (Ran 'after')) 'job stops after exit=90'
Set-Content (Join-Path $L 'build-request.txt') 'ok'
$null = Invoke-Pass
Check ($script:History[0].exit -eq 0) 'non-build steps still run with the editor open'
$script:editorOpen = $false

# 5. Time cap: exit=124 in runner.txt and the result file; the process is gone.
$t = Get-Date
Job '4-20261216150000-qa-slow.txt' 'slow'
$null = Invoke-Pass
Check ((Res 'slow') -like 'exit=124*') 'capped step result file says exit=124'
Check ((Select-String -Path (Join-Path $L 'runner.txt') -Pattern 'done slow exit=124' -Quiet)) 'runner.txt says exit=124'
Check (((Get-Date) - $t).TotalSeconds -lt 20) 'cap stops the step early'

# 6. Bad input is rejected, never run.
Job '9-20261216160000-x-badprio.txt' 'ok'
Job '2-20261216160000-x-badstep.txt' @('ok', 'rm -rf C:\')
Job '2-20261216160100-x-stop.txt' 'stop_loop'
Job '2-20261216160200-x-missing.txt' 'no_such_step'
1..4 | ForEach-Object { $null = Invoke-Pass }
Check ((Get-ChildItem (Join-Path $L 'queue' 'rejected')).Count -eq 3) 'bad prio, bad step and stop_loop jobs are rejected'
Check ($script:History[0].exit -eq 127) 'a missing step fails its job with 127'

# 7. Status file: valid JSON, no BOM, no temp file, history newest first and capped at 20.
1..25 | ForEach-Object { Set-Content (Join-Path $L 'build-request.txt') 'ok'; $null = Invoke-Pass }
$bytes = [System.IO.File]::ReadAllBytes((Join-Path $L 'runner-status.json'))
Check ($bytes[0] -eq [byte][char]'{') 'status file has no BOM'
$st = Get-Content (Join-Path $L 'runner-status.json') -Raw | ConvertFrom-Json
Check ($st.history.Count -eq 20 -and $null -eq $st.running) 'status: 20 history entries, nothing running'
Check (-not (Test-Path (Join-Path $L 'runner-status.json.tmp'))) 'no temp file left'

# 8. stop_loop still stops the loop.
Set-Content (Join-Path $L 'build-request.txt') 'stop_loop'
Check ((Invoke-Pass) -eq 'stop') 'stop_loop stops'

# 9. The real entry point with -Once drains the queue and exits.
Job '1-20261216170000-slice-once.txt' 'ok'
& pwsh -NoProfile -File $loop -Tools $toolsDir -Once
Check ((Get-ChildItem (Join-Path $L 'queue') -File).Count -eq 0) '-Once drains the queue and exits'

# 10. Memory guard (PIP-05). Doubles: scripted free RAM and Unreal processes; fast polling.
$script:WaitPollSec = 0.1
$script:memFree = 30.0
$script:memCalls = 0
$script:memPlan = $null          # when set: free GB per call, last value repeats
$script:unreal = @()
function Get-MemoryGB {
  $script:memCalls++
  $f = $script:memFree
  if ($script:memPlan) { $i = [Math]::Min($script:memCalls - 1, $script:memPlan.Count - 1); $f = $script:memPlan[$i] }
  return @{ free = $f; total = 32.0 }
}
function Get-UnrealProcesses { return $script:unreal }
Set-Content -Path (Join-Path $toolsDir 'caps.txt') -Value "slow=0`nwait_max_min=0.02"
Step 'heavy' "echo exit=0 > '$L/heavy.result.txt'"
Step 'loggrep' "echo exit=0 > '$L/loggrep.result.txt'"

$script:memFree = 3.0
Set-Content (Join-Path $L 'build-request.txt') 'heavy'; $null = Invoke-Pass
Check ((Res 'heavy') -like 'exit=91*RAM 91% used, starts under 70%*') 'heavy step gives up with exit=91 while RAM is over 70%'
Set-Content (Join-Path $L 'build-request.txt') 'loggrep'; $null = Invoke-Pass
Check ((Res 'loggrep') -eq 'exit=0') 'light steps still run while RAM is low'

$script:memFree = 30.0
$script:unreal = @('UnrealEditor')
Set-Content (Join-Path $L 'build-request.txt') 'heavy'; $null = Invoke-Pass
Check ((Res 'heavy') -like 'exit=91*Unreal already running: UnrealEditor*') 'never two Unreal processes at once'
$script:unreal = @()

$script:memCalls = 0
$script:memPlan = @(3.0, 3.0, 3.0, 30.0)
Set-Content -Path (Join-Path $toolsDir 'caps.txt') -Value "slow=5`nwait_max_min=1"
Set-Content (Join-Path $L 'build-request.txt') 'heavy'; $null = Invoke-Pass
Check ((Res 'heavy') -eq 'exit=0') 'heavy step starts once RAM frees up'
Check ((Select-String -Path (Join-Path $L 'runner.txt') -Pattern 'wait heavy \(RAM' -Quiet)) 'runner.txt notes the wait'

$script:memCalls = 0
$script:memPlan = @(30.0, 30.0, 4.0)   # fine at start, then 88% used while running
Set-Content -Path (Join-Path $toolsDir 'caps.txt') -Value "slow=5`nover_sec=1"
Remove-Item (Join-Path $toolsDir 'limits-shrink.txt') -ErrorAction SilentlyContinue
$t = Get-Date
Set-Content (Join-Path $L 'build-request.txt') 'slow'; $null = Invoke-Pass
Check ((Res 'slow') -like 'exit=92*RAM over 75%*') 'a step is stopped with exit=92 when RAM stays over 75%'
Check ((Get-Content (Join-Path $toolsDir 'limits-shrink.txt')).Trim() -eq '0.70') 'next runs size themselves 30% smaller'
Check (((Get-Date) - $t).TotalSeconds -lt 15) 'critical stop is quick'
$script:memPlan = $null
$script:memFree = 30.0

$proj = Join-Path $root 'Game'
New-Item -ItemType Directory -Force -Path $proj | Out-Null
$ProjDir = $proj
# 32 GB, 8 GB used: room under 75% = 24 - 8 = 16 GB -> 6 build actions, 10 shader workers (before core caps).
Remove-Item (Join-Path $toolsDir 'limits-shrink.txt') -ErrorAction SilentlyContinue
$script:memFree = 24.0
$cores = [Environment]::ProcessorCount
Write-UnrealLimits
$xml = Join-Path $proj 'Saved' 'UnrealBuildTool' 'BuildConfiguration.xml'
$wantActions = [Math]::Max(1, [Math]::Min($cores, 6))
$wantWorkers = [Math]::Max(1, [Math]::Min([Math]::Max(1, $cores - 2), 10))
Check ((Select-String -Path $xml -Pattern "<MaxParallelActions>$wantActions</MaxParallelActions>" -Quiet)) "build actions fill the room under 75% ($wantActions)"
Check ((Select-String -Path (Join-Path $toolsDir '_limits.bat') -Pattern ("NumUnusedShaderCompilingThreads=" + ($cores - $wantWorkers) + '"') -Quiet)) "shader workers fill the room ($wantWorkers)"
$script:memFree = 30.0
Set-Content -Path (Join-Path $toolsDir 'caps.txt') -Value "max_shader_workers=4"
Write-UnrealLimits
Check ((Test-Path $xml) -and (Select-String -Path $xml -Pattern '<MaxParallelActions>\d+</MaxParallelActions>' -Quiet)) 'UBT BuildConfiguration.xml written'
$cores = [Environment]::ProcessorCount
$want = [Math]::Max(0, $cores - 4)
Check ((Select-String -Path (Join-Path $toolsDir '_limits.bat') -Pattern "NumUnusedShaderCompilingThreads=$want`"" -Quiet)) 'shader worker cap in _limits.bat'
Set-Content -Path $xml -Value '<Configuration>hand made</Configuration>'
Write-UnrealLimits
Check ((Get-Content $xml -Raw) -like '*hand made*') 'a hand-made BuildConfiguration.xml is left alone'

# 11. v3 parallel jobs (PIP-06). shared steps overlap; studios, exclusive steps and RAM projection gate them.
$script:memPlan = $null
$script:memFree = 30.0
$script:unreal = @()
Set-Content -Path (Join-Path $toolsDir 'caps.txt') -Value "max_used_pct=80`nstart_margin_pct=5`nover_sec=1`nramp_sec=60"
Set-Content -Path (Join-Path $toolsDir 'steps.txt') -Value "# step classes`npar=shared,10`nparslow=shared,10`nperjob=shared,5"
# Each run of 'par' records start/end times per job; it writes its verdict to %IH_RESULT%.
Step 'par' "echo start `$(date +%s.%N) >> '$L/ts-'`$IH_JOB; sleep 2; echo end `$(date +%s.%N) >> '$L/ts-'`$IH_JOB; echo exit=0 > `"`$IH_RESULT`""
Step 'parslow' "sleep 8; echo exit=0 > `"`$IH_RESULT`""
Step 'perjob' "echo 'exit=5 per-job verdict' > `"`$IH_RESULT`""
Step 'excl' "echo start `$(date +%s.%N) >> '$L/ts-excl'; echo exit=0 > '$L/excl.result.txt'"
function TS($job, $what) { $f = Join-Path $L ("ts-" + $job); [double](((Get-Content $f) | Where-Object { $_ -like "$what *" } | Select-Object -First 1) -split ' ')[1] }

Job '3-20261216180000-ui-p.txt' 'par'
Job '3-20261216180001-chr-p.txt' 'par'
Job '3-20261216180002-ui-q.txt' 'par'
$null = Invoke-Pass
$a = '3-20261216180000-ui-p'; $b = '3-20261216180001-chr-p'; $c = '3-20261216180002-ui-q'
Check ((TS $b 'start') -lt (TS $a 'end')) 'shared steps of two studios overlap'
Check ((TS $c 'start') -ge (TS $a 'end')) 'one job per studio at a time'

Job '2-20261216180100-qa-p.txt' 'par'
Job '2-20261216180101-slice-x.txt' 'excl'
$null = Invoke-Pass
Check ((TS 'excl' 'start') -ge (TS '2-20261216180100-qa-p' 'end')) 'an exclusive step waits for running jobs to finish'

# RAM projection: 60% used; each 'par' adds 10 points while ramping; ceiling 80 -> two start, the third waits.
$script:memFree = 12.8
Job '3-20261216180200-aa-p.txt' 'par'
Job '3-20261216180201-bb-p.txt' 'par'
Job '3-20261216180202-cc-p.txt' 'par'
$null = Invoke-Pass
Check ((TS '3-20261216180201-bb-p' 'start') -lt (TS '3-20261216180200-aa-p' 'end')) 'second job starts while projected RAM fits'
Check ((TS '3-20261216180202-cc-p' 'start') -ge (TS '3-20261216180200-aa-p' 'end')) 'third job waits: projected RAM over 80%'
Check ((Select-String -Path (Join-Path $L 'runner.txt') -Pattern 'wait job 3-20261216180202-cc-p.txt \(projected RAM' -Quiet)) 'runner.txt says why it waits'
$script:memFree = 30.0

# Over 80% for over_sec: only the newest step is stopped; its job is requeued once.
Remove-Item (Join-Path $toolsDir 'limits-shrink.txt') -ErrorAction SilentlyContinue
Job '3-20261216180300-dd-slow.txt' 'parslow'
Start-Sleep -Milliseconds 1100
Job '3-20261216180301-ee-slow.txt' 'parslow'
$script:memCalls = 0
$script:memPlan = @(30.0, 30.0, 30.0, 30.0, 30.0, 30.0, 4.0)
$script:ticks = 0
$t = Get-Date
while ((Get-Date) - $t -lt [TimeSpan]::FromSeconds(20)) {
  $null = Invoke-Tick
  if ((Test-Path (Join-Path $L 'queue' 'done' '3-20261216180301-ee-slow.txt')) -or (Test-Path (Join-Path $L 'queue' 'done' '3-20261216180300-dd-slow.txt'))) { break }
  Start-Sleep -Milliseconds 200
}
$first = $script:Running | ForEach-Object { $_.id }
Check (($first -contains '3-20261216180300-dd-slow') -and -not ($first -contains '3-20261216180301-ee-slow')) 'over the ceiling, only the newest job is stopped'
Check ((Get-Content (Join-Path $L 'jobs' '3-20261216180301-ee-slow' 'parslow.result.txt')) -like 'exit=92*requeued*') 'stopped job result says exit=92 and requeued'
Check ((Test-Path (Join-Path $L 'queue' '3-20261216180301-ee-slow.txt')) -and ((Get-Content (Join-Path $L 'queue' '3-20261216180301-ee-slow.txt')) -contains '# requeued after RAM stop')) 'stopped job is back in the queue'
$script:memPlan = $null; $script:memFree = 30.0
$null = Invoke-Pass   # the older job finishes; the requeued one runs again and finishes
Check ($script:History[0].exit -eq 0 -and $script:History[0].job -eq '3-20261216180301-ee-slow.txt') 'the requeued job runs again and passes'

# Per-job result files: a shared step's %IH_RESULT% verdict counts.
Job '3-20261216180400-ff-r.txt' 'perjob'
$null = Invoke-Pass
Check ($script:History[0].exit -eq 5 -and (Test-Path (Join-Path $L 'jobs' '3-20261216180400-ff-r' 'perjob.result.txt'))) 'per-job result file decides the exit'
Check ((Get-RunningStatus).Count -eq 0) 'nothing left running'
Set-Content -Path (Join-Path $toolsDir 'steps.txt') -Value "sync=shared,5`nunpack_d9=light`nbuild_x=shared,10`npackage=shared,10`njob_shots=shared,10"
Check ((@('sync', 'unpack_d9', 'build_x', 'package') | ForEach-Object { (Get-StepClass $_).class }) -join ',' -eq 'exclusive,exclusive,exclusive,exclusive') 'tree-changing steps stay exclusive whatever steps.txt says'
Check ((Get-StepClass 'job_shots').class -eq 'shared' -and (Get-StepClass 'job_shots').est -eq 10) 'steps.txt makes a step shared with its peak'

# 12. A running job's file is renamed .running; a restarted loop quarantines it instead of re-running it.
Set-Content -Path (Join-Path $toolsDir 'steps.txt') -Value ""
Step 'mark' "ls '$L/queue' > '$L/mark-ls.txt'; echo exit=0 > '$L/mark.result.txt'"
Job '1-20261216190000-slice-mark.txt' 'mark'
$null = Invoke-Pass
Check ((Get-Content (Join-Path $L 'mark-ls.txt')) -contains '1-20261216190000-slice-mark.txt.running') 'a started job file is renamed .running'
Check (Test-Path (Join-Path $L 'queue' 'done' '1-20261216190000-slice-mark.txt')) 'it lands in done\ under its own name'
Set-Content -Path (Join-Path $L 'queue' '1-20261216190100-slice-upgrade.txt.running') -Value 'upgrade_loop'
Move-Interrupted
Check ((Test-Path (Join-Path $L 'queue' 'interrupted' '1-20261216190100-slice-upgrade.txt')) -and -not (Test-Path (Join-Path $L 'queue' '1-20261216190100-slice-upgrade.txt.running'))) 'leftover .running jobs are quarantined, not re-run'

# 13. Daily jobs (v3.3): schedule.txt queues a job once per day inside its window; -Once never fires.
Check (-not $script:ScheduleOn) '-Library/-Once loops do not fire the schedule by themselves'
Set-Content -Path (Join-Path $toolsDir 'schedule.txt') -Value @('# nightly', '03:30-06:00 5 pipeline-nightly ok,after', '23:00-02:00 4 qa-late okc', 'bogus line', '04:00 3 bad-steps ok,stop_loop')
function QCount($pat) { @(Get-ChildItem (Join-Path $L 'queue') -File -Filter $pat).Count }
$d = Get-Date '2026-12-17'
Check (-not (Invoke-Schedule $d.AddHours(3))) 'before the window: nothing'
Check ((QCount '*pipeline-nightly.txt') -eq 0) 'no job before 03:30'
Check (Invoke-Schedule $d.AddHours(3).AddMinutes(45)) 'inside the window: queued'
$nj = Get-ChildItem (Join-Path $L 'queue') -File -Filter '5-20261217034500-pipeline-nightly.txt'
Check ($nj -and ((Get-Content $nj.FullName) -join ',') -eq '# scheduled 2026-12-17 (03:30-06:00 5 pipeline-nightly ok,after),ok,after') 'job file has the steps one per line'
Check (-not (Invoke-Schedule $d.AddHours(4))) 'same day again: not queued twice'
Check ((Get-Content (Join-Path $toolsDir 'schedule-state.txt')) -contains 'pipeline-nightly=2026-12-17') 'state remembers the day'
Check (-not (Invoke-Schedule $d.AddHours(7))) 'after the window: nothing'
Check (Invoke-Schedule $d.AddDays(1).AddHours(1)) 'a window crossing midnight fires after midnight'
Check ((Get-Content (Join-Path $toolsDir 'schedule-state.txt')) -contains 'qa-late=2026-12-17') 'that run counts for the day the window started'
Check (-not (Invoke-Schedule $d.AddDays(1).AddHours(1).AddMinutes(30))) 'and only once'
Check ((Select-String -Path (Join-Path $L 'runner.txt') -Pattern "schedule: bad line 'bogus line'" -Quiet) -and (Select-String -Path (Join-Path $L 'runner.txt') -Pattern 'schedule: bad steps' -Quiet)) 'bad lines and stop_loop are refused'
Check ((QCount '*bad-steps.txt') -eq 0) 'refused lines queue nothing'
$null = Invoke-Pass
Check ((@($script:History | Where-Object { $_.job -eq '5-20261217034500-pipeline-nightly.txt' })[0]).exit -eq 0) 'the scheduled job runs like any queued job'
Remove-Item (Join-Path $toolsDir 'schedule.txt')

Remove-Item -Recurse -Force $root
if ($script:fails) { Write-Host "$script:fails FAILED"; exit 1 }
Write-Host 'ih_loop tests OK'
exit 0
