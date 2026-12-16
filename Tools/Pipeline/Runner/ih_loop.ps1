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
# Exit codes: a step fails if its process exits non-zero OR the first line of the result file it wrote
# during this run reads exit=N with N not 0 (most steps report through that file).
param(
  [string]$Tools = $PSScriptRoot,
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

function Log($m) { Add-Content -Path $script:RunLog -Value ("{0} [loop] {1}" -f (Get-Date -Format 'HH:mm:ss'), $m) }

function Test-StepName($n) { return ($n -match '^[A-Za-z0-9_-]{1,64}$') }

function Get-Cap($name) {
  $f = Join-Path $Tools 'caps.txt'
  if (Test-Path $f) {
    foreach ($l in Get-Content $f) {
      if ($l -match '^\s*([A-Za-z0-9_-]+)\s*=\s*(\d+)\s*$' -and $Matches[1] -eq $name) { return [int]$Matches[2] }
    }
  }
  return $script:DefaultCapMin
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
  Log "run $name"
  $t0 = Get-Date
  $cap = Get-Cap $name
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
    Start-Sleep -Milliseconds 500
  }
  $p.WaitForExit()
  $rc = $p.ExitCode
  if ($null -eq $rc) { $rc = 0 }
  if ($rc -eq 0 -and (Test-Path $res) -and (Get-Item $res).LastWriteTime -ge $t0.AddSeconds(-2)) {
    $first = (Get-Content $res -TotalCount 1)
    if ($first -match '^exit=(-?\d+)') { $rc = [int]$Matches[1] }
  }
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
