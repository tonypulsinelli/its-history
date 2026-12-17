# PIP-01 packaged build (It's History, a game by Apoth/TP). Owner: Pipeline studio.
# Called by package.bat after build.bat has synced and compiled the editor.
# Everything it starts ends on its own or is killed at a deadline: BuildCookRun (4 h),
# the packaged smoke run (10 min). Only processes this script started are stopped.
$ErrorActionPreference = 'Stop'
$Tools  = $PSScriptRoot
$Out    = Split-Path -Parent $Tools
$Logs   = Join-Path $Out 'logs'
$UERoot = 'C:\Program Files\Epic Games\UE_5.8'
$UAT    = Join-Path $UERoot 'Engine\Build\BatchFiles\RunUAT.bat'
$Py     = Join-Path $UERoot 'Engine\Binaries\ThirdParty\Python3\Win64\python.exe'
$Proj   = 'C:\ItsHistory\Game\ItsHistory.uproject'
$Arch   = Join-Path $Out 'packaged'
$Prev   = Join-Path $Out 'packaged-prev'
$Shots  = Join-Path $Out 'shots-packaged'
$Log    = Join-Path $Logs 'package.log'
$Smoke  = Join-Path $Logs 'package-smoke.log'
$Res    = Join-Path $Logs 'package.result.txt'
# Cooked output stays in place between runs (DDC and Saved\Cooked are never cleared here), so a rerun reuses it.
$Cooked = Join-Path (Split-Path -Parent $Proj) 'Saved\Cooked\Windows\ItsHistory\Content'

function Stop-Tree($p) { if ($p -and -not $p.HasExited) { & taskkill.exe /T /F /PID $p.Id | Out-Null } }
function Finish($code, $why) {
  $sum = ''
  if (Test-Path $Py) {
    $sum = & $Py (Join-Path $Tools 'package_report.py') --log $Log --smoke-log $Smoke --archive $Arch `
      --shots $Shots --config $Config --minutes $Minutes --exit $code `
      --content (Join-Path (Split-Path -Parent $Proj) 'Content') --cooked $Cooked `
      --budget (Join-Path $Tools 'package_budget.json') `
      --json (Join-Path $Logs 'package-summary.json') --history (Join-Path $Logs 'package-history.csv') 2>&1 | Out-String
  }
  Set-Content $Res ("exit=$code $why`r`n" + $sum)
  exit $code
}

$Config = 'Development'
$cfgFile = Join-Path $Logs 'package.txt'
if (Test-Path $cfgFile) { if ((Get-Content $cfgFile -Raw).Trim() -ieq 'shipping') { $Config = 'Shipping' } }
$Minutes = 0

# Keep the last good package as packaged-prev (for size diffs); drop anything older.
if (Test-Path $Arch) {
  if (Test-Path $Prev) { Remove-Item $Prev -Recurse -Force }
  Rename-Item $Arch $Prev
}
# PIP-12: the last run's packaged pictures become the baseline for tonight's shot diff.
$ShotsPrev = Join-Path $Out 'shots-packaged-prev'
if (Test-Path $Shots) {
  if (@(Get-ChildItem $Shots -Filter '*.png' -ErrorAction SilentlyContinue).Count -gt 0) {
    if (Test-Path $ShotsPrev) { Remove-Item $ShotsPrev -Recurse -Force }
    Rename-Item $Shots $ShotsPrev
  } else { Remove-Item $Shots -Recurse -Force }
}
foreach ($f in @($Log, ($Log + '.err'), $Smoke)) { if (Test-Path $f) { Remove-Item $f -Force } }

$uatArgs = @('BuildCookRun', "-project=`"$Proj`"", '-noP4', '-platform=Win64', "-clientconfig=$Config",
  '-target=ItsHistory', '-build', '-cook', '-stage', '-pak', '-iostore', '-compressed', '-prereqs',
  '-archive', "-archivedirectory=`"$Arch`"", '-nocompileeditor', '-skipbuildeditor', '-unattended',
  '-utf8output')
# PIP-05: the runner loop's shader-worker cap (tools\_limits.bat) also applies to the cook.
$limFile = Join-Path $Tools '_limits.bat'
if (Test-Path $limFile) {
  $m = Select-String -Path $limFile -Pattern 'IH_UE_LIMITS=([^"]+)' | Select-Object -First 1
  if ($m) { $uatArgs += ('-additionalcookeroptions="' + $m.Matches[0].Groups[1].Value + '"') }
}
$t0 = Get-Date
# cmd /c strips the first and last quote of its command line, so the quoted UAT path (C:\Program Files)
# broke once quoted args followed it ("'C:\Program' is not recognized"). One extra pair of quotes around
# the whole command survives that (Slice's hot fix on the PC, 16 Dec).
$cmdLine = '/c ""' + $UAT + '" ' + ($uatArgs -join ' ') + '"'
$p = Start-Process -FilePath 'cmd.exe' -ArgumentList $cmdLine -NoNewWindow `
  -RedirectStandardOutput $Log -RedirectStandardError ($Log + '.err') -PassThru
$null = $p.Handle  # without this, ExitCode can come back empty
$deadline = $t0.AddHours(4)
while (-not $p.HasExited -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 10 }
$Minutes = [Math]::Round(((Get-Date) - $t0).TotalMinutes, 1)
if (-not $p.HasExited) { Stop-Tree $p; Finish 1 'BuildCookRun ran over 4 h and was stopped' }
$p.WaitForExit(); $rc = $p.ExitCode
if (Test-Path ($Log + '.err')) { Get-Content ($Log + '.err') | Add-Content $Log }
if ($rc -ne 0) { Finish 1 "BuildCookRun exit $rc" }

$exe = Get-ChildItem -Path $Arch -Recurse -Filter 'ItsHistory*.exe' -ErrorAction SilentlyContinue |
  Where-Object { $_.DirectoryName -notmatch 'Binaries' } | Select-Object -First 1
if (-not $exe) { Finish 1 'no packaged ItsHistory exe in the archive' }

# Smoke: the packaged game plays the slice's shot tour and quits by itself (max 10 min).
New-Item -ItemType Directory -Force -Path $Shots | Out-Null
$g = Start-Process -FilePath $exe.FullName -ArgumentList @('-windowed', '-ResX=1920', '-ResY=1080', '-ihshots',
  "-ihshotsdir=`"$Shots`"", '-unattended', '-nosplash', "-abslog=`"$Smoke`"") -PassThru
$null = $g.Handle
$deadline = (Get-Date).AddMinutes(10)
while (-not $g.HasExited -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 3 }
if (-not $g.HasExited) { Stop-Tree $g; Finish 1 'packaged smoke run did not quit within 10 min' }
$n = (Get-ChildItem $Shots -Filter '*.png' -ErrorAction SilentlyContinue).Count
if ($n -lt 1) { Finish 1 "packaged smoke run made no pictures (game exit $($g.ExitCode))" }
# PIP-02 (information only): does the packaged game look like the editor build's last shots?
$Diff = Join-Path $Tools 'shotdiff.py'
$EdShots = Join-Path $Out 'shots'
if ((Test-Path $Py) -and (Test-Path $Diff) -and (Test-Path $EdShots)) {
  & $Py $Diff $EdShots $Shots --out (Join-Path $Logs 'shotdiff-packaged') *> (Join-Path $Logs 'shotdiff-packaged.txt')
}
# PIP-12 (information only): did the packaged game's pictures change since the last package?
foreach ($f in @('shotdiff-nightly', 'shotdiff-nightly.txt')) { $q = Join-Path $Logs $f; if (Test-Path $q) { Remove-Item $q -Recurse -Force } }
if ((Test-Path $Py) -and (Test-Path $Diff) -and (Test-Path $ShotsPrev)) {
  & $Py $Diff $ShotsPrev $Shots --out (Join-Path $Logs 'shotdiff-nightly') *> (Join-Path $Logs 'shotdiff-nightly.txt')
}
Finish 0 "packaged $Config in $Minutes min, smoke run $n pictures"
