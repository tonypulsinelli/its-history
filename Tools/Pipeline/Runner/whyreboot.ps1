# PIP-13 (It's History, a game by Apoth/TP). Owner: Pipeline. Why did Tony's PC restart?
# Reads the Windows System event log (readable without admin) for shutdown and restart reasons and
# writes them, newest first, to logs\reboots.txt. Read-only: changes nothing on the PC.
#   Event 1074  a process or person asked for a restart or shutdown (Windows Update, an installer, Start menu)
#   Event 6008  the previous shutdown was unexpected (crash, power loss, hard reset)
#   Event 41    Kernel-Power: rebooted without a clean shutdown
#   Event 1001  BugCheck: blue screen, with its stop code
#   Event 19/20/43 WindowsUpdateClient: update installed / failed / started
#   Event 12/13 Kernel-General: the OS started / shut down (boot times)
param([int]$Hours = 48, [string]$Out = $null)
$ErrorActionPreference = 'Continue'
if (-not $Out) { $Out = Join-Path (Join-Path (Split-Path -Parent $PSScriptRoot) 'logs') 'reboots.txt' }
$since = (Get-Date).AddHours(-$Hours)
$lines = @("Restart reasons in the last $Hours h (newest first), written $(Get-Date -Format 'yyyy-MM-dd HH:mm') PC time")
try {
  $boot = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime
  $lines += "Last boot: $($boot.ToString('yyyy-MM-dd HH:mm:ss'))"
} catch { $lines += 'Last boot: unknown' }
$ev = @()
try {
  $ev = @(Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = $since; Id = @(1074, 6008, 41, 1001, 19, 20, 43, 12, 13) } -ErrorAction Stop)
} catch {
  if ($_.Exception.Message -notmatch 'No events were found') { $lines += "could not read the System log: $($_.Exception.Message)" }
}
foreach ($e in $ev) {
  $msg = ($e.Message -replace '\s+', ' ').Trim()
  if ($msg.Length -gt 300) { $msg = $msg.Substring(0, 300) + '...' }
  $what = switch ($e.Id) {
    1074 { 'REQUESTED' } 6008 { 'UNEXPECTED' } 41 { 'KERNEL-POWER' } 1001 { 'BLUE SCREEN' }
    19 { 'UPDATE OK' } 20 { 'UPDATE FAILED' } 43 { 'UPDATE START' } 12 { 'BOOT' } 13 { 'SHUTDOWN' } default { 'EVENT' }
  }
  $lines += ('{0}  {1,-12} {2} ({3} {4}): {5}' -f $e.TimeCreated.ToString('yyyy-MM-dd HH:mm:ss'), $what, $e.ProviderName, 'id', $e.Id, $msg)
}
if ($ev.Count -eq 0) { $lines += 'No shutdown, crash, update or boot events in that window.' }
# A one-line verdict for runner.txt and STATUS: the newest reason before the newest boot.
$lastBoot = $ev | Where-Object { $_.Id -eq 12 } | Select-Object -First 1
$cause = $null
if ($lastBoot) {
  $cause = $ev | Where-Object { $_.TimeCreated -le $lastBoot.TimeCreated -and @(1074, 6008, 41, 1001) -contains $_.Id } | Select-Object -First 1
}
$verdict = if (-not $lastBoot) { 'no boot in the window' }
  elseif (-not $cause) { "boot $($lastBoot.TimeCreated.ToString('HH:mm')): no reason logged" }
  else {
    $why = switch ($cause.Id) { 1074 { 'requested' } 6008 { 'unexpected shutdown' } 41 { 'no clean shutdown (power/crash)' } 1001 { 'blue screen' } }
    $who = ''
    if ($cause.Id -eq 1074 -and $cause.Message -match 'process (.+?) \(') { $who = " by $($Matches[1])" }
    if ($cause.Id -eq 1074 -and $cause.Message -match 'Reason Code: (\S+)') { $who += " ($($Matches[1]))" }
    "boot $($lastBoot.TimeCreated.ToString('yyyy-MM-dd HH:mm')): $why$who"
  }
$lines = @("VERDICT $verdict") + $lines
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Out) | Out-Null
Set-Content -Path $Out -Value $lines -Encoding UTF8
Write-Output "VERDICT $verdict"
exit 0
