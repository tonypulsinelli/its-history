# It's History build runner loop, v2 (a game by Apoth/TP). Owner: Pipeline (PIP-03), installed by Slice.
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
$script:CurrentJob = $null
$script:Waiting = $null
$script:WaitPollSec = 15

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
  return @('loggrep', 'sync', 'unpack', 'close_editor', 'enginefile', 'listdl', 'findfab', 'wait_no_editor')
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

# Waits until a heavy step may start. Returns $null, or the reason it gave up.
function Wait-ForResources($name) {
  if ((Get-LightSteps) -contains $name) { return $null }
  $t0 = Get-Date
  $maxMin = Get-Setting 'wait_max_min' 120
  $last = $null
  while ($true) {
    $why = Get-BlockReason
    if (-not $why) { if ($last) { Log "wait $name over" }; return $null }
    if ($why -ne $last) { Log "wait $name ($why)"; $last = $why }
    $script:Waiting = $why
    Write-Status ([ordered]@{ job = $script:CurrentJob; step = $name; waiting = $why; started = $t0.ToString('s') })
    if (((Get-Date) - $t0).TotalMinutes -ge $maxMin) { return $why }
    Start-Sleep -Milliseconds ([int]($script:WaitPollSec * 1000))
  }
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

# Runs one step like v1 does. Returns its exit code.
function Invoke-Step($name) {
  $res = Join-Path $script:Logs ($name + '.result.txt')
  $bat = Join-Path $Tools ($name + '.bat')
  if (-not (Test-Path $bat -PathType Leaf)) { Log "no such step $name"; return 127 }
  if ($name -like 'build*' -and (Test-EditorOpen)) {
    Log "run $name"
    Set-Content $res 'exit=90 editor open'
    Log "done $name exit=90"
    return 90
  }
  $why = Wait-ForResources $name
  if ($why) {
    Log "run $name"
    Set-Content $res "exit=91 gave up waiting ($why)"
    Log "done $name exit=91"
    return 91
  }
  Log "run $name"
  $t0 = Get-Date
  $cap = Get-Cap $name
  $maxPct = Get-Setting 'max_used_pct' 75
  $overSec = Get-Setting 'over_sec' 60
  $lowSince = $null
  $light = (Get-LightSteps) -contains $name
  if (-not $light) { try { Write-UnrealLimits } catch { Log "limits failed: $_" } }
  $p = $null
  try { $p = Start-StepProcess $bat } catch { Log "start failed: $_" }
  if ($null -eq $p) { Set-Content $res 'exit=126 could not start'; Log "done $name exit=126"; return 126 }
  $null = $p.Handle  # without this, ExitCode can come back empty
  while (-not $p.HasExited) {
    if (((Get-Date) - $t0).TotalMinutes -ge $cap) {
      Stop-StepTree $p
      Set-Content $res "exit=124 capped after $cap min"
      Log "done $name exit=124"
      return 124
    }
    if (-not $light) {
      $m = Get-MemoryGB
      if ($m -and (Get-UsedPct $m) -gt $maxPct) {
        if (-not $lowSince) { $lowSince = Get-Date; Log ("RAM over $maxPct% during $name ({0:N0}%)" -f (Get-UsedPct $m)) }
        elseif (((Get-Date) - $lowSince).TotalSeconds -ge $overSec) {
          Stop-StepTree $p
          Set-Shrink ((Get-Shrink) * 0.7)
          Set-Content $res ("exit=92 stopped: RAM over $maxPct% for $overSec s; next runs use fewer workers")
          Log "done $name exit=92"
          return 92
        }
      } else { $lowSince = $null }
    }
    Start-Sleep -Milliseconds 500
  }
  $p.WaitForExit()
  $rc = $p.ExitCode
  if ($null -eq $rc) { $rc = 0 }
  if ($rc -eq 0 -and (Test-Path $res) -and (Get-Item $res).LastWriteTime -ge $t0.AddSeconds(-2)) {
    $first = (Get-Content $res -TotalCount 1)
    if ($first -match '^exit=(-?\d+)') { $rc = [int]$Matches[1] }
  }
  if ($rc -eq 0 -and -not $light) { Set-Shrink ((Get-Shrink) * 1.1) }
  Log ("done $name exit=" + $rc)
  return $rc
}

function Move-Bounded($file, $dir, $keep) {
  New-Item -ItemType Directory -Force -Path $dir | Out-Null
  Move-Item -Force $file.FullName (Join-Path $dir $file.Name)
  $old = @(Get-ChildItem $dir -File | Sort-Object LastWriteTime -Descending | Select-Object -Skip $keep)
  foreach ($o in $old) { Remove-Item $o.FullName -Force }
}

# Runs one queued job file. Returns the job's history entry.
function Invoke-Job($file) {
  $name = $file.Name
  if ($name -notmatch '^[1-5]-\d{14}-[A-Za-z0-9_-]{1,80}\.txt$') {
    Log "rejected job $name (bad name)"; Move-Bounded $file (Join-Path $script:Queue 'rejected') 50; return $null
  }
  $steps = @(Get-Content $file.FullName | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('#') })
  $bad = @($steps | Where-Object { -not (Test-StepName $_) -or $_ -eq 'stop_loop' })
  if ($steps.Count -eq 0 -or $steps.Count -gt 12 -or $bad.Count -gt 0) {
    Log "rejected job $name (needs 1-12 plain step names)"; Move-Bounded $file (Join-Path $script:Queue 'rejected') 50; return $null
  }
  Log ("job ${name}: " + ($steps -join ' '))
  $t0 = Get-Date
  $results = @()
  $exit = 0; $failed = $null
  $script:CurrentJob = $name
  foreach ($s in $steps) {
    Write-Status ([ordered]@{ job = $name; step = $s; steps = $steps; started = $t0.ToString('s') })
    $rc = Invoke-Step $s
    $results += "$s exit=$rc"
    if ($rc -ne 0) { $exit = $rc; $failed = $s; break }
  }
  $entry = [ordered]@{ job = $name; steps = ($steps -join ' '); exit = $exit; failed_step = $failed
    minutes = [Math]::Round(((Get-Date) - $t0).TotalMinutes, 1); finished = (Get-Date).ToString('s') }
  Log ("job $name done exit=$exit")
  Add-Content -Path $file.FullName -Value (@('# results') + ($results | ForEach-Object { "# $_" }))
  Move-Bounded $file (Join-Path $script:Queue 'done') 50
  return $entry
}

function Add-History($entry) {
  if ($null -eq $entry) { return }
  $script:History = @(@($entry) + @($script:History) | Select-Object -First 20)
}

# One pass: the v1 request file first, then one queued job. Returns 'stop', 'idle' or 'ran'.
function Invoke-Pass {
  if (Test-Path $script:Req) {
    try { $name = (Get-Content -Path $script:Req -Raw).Trim(); Remove-Item $script:Req -Force } catch { Log "read failed: $_"; return 'idle' }
    if ($name -eq 'stop_loop') { Log 'stopping'; return 'stop' }
    if (-not (Test-StepName $name)) { Log ("refused bad name " + $name.Substring(0, [Math]::Min(80, $name.Length))); return 'ran' }
    $t0 = Get-Date
    $script:CurrentJob = 'build-request.txt'
    Write-Status ([ordered]@{ job = 'build-request.txt'; step = $name; steps = @($name); started = $t0.ToString('s') })
    $rc = Invoke-Step $name
    $failedStep = $null
    if ($rc -ne 0) { $failedStep = $name }
    Add-History ([ordered]@{ job = 'build-request.txt'; steps = $name; exit = $rc; failed_step = $failedStep
      minutes = [Math]::Round(((Get-Date) - $t0).TotalMinutes, 1); finished = (Get-Date).ToString('s') })
    Write-Status $null
    return 'ran'
  }
  $next = Get-QueueFiles | Select-Object -First 1
  if (-not $next) { return 'idle' }
  Add-History (Invoke-Job $next)
  Write-Status $null
  return 'ran'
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
Log ("loop started (pid $PID, v2 queue" + $(if ($Once) { ', once' } else { '' }) + ')')
Write-Status $null
while ($true) {
  $r = Invoke-Pass
  if ($r -eq 'stop') { break }
  if ($r -eq 'idle') { if ($Once) { break }; Start-Sleep -Seconds 2 }
}
Write-Status $null
