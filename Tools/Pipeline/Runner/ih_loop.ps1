# It's History build runner loop, v3 (a game by Apoth/TP). Owner: Pipeline (PIP-03/05/06), installed by Slice.
#
# Inputs (both in logs\):
#   build-request.txt  ONE step name, exactly as in v1. It runs before anything queued. stop_loop stops the loop.
#   queue\<prio>-<yyyyMMddHHmmss>-<studio>-<slug>.txt
#                      a job: step names, one per line, run in order. The job stops at the first step
#                      that fails. Lowest prio (1..5, STUDIOS.md queue order) first, then the oldest.
#                      Plain step names only; step inputs stay in their own files (script.txt, views.txt...).
# Outputs:
#   runner.txt         "HH:mm:ss [loop] run X" / "done X exit=N" lines, as in v1 (plus job lines).
#   <step>.result.txt  written by each step, as in v1. The loop writes it only for exit=90 / exit=124.
#   runner-status.json running job and step, the queue and the last 20 jobs; written atomically.
#   queue\done\        finished job files, each with its result lines added (last 50 kept).
#   queue\rejected\    job files with a bad name or a bad step name.
# Safety: names are [A-Za-z0-9_-] only, only .bat files in this tools folder run, each step has a
# time cap (tools\caps.txt "step=minutes", default 180) and a capped step's process tree is killed
# (exit=124). A build* step fails at once with exit=90 if an ItsHistory editor is open.
# Memory guard (PIP-05). Tony, 16 Dec: keep the PC under about 75% RAM, but use that whole budget.
#   - a step that isn't light (see Get-LightSteps) waits to start while RAM use is over max_used_pct minus
#     start_margin_pct (75 - 5 = 70%), or while any other Unreal process (editor, commandlet, shader workers,
#     UBT, packaged game) runs: never two at once. After wait_max_min (120) it fails with exit=91.
#   - before each heavy step it sizes UBT actions and shader workers to fill the room left under 75%
#     (per_action_gb 2.5, per_shader_worker_gb 1.5) and writes them to <project>\Saved\UnrealBuildTool\
#     BuildConfiguration.xml and tools\_limits.bat (IH_UE_LIMITS for Unreal command lines).
#   - while a step runs, RAM over max_used_pct for over_sec (60) stops its process tree: exit=92. The next
#     runs then size themselves 30% smaller (tools\limits-shrink.txt), growing back 10% per clean heavy step.
#   All settings are numbers in tools\caps.txt ("key=value").
# Parallel jobs (v3, PIP-06): see the scheduler block below and Tools/Pipeline/README.md.
# Daily jobs (v3.3, PIP-12): tools\schedule.txt lines "HH:mm[-HH:mm] <prio> <studio>-<slug> step[,step...]"
#   drop that job into the queue once per day, at or after the start time and before the end (default
#   start + 3 h; a window may cross midnight). Last fire dates live in tools\schedule-state.txt. -Once and -Library never fire.
# Exit codes: a step fails if its process exits non-zero OR the first line of the result file it wrote
# during this run reads exit=N with N not 0 (most steps report through that file).
param(
  [string]$Tools = $PSScriptRoot,
  [string]$ProjDir = 'C:\ItsHistory\Game',
  [switch]$Once,      # handle everything pending, then exit (dry runs and tests)
  [switch]$Library    # only define the functions (tests dot-source the script with this)
)
$ErrorActionPreference = 'Continue'
$script:Out   = Split-Path -Parent $Tools
$script:Logs  = Join-Path $script:Out 'logs'
$script:Queue = Join-Path $script:Logs 'queue'
$script:Req   = Join-Path $script:Logs 'build-request.txt'
$script:RunLog = Join-Path $script:Logs 'runner.txt'
$script:Status = Join-Path $script:Logs 'runner-status.json'
$script:DefaultCapMin = 180
$script:History = @()
$script:OverSince = $null
$script:WaitPollSec = 15
$script:ScheduleOn = -not ($Once -or $Library)
$script:ScheduleCheck = [datetime]::MinValue

function Log($m) { Add-Content -Path $script:RunLog -Value ("{0} [loop] {1}" -f (Get-Date -Format 'HH:mm:ss'), $m) }

function Test-StepName($n) { return ($n -match '^[A-Za-z0-9_-]{1,64}$') }

# A number from tools\caps.txt ("key=number"), or $default.
function Get-Setting($key, $default) {
  $f = Join-Path $Tools 'caps.txt'
  if (Test-Path $f) {
    foreach ($l in Get-Content $f) {
      if ($l -match '^\s*([A-Za-z0-9_-]+)\s*=\s*(\d+(\.\d+)?)\s*$' -and $Matches[1] -eq $key) {
        return [double]::Parse($Matches[2], [Globalization.CultureInfo]::InvariantCulture)
      }
    }
  }
  return $default
}

function Get-Cap($name) { return Get-Setting $name $script:DefaultCapMin }

# Steps that start no Unreal process and use little memory: they skip the memory guard.
function Get-LightSteps {
  return @('loggrep', 'close_editor', 'enginefile', 'listdl', 'findfab', 'wait_no_editor', 'whyreboot')
}

# Overridable in tests. Physical memory in GB: @{ free = ...; total = ... }, or $null if unknown.
function Get-MemoryGB {
  try {
    $os = Get-CimInstance Win32_OperatingSystem -ErrorAction Stop
    return @{ free = $os.FreePhysicalMemory / 1MB; total = $os.TotalVisibleMemorySize / 1MB }
  } catch { return $null }
}

# Overridable in tests. Names of running Unreal processes (empty when none).
function Get-UnrealProcesses {
  $names = 'UnrealEditor', 'UnrealEditor-Cmd', 'ShaderCompileWorker', 'UnrealBuildTool', 'UnrealPak', 'AutomationTool'
  $p = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $names -contains $_.ProcessName -or $_.ProcessName -like 'ItsHistory*' })
  return @($p | ForEach-Object { $_.ProcessName } | Sort-Object -Unique)
}

function Get-UsedPct($m) { return 100.0 * (1 - $m.free / $m.total) }

# Why a heavy step can't start now, or $null when it can.
function Get-BlockReason {
  $u = @(Get-UnrealProcesses)
  if ($u.Count -gt 0) { return 'Unreal already running: ' + ($u -join ', ') }
  $m = Get-MemoryGB
  if ($m) {
    $start = (Get-Setting 'max_used_pct' 75) - (Get-Setting 'start_margin_pct' 5)
    $used = Get-UsedPct $m
    if ($used -gt $start) { return ('RAM {0:N0}% used, starts under {1}%' -f $used, $start) }
  }
  return $null
}

function Get-Shrink {
  $f = Join-Path $Tools 'limits-shrink.txt'
  if (Test-Path $f) { $v = 0.0; if ([double]::TryParse((Get-Content $f -Raw).Trim(), [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$v)) { return [Math]::Min(1.0, [Math]::Max(0.3, $v)) } }
  return 1.0
}
function Set-Shrink($v) {
  $v = [Math]::Min(1.0, [Math]::Max(0.3, $v))
  Set-Content -Path (Join-Path $Tools 'limits-shrink.txt') -Value $v.ToString('0.00', [Globalization.CultureInfo]::InvariantCulture)
}

# Sizes UBT actions and shader workers to fill the RAM left under max_used_pct, right before a heavy step.
# UBT reads the project's Saved\UnrealBuildTool\BuildConfiguration.xml itself; Unreal command lines add
# %IH_UE_LIMITS% from tools\_limits.bat. A BuildConfiguration.xml written by hand (no ih-pipeline marker) is left alone.
function Write-UnrealLimits {
  $m = Get-MemoryGB
  if (-not $m) { return }
  $cores = [Environment]::ProcessorCount
  $room = [Math]::Max(0, (Get-Setting 'max_used_pct' 75) / 100.0 * $m.total - ($m.total - $m.free)) * (Get-Shrink)
  $actions = [int](Get-Setting 'max_build_actions' ([Math]::Max(1, [Math]::Min($cores, [Math]::Floor($room / (Get-Setting 'per_action_gb' 2.5))))))
  $workers = [int](Get-Setting 'max_shader_workers' ([Math]::Max(1, [Math]::Min([Math]::Max(1, $cores - 2), [Math]::Floor($room / (Get-Setting 'per_shader_worker_gb' 1.5))))))
  $unused = [Math]::Max(0, $cores - $workers)
  $mine = $false
  if (Test-Path $ProjDir) {
    $dir = Join-Path $ProjDir 'Saved\UnrealBuildTool'
    $xml = Join-Path $dir 'BuildConfiguration.xml'
    $mine = (-not (Test-Path $xml)) -or (Select-String -Path $xml -Pattern 'ih-pipeline' -SimpleMatch -Quiet)
  }
  if ($mine) {
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $body = @(
      '<?xml version="1.0" encoding="utf-8" ?>',
      '<!-- ih-pipeline: written by the It''s History runner loop (PIP-05) before each heavy step; tune tools\caps.txt, not this file -->',
      '<Configuration xmlns="https://www.unrealengine.com/BuildConfiguration">',
      '  <BuildConfiguration>',
      "    <MaxParallelActions>$actions</MaxParallelActions>",
      '  </BuildConfiguration>',
      '  <ParallelExecutor>',
      ('    <MemoryPerActionBytes>' + [int64]((Get-Setting 'per_action_gb' 2.5) * 1GB) + '</MemoryPerActionBytes>'),
      '  </ParallelExecutor>',
      '</Configuration>')
    Set-Content -Path $xml -Value $body -Encoding UTF8
  }
  $lim = '-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=' + $unused
  Set-Content -Path (Join-Path $Tools '_limits.bat') -Value @(
    '@echo off',
    'rem written by ih_loop.ps1 (PIP-05) before each heavy step: shader workers sized to the RAM left under the cap.',
    ('set "IH_UE_LIMITS=' + $lim + '"'))
  Log ("limits: {0:N1} GB room under the cap, build actions {1}, shader workers {2} ({3} cores)" -f $room, $actions, $workers, $cores)
}

# Overridable in tests. True when an Unreal editor has ItsHistory.uproject open.
function Test-EditorOpen {
  try {
    $p = Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" -ErrorAction Stop |
      Where-Object { $_.CommandLine -match 'ItsHistory\.uproject' }
    return [bool]$p
  } catch { return $false }
}

# Starts a step's .bat and returns the process (not waited on). Off Windows (the Linux tests and
# dry runs in pwsh) the .bat files are sh scripts. $IsLinux does not exist in Windows PowerShell 5.1.
function Start-StepProcess($bat) {
  if ($IsLinux -or $IsMacOS) { return Start-Process -FilePath '/bin/sh' -ArgumentList $bat -WorkingDirectory $Tools -PassThru }
  return Start-Process -FilePath 'cmd.exe' -ArgumentList '/c', ('"' + $bat + '"') -WorkingDirectory $Tools `
    -WindowStyle Minimized -PassThru
}

# Overridable in tests. Kills a process and every child it started.
function Stop-StepTree($p) { & taskkill.exe /T /F /PID $p.Id | Out-Null }

function Write-Status($running) {
  $q = @(Get-QueueFiles | ForEach-Object { $_.Name })
  $obj = [ordered]@{
    updated = (Get-Date).ToString('s'); loop_pid = $PID
    running = $running; queue = $q; history = @($script:History)
  }
  $tmp = $script:Status + '.tmp'
  # No BOM, so Python and other readers parse it as plain JSON.
  [System.IO.File]::WriteAllText($tmp, ($obj | ConvertTo-Json -Depth 6), (New-Object System.Text.UTF8Encoding $false))
  if (Test-Path $script:Status) { [System.IO.File]::Replace($tmp, $script:Status, [NullString]::Value) }
  else { [System.IO.File]::Move($tmp, $script:Status) }
}

function Read-History {
  if (Test-Path $script:Status) {
    try { $script:History = @((Get-Content $script:Status -Raw | ConvertFrom-Json).history) } catch { $script:History = @() }
  }
}

function Get-QueueFiles {
  if (-not (Test-Path $script:Queue)) { return @() }
  return @(Get-ChildItem -Path $script:Queue -File -Filter '*.txt' | Sort-Object Name)
}

function Move-Bounded($file, $dir, $keep, $asName = $null) {
  New-Item -ItemType Directory -Force -Path $dir | Out-Null
  if (-not $asName) { $asName = $file.Name }
  Move-Item -Force $file.FullName (Join-Path $dir $asName)
  $old = @(Get-ChildItem $dir -File | Sort-Object LastWriteTime -Descending | Select-Object -Skip $keep)
  foreach ($o in $old) { Remove-Item $o.FullName -Force }
}

# ---------------------------------------------------------------------------------------------
# v3 scheduler (PIP-06): several jobs at once under the RAM ceiling.
# A step's class comes from tools\steps.txt ("name=shared,30", "name=exclusive", "name=light"):
#   light      starts no Unreal process; never gated (loggrep, sync of logs, close_editor...).
#   exclusive  runs alone: nothing else of ours runs beside it, and it waits for foreign Unreal
#              processes to end. Every step not listed is exclusive, so v2 behaviour is the default.
#              build*, sync*, unpack* and package* are always exclusive: they change the one shared tree
#              in C:\ItsHistory or relink DLLs a running editor or game holds.
#   shared     may overlap other shared steps. The number is its expected RAM peak in percentage
#              points (MetaHuman editor ~30, -game shots ~10). Only list a step as shared once it
#              reads its inputs per job (%IH_JOB%) and writes its result to %IH_RESULT%.
# Jobs: one per studio at a time (the studio is the 3rd part of the job name), at most max_jobs (3).
# A step starts only if RAM use + the peaks of steps started in the last ramp_sec (180) + its own peak
# stays under max_used_pct, and RAM use itself is under max_used_pct - start_margin_pct.
# Over max_used_pct for over_sec: the NEWEST running step is stopped (exit=92). If other jobs were running,
# its job goes back in the queue once from that step ("# requeued"); limits shrink 30% either way.
# Each step gets IH_JOB (job name without .txt) and IH_RESULT (logs\jobs\<job>\<step>.result.txt).
# ---------------------------------------------------------------------------------------------
$script:Running = @()       # jobs with a step running: hashtables (see New-JobState)
$script:Waiting = @{}       # job file name -> time it first waited
$script:Stopping = $false

function Get-StepClass($name) {
  if ((Get-LightSteps) -contains $name) { return @{ class = 'light'; est = 0 } }
  $f = Join-Path $Tools 'steps.txt'
  # Steps that change the shared tree in C:\ItsHistory or relink its DLLs always run alone.
  $treeStep = ($name -like 'build*') -or ($name -like 'sync*') -or ($name -like 'unpack*') -or ($name -like 'package*')
  if ((-not $treeStep) -and (Test-Path $f)) {
    foreach ($l in Get-Content $f) {
      if ($l -match '^\s*([A-Za-z0-9_-]+)\s*=\s*(shared|exclusive|light)\s*(,\s*(\d+))?\s*$' -and $Matches[1] -eq $name) {
        $est = 20; if ($Matches[4]) { $est = [int]$Matches[4] }
        if ($Matches[2] -eq 'light') { $est = 0 }
        return @{ class = $Matches[2]; est = $est }
      }
    }
  }
  return @{ class = 'exclusive'; est = 0 }
}

function Get-JobStudio($jobName) {
  $parts = $jobName -split '-'
  if ($parts.Count -ge 3) { return $parts[2] }
  return $jobName
}

function Get-ResultPath($job, $step) { return Join-Path (Join-Path (Join-Path $script:Logs 'jobs') $job) ($step + '.result.txt') }

function Set-StepResult($js, $text) {
  # The loop's own verdicts (90/91/92/124/126) go to both the per-job and the v1 result file.
  $r = Get-ResultPath $js.id $js.steps[$js.idx]
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $r) | Out-Null
  Set-Content $r $text
  Set-Content (Join-Path $script:Logs ($js.steps[$js.idx] + '.result.txt')) $text
}

function New-JobState($file, $steps, $isRequest) {
  $id = [IO.Path]::GetFileNameWithoutExtension($file)
  return @{ file = $file; id = $id; steps = $steps; idx = 0; proc = $null; started = $null; jobStart = (Get-Date)
    studio = (Get-JobStudio $id); request = $isRequest; results = @(); exit = 0; failed = $null; cls = $null
    waitSince = $null; overSince = $null; requeued = $false }
}

# Ramping RAM (percentage points) of our steps that started recently and may not have peaked yet.
function Get-RampPct {
  $ramp = Get-Setting 'ramp_sec' 180
  $sum = 0
  foreach ($j in $script:Running) {
    if ($j.proc -and $j.started -and ((Get-Date) - $j.started).TotalSeconds -lt $ramp) { $sum += $j.cls.est }
  }
  return $sum
}

# Why the next step of job $js can't start now, or $null. $cls from Get-StepClass.
function Get-AdmitBlock($js, $cls) {
  $others = @($script:Running | Where-Object { $_ -ne $js -and $_.proc })
  if ($cls.class -eq 'light') { return $null }
  if (@($others | Where-Object { $_.cls.class -eq 'exclusive' }).Count -gt 0) { return 'an exclusive step is running' }
  if ($cls.class -eq 'exclusive') {
    if ($others.Count -gt 0) { return 'exclusive step waits for running jobs to finish' }
    return Get-BlockReason
  }
  $m = Get-MemoryGB
  if ($m) {
    $max = Get-Setting 'max_used_pct' 75
    $used = Get-UsedPct $m
    $start = $max - (Get-Setting 'start_margin_pct' 5)
    if ($used -gt $start) { return ('RAM {0:N0}% used, starts under {1}%' -f $used, $start) }
    $proj = $used + (Get-RampPct) + $cls.est
    if ($proj -gt $max) { return ('projected RAM {0:N0}% (now {1:N0}% + starting {2} + this {3}) over {4}%' -f $proj, $used, (Get-RampPct), $cls.est, $max) }
  }
  return $null
}

function Start-JobStep($js) {
  $name = $js.steps[$js.idx]
  $bat = Join-Path $Tools ($name + '.bat')
  if (-not (Test-Path $bat -PathType Leaf)) { Log "no such step $name"; Complete-JobStep $js 127; return }
  if ($js.cls.class -eq 'exclusive' -and $name -like 'build*' -and (Test-EditorOpen)) {
    Log "run $name"; Set-StepResult $js 'exit=90 editor open'; Log "done $name exit=90"; Complete-JobStep $js 90; return
  }
  Log "run $name"
  if ($js.cls.class -ne 'light') { try { Write-UnrealLimits } catch { Log "limits failed: $_" } }
  $res = Get-ResultPath $js.id $name
  New-Item -ItemType Directory -Force -Path (Split-Path -Parent $res) | Out-Null
  if (Test-Path $res) { Remove-Item $res -Force }
  $env:IH_JOB = $js.id
  $env:IH_RESULT = $res
  $p = $null
  try { $p = Start-StepProcess $bat } catch { Log "start failed: $_" }
  if ($null -eq $p) { Set-StepResult $js 'exit=126 could not start'; Log "done $name exit=126"; Complete-JobStep $js 126; return }
  $null = $p.Handle  # without this, ExitCode can come back empty
  $js.proc = $p; $js.started = Get-Date; $js.waitSince = $null
}

# Records a finished step; advances the job or finishes it.
function Complete-JobStep($js, $rc) {
  $name = $js.steps[$js.idx]
  $js.results += "$name exit=$rc"
  $js.proc = $null
  if ($rc -ne 0) { $js.exit = $rc; $js.failed = $name; Close-Job $js; return }
  $js.idx++
  if ($js.idx -ge $js.steps.Count) { Close-Job $js }
}

function Close-Job($js) {
  $script:Running = @($script:Running | Where-Object { $_ -ne $js })
  $entry = [ordered]@{ job = $(if ($js.request) { 'build-request.txt' } else { $js.id + '.txt' })
    steps = ($js.steps -join ' '); exit = $js.exit; failed_step = $js.failed
    minutes = [Math]::Round(((Get-Date) - $js.jobStart).TotalMinutes, 1); finished = (Get-Date).ToString('s') }
  if (-not $js.request) {
    Log ("job " + $entry.job + " done exit=" + $js.exit)
    if ($js.file -and (Test-Path $js.file)) {
      Add-Content -Path $js.file -Value (@('# results') + ($js.results | ForEach-Object { "# $_" }))
      Move-Bounded (Get-Item $js.file) (Join-Path $script:Queue 'done') 50 ($js.id + '.txt')
    }
  }
  Add-History $entry
}

function Read-StepExit($js) {
  $name = $js.steps[$js.idx]
  $p = $js.proc
  $p.WaitForExit()
  $rc = $p.ExitCode
  if ($null -eq $rc) { $rc = 0 }
  if ($rc -eq 0) {
    $per = Get-ResultPath $js.id $name
    $legacy = Join-Path $script:Logs ($name + '.result.txt')
    $src = $null
    if (Test-Path $per) { $src = $per }
    elseif ($js.cls.class -ne 'shared' -and (Test-Path $legacy) -and (Get-Item $legacy).LastWriteTime -ge $js.started.AddSeconds(-2)) { $src = $legacy }
    if ($src) {
      $first = (Get-Content $src -TotalCount 1)
      if ($first -match '^exit=(-?\d+)') { $rc = [int]$Matches[1] }
    }
  }
  return $rc
}

function Stop-JobStep($js, $rc, $text) {
  Stop-StepTree $js.proc
  Set-StepResult $js $text
  Log ("done " + $js.steps[$js.idx] + " exit=$rc")
}

# Puts the rest of a stopped job back in the queue once, from the step that was stopped.
function Requeue-Job($js) {
  $rest = @($js.steps[$js.idx..($js.steps.Count - 1)])
  $name = $js.id + '.txt'
  if ($js.request) { $name = '1-' + (Get-Date -Format 'yyyyMMddHHmmss') + '-request-retry.txt' }
  elseif (Test-Path $js.file) {
    # The stopped run goes to done\ with its results; the same name comes back with the steps left.
    Add-Content -Path $js.file -Value (@('# results') + ($js.results | ForEach-Object { "# $_" }) + @('# ' + $js.steps[$js.idx] + ' exit=92 (stopped, requeued)'))
    Move-Bounded (Get-Item $js.file) (Join-Path $script:Queue 'done') 50 ($js.id + '.txt')
  }
  $js.file = $null
  $dest = Join-Path $script:Queue $name
  Set-Content -Path $dest -Value (@('# requeued after RAM stop') + $rest)
  Log ("requeued $name from " + $rest[0])
}

# One scheduler tick: reap finished steps, enforce caps and the RAM ceiling, start what may start.
# PIP-12: daily jobs from tools\schedule.txt (nothing else on the PC is scheduled).
function Invoke-Schedule([datetime]$now) {
  $file = Join-Path $Tools 'schedule.txt'
  if (-not (Test-Path $file)) { return $false }
  $stateFile = Join-Path $Tools 'schedule-state.txt'
  $state = @{}
  if (Test-Path $stateFile) {
    foreach ($l in Get-Content $stateFile) { if ($l -match '^([A-Za-z0-9_-]+)=(\d{4}-\d{2}-\d{2})$') { $state[$Matches[1]] = $Matches[2] } }
  }
  $fired = $false
  foreach ($line in Get-Content $file) {
    $t = $line.Trim()
    if (-not $t -or $t.StartsWith('#')) { continue }
    if ($t -notmatch '^(\d{1,2}):(\d{2})(?:-(\d{1,2}):(\d{2}))?\s+([1-5])\s+([A-Za-z0-9_-]{1,80})\s+([A-Za-z0-9_,-]+)$') {
      Log "schedule: bad line '$t'"; continue
    }
    $startMin = [int]$Matches[1] * 60 + [int]$Matches[2]
    $endMin = if ($Matches[3]) { [int]$Matches[3] * 60 + [int]$Matches[4] } else { $startMin + 180 }
    $prio = $Matches[5]; $name = $Matches[6]
    $steps = @($Matches[7].Split(',') | Where-Object { $_ })
    if (@($steps | Where-Object { -not (Test-StepName $_) -or $_ -eq 'stop_loop' }).Count -or $steps.Count -gt 12) {
      Log "schedule: bad steps in '$t'"; continue
    }
    # The window belongs to the day it started on, so 23:00-02:00 fired at 01:00 counts for yesterday.
    $nowMin = $now.Hour * 60 + $now.Minute
    $day = $now.Date
    if ($nowMin -lt $startMin) { $day = $day.AddDays(-1); $nowMin += 1440 }
    if ($nowMin -ge $endMin -and $endMin -gt $startMin) { continue }
    if ($endMin -le $startMin -and $nowMin -ge $endMin + 1440) { continue }
    $key = $day.ToString('yyyy-MM-dd')
    if ($state[$name] -eq $key) { continue }
    New-Item -ItemType Directory -Force -Path $script:Queue | Out-Null
    $job = Join-Path $script:Queue ("{0}-{1}-{2}.txt" -f $prio, $now.ToString('yyyyMMddHHmmss'), $name)
    Set-Content -Path $job -Value (@("# scheduled $key ($t)") + $steps)
    $state[$name] = $key
    Set-Content -Path $stateFile -Value @($state.Keys | Sort-Object | ForEach-Object { $_ + '=' + $state[$_] })
    Log ("schedule: queued " + (Split-Path -Leaf $job))
    $fired = $true
  }
  return $fired
}

function Invoke-Tick {
  $did = $false
  if ($script:ScheduleOn -and ((Get-Date) - $script:ScheduleCheck).TotalSeconds -ge 30) {
    $script:ScheduleCheck = Get-Date
    if (Invoke-Schedule (Get-Date)) { $did = $true }
  }
  # 1. finished or capped steps
  foreach ($js in @($script:Running)) {
    if (-not $js.proc) { continue }
    $name = $js.steps[$js.idx]
    if ($js.proc.HasExited) {
      $rc = Read-StepExit $js
      if ($rc -eq 0 -and $js.cls.class -ne 'light') { Set-Shrink ((Get-Shrink) * 1.1) }
      Log ("done $name exit=" + $rc)
      Complete-JobStep $js $rc
      $did = $true
      continue
    }
    $cap = Get-Cap $name
    if (((Get-Date) - $js.started).TotalMinutes -ge $cap) {
      Stop-JobStep $js 124 "exit=124 capped after $cap min"
      Complete-JobStep $js 124
      $did = $true
    }
  }
  # 2. RAM ceiling: stop only the newest heavy step
  $heavy = @($script:Running | Where-Object { $_.proc -and $_.cls.class -ne 'light' })
  if ($heavy.Count -gt 0) {
    $m = Get-MemoryGB
    $max = Get-Setting 'max_used_pct' 75
    if ($m -and (Get-UsedPct $m) -gt $max) {
      if (-not $script:OverSince) { $script:OverSince = Get-Date; Log ("RAM over $max% ({0:N0}%) with {1} step(s) running" -f (Get-UsedPct $m), $heavy.Count) }
      elseif (((Get-Date) - $script:OverSince).TotalSeconds -ge (Get-Setting 'over_sec' 60)) {
        $newest = $heavy | Sort-Object { $_.started } -Descending | Select-Object -First 1
        $alone = ($heavy.Count -eq 1)
        Stop-JobStep $newest 92 ("exit=92 stopped: RAM over $max% for $(Get-Setting 'over_sec' 60) s; " + $(if ($alone) { 'next runs use fewer workers' } else { 'newest job stopped and requeued' }))
        Set-Shrink ((Get-Shrink) * 0.7)
        if (-not $alone -and -not $newest.requeued) { Requeue-Job $newest }
        Complete-JobStep $newest 92
        $script:OverSince = $null
        $did = $true
      }
    } else { $script:OverSince = $null }
  }
  # 3. next steps of running jobs
  foreach ($js in @($script:Running)) {
    if ($js.proc) { continue }
    $js.cls = Get-StepClass $js.steps[$js.idx]
    $why = Get-AdmitBlock $js $js.cls
    if (-not $why) { Start-JobStep $js; $did = $true; continue }
    if (-not $js.waitSince) { $js.waitSince = Get-Date; Log ("wait " + $js.steps[$js.idx] + " ($why)") }
    elseif (((Get-Date) - $js.waitSince).TotalMinutes -ge (Get-Setting 'wait_max_min' 120)) {
      Log ("run " + $js.steps[$js.idx]); Set-StepResult $js "exit=91 gave up waiting ($why)"; Log ("done " + $js.steps[$js.idx] + " exit=91")
      Complete-JobStep $js 91; $did = $true
    }
  }
  if ($script:Stopping) { return $did }
  # 4. new jobs: the v1 request file first, then the queue in order. A waiting head-of-queue
  #    exclusive job stops later jobs from starting, so it can't starve.
  $maxJobs = Get-Setting 'max_jobs' 3
  if (Test-Path $script:Req) {
    $name = $null
    try { $name = (Get-Content -Path $script:Req -Raw).Trim() } catch { Log "read failed: $_" }
    if ($name -eq 'stop_loop') { Remove-Item $script:Req -Force; Log 'stopping'; $script:Stopping = $true; return $true }
    if ($name -and -not (Test-StepName $name)) { Remove-Item $script:Req -Force; Log ("refused bad name " + $name.Substring(0, [Math]::Min(80, $name.Length))); return $true }
    if ($name) {
      $js = New-JobState ('0-00000000000000-request-' + $name + '.txt') @($name) $true
      $js.cls = Get-StepClass $name
      if ($script:Running.Count -lt $maxJobs -and -not (Get-AdmitBlock $js $js.cls)) {
        Remove-Item $script:Req -Force
        $script:Waiting.Remove('request')
        $script:Running += $js
        Start-JobStep $js
        return $true
      }
      if (-not $script:Waiting.ContainsKey('request')) { $script:Waiting['request'] = Get-Date; Log ("wait $name (" + (Get-AdmitBlock $js $js.cls) + ")") }
      elseif (((Get-Date) - $script:Waiting['request']).TotalMinutes -ge (Get-Setting 'wait_max_min' 120)) {
        $why = Get-AdmitBlock $js $js.cls
        Remove-Item $script:Req -Force; $script:Waiting.Remove('request')
        $script:Running += $js; Log "run $name"; Set-StepResult $js "exit=91 gave up waiting ($why)"; Log "done $name exit=91"; Complete-JobStep $js 91
      }
      return $did   # the request file waits at the head; nothing queued jumps it
    }
  }
  foreach ($f in Get-QueueFiles) {
    if ($script:Running.Count -ge $maxJobs) { break }
    $fname = $f.Name
    if (@($script:Running | Where-Object { -not $_.request -and ($_.id + '.txt') -eq $fname }).Count) { continue }
    if ($fname -notmatch '^[1-5]-\d{14}-[A-Za-z0-9_-]{1,80}\.txt$') {
      Log "rejected job $fname (bad name)"; Move-Bounded $f (Join-Path $script:Queue 'rejected') 50; $did = $true; continue
    }
    $steps = @(Get-Content $f.FullName | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('#') })
    $bad = @($steps | Where-Object { -not (Test-StepName $_) -or $_ -eq 'stop_loop' })
    if ($steps.Count -eq 0 -or $steps.Count -gt 12 -or $bad.Count -gt 0) {
      Log "rejected job $fname (needs 1-12 plain step names)"; Move-Bounded $f (Join-Path $script:Queue 'rejected') 50; $did = $true; continue
    }
    $js = New-JobState $f.FullName $steps $false
    $js.requeued = [bool](Select-String -Path $f.FullName -Pattern '^# requeued' -Quiet)
    if (@($script:Running | Where-Object { $_.studio -eq $js.studio }).Count) { continue }   # one job per studio
    $js.cls = Get-StepClass $steps[0]
    $why = Get-AdmitBlock $js $js.cls
    if (-not $why) {
      $script:Waiting.Remove($fname)
      Log ("job ${fname}: " + ($steps -join ' '))
      Set-JobRunning $js
      $script:Running += $js
      Start-JobStep $js
      $did = $true
      continue
    }
    if (-not $script:Waiting.ContainsKey($fname)) { $script:Waiting[$fname] = Get-Date; Log "wait job $fname ($why)" }
    elseif (((Get-Date) - $script:Waiting[$fname]).TotalMinutes -ge (Get-Setting 'wait_max_min' 120)) {
      $script:Waiting.Remove($fname)
      Log ("job ${fname}: " + ($steps -join ' '))
      Set-JobRunning $js
      $script:Running += $js
      Log ("run " + $steps[0]); Set-StepResult $js "exit=91 gave up waiting ($why)"; Log ("done " + $steps[0] + " exit=91")
      Complete-JobStep $js 91; $did = $true
      continue
    }
    if ($js.cls.class -eq 'exclusive') { break }   # don't let later jobs starve a waiting exclusive job
  }
  return $did
}

# A started job's file becomes <name>.txt.running, so a restarted loop never picks it up again
# (Slice, 16 Dec: an upgrade job re-ran on every new loop). Leftovers go to queue\interrupted\.
function Set-JobRunning($js) {
  $run = $js.file + '.running'
  Move-Item -Force $js.file $run
  $js.file = $run
}

function Move-Interrupted {
  if (-not (Test-Path $script:Queue)) { return }
  foreach ($f in @(Get-ChildItem -Path $script:Queue -File -Filter '*.txt.running')) {
    $name = $f.Name -replace '\.running$', ''
    Add-Content -Path $f.FullName -Value '# interrupted: the loop restarted while this job ran; not re-run'
    Move-Bounded $f (Join-Path $script:Queue 'interrupted') 50 $name
    Log "interrupted job $name moved to queue\interrupted (not re-run)"
  }
}

function Get-RunningStatus {
  return @($script:Running | ForEach-Object {
    [ordered]@{ job = $_.id; step = $_.steps[$_.idx]; class = $(if ($_.cls) { $_.cls.class } else { $null })
      est_pct = $(if ($_.cls) { $_.cls.est } else { 0 }); started = $(if ($_.started) { $_.started.ToString('s') } else { $null })
      waiting = [bool]$_.waitSince; steps = ($_.steps -join ' ') } })
}

function Add-History($entry) {
  if ($null -eq $entry) { return }
  $script:History = @(@($entry) + @($script:History) | Select-Object -First 20)
}

# Runs ticks until nothing is running and nothing new can start (tests and -Once).
# Returns 'stop' (stop_loop seen and drained), 'ran' or 'idle'.
function Invoke-Pass {
  $ran = $false
  while ($true) {
    $did = Invoke-Tick
    if ($did) { $ran = $true; Write-Status (Get-RunningStatus) }
    $pending = ($script:Waiting.Count -gt 0) -or (Test-Path $script:Req)
    if ($script:Running.Count -eq 0 -and $script:Stopping) { $script:Stopping = $false; Write-Status $null; return 'stop' }
    if ($script:Running.Count -eq 0 -and -not $pending -and -not $did) { break }
    if (-not $did) { Start-Sleep -Milliseconds 200 }
  }
  Write-Status $null
  if ($ran) { return 'ran' } else { return 'idle' }
}

if ($Library) { return }

New-Item -ItemType Directory -Force -Path $script:Logs, $script:Queue | Out-Null
$pidFile = Join-Path $script:Logs 'loop.pid'
if (-not $Once) {
  $host.UI.RawUI.WindowTitle = "It's History build runner (Claude) - leave open"
  if (Test-Path $pidFile) {
    $old = (Get-Content $pidFile -Raw).Trim()
    if ($old -and (Get-Process -Id $old -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like 'powershell*' })) { Log "already running (pid $old); this copy exits"; exit 0 }
  }
  Set-Content -Path $pidFile -Value $PID
}
Read-History
Move-Interrupted
# PIP-13: after a restart, say why the PC went down (Windows System event log; read-only, a few seconds).
$why = Join-Path $Tools 'whyreboot.ps1'
if (-not $IsLinux -and (Test-Path $why)) {
  try {
    $v = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $why -Hours 24 2>$null | Select-Object -First 1
    if ($v) { Log ("restart check: " + $v + " (logs\reboots.txt)") }
  } catch { Log ("restart check failed: " + $_.Exception.Message) }
}
Log ("loop started (pid $PID, v3.3 parallel queue" + $(if ($Once) { ', once' } else { '' }) + ')')
Write-Status $null
if ($Once) { $null = Invoke-Pass; exit 0 }
while ($true) {
  $did = Invoke-Tick
  if ($did) { Write-Status (Get-RunningStatus) }
  if ($script:Stopping -and $script:Running.Count -eq 0) { break }
  if (-not $did) { Start-Sleep -Seconds 2 }
}
Write-Status $null
