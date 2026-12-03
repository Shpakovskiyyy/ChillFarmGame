<#
.SYNOPSIS
	Nightly performance check on a fixed world: runs the packaged game on the generation test map
	(fixed seed), records how long generation took and how the generated world plays, keeps a
	history, and flags a regression against recent nights.

	The game measures itself: world generation logs its pass times, then fires the CSV event
	'WorldGenerated'; the CSV profiler starts on that event, captures -Frames frames and quits the game
	(-csvStartOnEvent / -csvCaptureOnEventFrameCount / -ExitAfterCsvProfiling).

	Writes to -OutputDir:
	  perf.json      this run's numbers
	  report.html    this run against the history, with a trend line per number
	  REGRESSION     only when a checked number got worse than the recent median by more than the
	                 tolerance; Jenkins marks the build unstable when it exists
	  ChillFarmGame.log, *.csv   the game's log and CSV profile
	Appends one row to -HistoryFile.

	Exit code 1 when the game didn't start, crashed, timed out or never generated a world. A regression
	alone is not a failure (exit 0), so the nightly package is still kept.
	Written for Windows PowerShell 5.1. Keep this file ASCII.

.EXAMPLE
	powershell -ExecutionPolicy Bypass -File CI\Run-PerfTest.ps1 -GameExe Saved\CI\Package\Windows\ChillFarmGame.exe
#>
param(
	[Parameter(Mandatory = $true)][string]$GameExe,
	# Default: Saved\CI\Perf in the project.
	[string]$OutputDir = '',
	# Kept between runs. Jenkins sets CFG_PERF_HISTORY to a file outside its workspace.
	# Default: CFG_PERF_HISTORY if set, else Saved\CI\Perf\history.csv in the project.
	[string]$HistoryFile = '',
	[string]$Map = '/Game/ChillFarmGame/GenerationTest/GenerationTest',
	# Frames captured after the world is generated.
	[int]$Frames = 1200,
	[int]$TimeoutSeconds = 600,
	# Run-to-run noise on this PC is ~3%. A checked number more than this fraction worse than the median of the last -Baseline runs is a regression.
	[double]$Tolerance = 0.1,
	[int]$Baseline = 5,
	[string]$Label = $(if ($env:BUILD_NUMBER) { "#$($env:BUILD_NUMBER)" } else { 'local' })
)

$ErrorActionPreference = 'Stop'
# Resolved here: Windows PowerShell 5.1 leaves $PSScriptRoot empty in parameter defaults.
$ProjectDir = Split-Path $PSScriptRoot
if (-not $OutputDir) { $OutputDir = Join-Path $ProjectDir 'Saved\CI\Perf' }
if (-not $HistoryFile) { $HistoryFile = $(if ($env:CFG_PERF_HISTORY) { $env:CFG_PERF_HISTORY } else { Join-Path $ProjectDir 'Saved\CI\Perf\history.csv' }) }
$Inv = [Globalization.CultureInfo]::InvariantCulture

$GameExe = (Resolve-Path $GameExe).Path
$GameDir = Join-Path (Split-Path $GameExe) 'ChillFarmGame'
$SavedDir = Join-Path $GameDir 'Saved'
# The exe at the package root is a launcher that starts ChillFarmGame\Binaries\Win64\ChillFarmGame.exe and
# waits. Run the real one, so peak memory and the exit code are the game's own.
$RealExe = Join-Path $GameDir 'Binaries\Win64\ChillFarmGame.exe'
if (Test-Path $RealExe) { $GameExe = $RealExe }
New-Item -ItemType Directory -Force $OutputDir | Out-Null
Get-ChildItem $OutputDir -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne (Split-Path $HistoryFile -Leaf) } | Remove-Item -Force

# The numbers this run produces: key, label, unit, how much worse counts (absolute floor), and
# whether a rise is checked. Unchecked ones are shown for context.
$Metrics = @(
	@{ Key = 'GenSeconds';      Label = 'World generation';         Unit = 's';  Floor = 0.25; Check = $true  },
	@{ Key = 'PassSeconds';     Label = 'Generation passes (sum)';  Unit = 's';  Floor = 0.25; Check = $false },
	@{ Key = 'ChunkMs';         Label = 'First chunks built';       Unit = 'ms'; Floor = 50;   Check = $false },
	@{ Key = 'FrameMedianMs';   Label = 'Frame time, median';       Unit = 'ms'; Floor = 0.5;  Check = $true  },
	@{ Key = 'FrameP95Ms';      Label = 'Frame time, 95th pct';     Unit = 'ms'; Floor = 1.0;  Check = $false },
	@{ Key = 'GameThreadMs';    Label = 'Game thread, median';      Unit = 'ms'; Floor = 0.5;  Check = $false },
	@{ Key = 'RenderThreadMs';  Label = 'Render thread, median';    Unit = 'ms'; Floor = 0.5;  Check = $false },
	@{ Key = 'GpuMs';           Label = 'GPU, median';              Unit = 'ms'; Floor = 0.5;  Check = $false },
	@{ Key = 'Hitches';         Label = 'Frames over 50 ms';        Unit = '';   Floor = 3;    Check = $false },
	@{ Key = 'PeakMemoryMB';    Label = 'Peak memory (working set)'; Unit = 'MB'; Floor = 150;  Check = $true  }
)

function Get-Median([double[]]$Values) {
	if (-not $Values -or $Values.Count -eq 0) { return $null }
	$Sorted = $Values | Sort-Object
	$Mid = [int][Math]::Floor($Sorted.Count / 2)
	if ($Sorted.Count % 2) { return [double]$Sorted[$Mid] }
	return ([double]$Sorted[$Mid - 1] + [double]$Sorted[$Mid]) / 2
}

function Get-Percentile([double[]]$Values, [double]$P) {
	if (-not $Values -or $Values.Count -eq 0) { return $null }
	$Sorted = $Values | Sort-Object
	return [double]$Sorted[[int][Math]::Min($Sorted.Count - 1, [Math]::Ceiling($P * $Sorted.Count) - 1)]
}

function Format-Number($Value) {
	if ($null -eq $Value -or $Value -eq '') { return '' }
	return ([double]$Value).ToString('0.###', $Inv)
}

# --- Run the game ---------------------------------------------------------------------------------------
function Invoke-Game([string[]]$Extra) {
	Remove-Item (Join-Path $SavedDir 'Profiling\CSV') -Recurse -Force -ErrorAction SilentlyContinue
	Remove-Item (Join-Path $SavedDir 'Logs\ChillFarmGame.log') -Force -ErrorAction SilentlyContinue

	# -RenderOffScreen: no window, so it also renders from a service (Jenkins runs in session 0) and the
	# numbers don't depend on window focus or vsync. t.MaxFPS 0 / r.VSync 0: measure, don't cap.
	$GameArgs = @($Map, '-RenderOffScreen', '-ResX=1280', '-ResY=720', '-nosound', '-unattended', '-log',
		"-csvStartOnEvent=WorldGenerated", "-csvCaptureOnEventFrameCount=$Frames", '-ExitAfterCsvProfiling',
		'-ExecCmds="t.MaxFPS 0, r.VSync 0"') + $Extra
	Write-Host "Starting: $GameExe $($GameArgs -join ' ')"
	$Process = Start-Process -FilePath $GameExe -ArgumentList $GameArgs -PassThru
	$Peak = 0L
	$Deadline = (Get-Date).AddSeconds($TimeoutSeconds)
	while (-not $Process.HasExited -and (Get-Date) -lt $Deadline) {
		try { $Process.Refresh(); $Peak = [Math]::Max($Peak, $Process.PeakWorkingSet64) } catch { }
		Start-Sleep -Milliseconds 500
	}
	$TimedOut = -not $Process.HasExited
	if ($TimedOut) { Stop-Process -Id $Process.Id -Force -ErrorAction SilentlyContinue; Start-Sleep -Seconds 2 }
	$Process.WaitForExit()
	return @{ ExitCode = $(if ($TimedOut) { -1 } else { $Process.ExitCode }); TimedOut = $TimedOut; PeakMB = [Math]::Round($Peak / 1MB) }
}

$Run = Invoke-Game @()
$Rendered = $true
$LogPath = Join-Path $SavedDir 'Logs\ChillFarmGame.log'
$LogText = if (Test-Path $LogPath) { [IO.File]::ReadAllText($LogPath) } else { '' }

# No GPU device (a service without one, a remote session): measure generation alone without rendering.
if (-not $LogText.Contains('World generated in') -and $LogText -match 'LogRHI|D3D12' -and $LogText -match '(?i)(failed to create|no compatible|DXGI_ERROR|device removed)') {
	Write-Host 'The game could not render; running again with -nullrhi for the generation numbers only.'
	$Run = Invoke-Game @('-nullrhi')
	$Rendered = $false
	$LogText = if (Test-Path $LogPath) { [IO.File]::ReadAllText($LogPath) } else { '' }
}

if (Test-Path $LogPath) { Copy-Item $LogPath $OutputDir }
$Csv = Get-ChildItem (Join-Path $SavedDir 'Profiling\CSV') -Filter *.csv -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
if ($Csv) { Copy-Item $Csv.FullName $OutputDir }

$Problems = @()
if ($Run.TimedOut) { $Problems += "The game was still running after $TimeoutSeconds s and was stopped" }
elseif ($Run.ExitCode -ne 0) { $Problems += "The game exited with code $($Run.ExitCode)" }
if (-not $LogText) { $Problems += "No game log at $LogPath" }
if ($LogText -match '(?m)^.*Fatal error.*$') { $Problems += "The game crashed: $($Matches[0].Trim())" }

# --- Read the log ---------------------------------------------------------------------------------------
$Result = [ordered]@{
	Date = (Get-Date).ToString('yyyy-MM-dd HH:mm', $Inv)
	Label = $Label
	Commit = $(if ($env:GIT_COMMIT) { $env:GIT_COMMIT.Substring(0, [Math]::Min(10, $env:GIT_COMMIT.Length)) } else { (& git -C $ProjectDir rev-parse --short=10 HEAD 2>$null) })
	Rendered = $Rendered
}
foreach ($M in $Metrics) { $Result[$M.Key] = $null }

$Gen = [regex]::Match($LogText, 'World generated in ([0-9.]+) s \((\d+) x (\d+) tiles, seed (-?\d+)\)')
if ($Gen.Success) {
	$Result.GenSeconds = [double]::Parse($Gen.Groups[1].Value, $Inv)
	$Result.World = '{0} x {1}, seed {2}' -f $Gen.Groups[2].Value, $Gen.Groups[3].Value, $Gen.Groups[4].Value
} else { $Problems += 'The log has no "World generated in" line: the map did not generate a world' }

$Passes = [ordered]@{}
$PassLine = [regex]::Match($LogText, 'Pass times: ([^\r\n]+)')
if ($PassLine.Success) {
	foreach ($P in [regex]::Matches($PassLine.Groups[1].Value, '([^,]+?) ([0-9.]+) s')) {
		$Passes[$P.Groups[1].Value.Trim()] = [double]::Parse($P.Groups[2].Value, $Inv)
	}
	$Result.PassSeconds = [Math]::Round(($Passes.Values | Measure-Object -Sum).Sum, 3)
}
$Chunks = [regex]::Match($LogText, 'Built \d+ chunks around \S+ \S+ in ([0-9.]+) ms')
if ($Chunks.Success) { $Result.ChunkMs = [double]::Parse($Chunks.Groups[1].Value, $Inv) }
$Result.LogErrors = ([regex]::Matches($LogText, '(?m)^\[[^\]]+\]\[\s*\d+\]\w+: Error: ')).Count

# --- Read the CSV profile -------------------------------------------------------------------------------
if ($Csv -and $Rendered) {
	$Lines = [IO.File]::ReadAllLines($Csv.FullName)
	$Header = $Lines[0].Split(',')
	$Col = @{}
	for ($I = 0; $I -lt $Header.Count; $I++) { if (-not $Col.ContainsKey($Header[$I])) { $Col[$Header[$I]] = $I } }
	$Series = @{ FrameTime = New-Object Collections.Generic.List[double]; GameThreadTime = New-Object Collections.Generic.List[double]; RenderThreadTime = New-Object Collections.Generic.List[double]; GPUTime = New-Object Collections.Generic.List[double] }
	foreach ($Line in $Lines[1..($Lines.Count - 1)]) {
		$Fields = $Line.Split(',')
		$Value = 0.0
		if (-not $Col.ContainsKey('FrameTime') -or $Fields.Count -le $Col.FrameTime -or -not [double]::TryParse($Fields[$Col.FrameTime], [Globalization.NumberStyles]::Float, $Inv, [ref]$Value)) { continue }
		foreach ($Name in @($Series.Keys)) {
			if ($Col.ContainsKey($Name) -and $Fields.Count -gt $Col[$Name] -and [double]::TryParse($Fields[$Col[$Name]], [Globalization.NumberStyles]::Float, $Inv, [ref]$Value)) { $Series[$Name].Add($Value) }
		}
	}
	$FrameTimes = $Series.FrameTime.ToArray()
	if ($FrameTimes.Count -gt 0) {
		$Result.FrameMedianMs = [Math]::Round((Get-Median $FrameTimes), 2)
		$Result.FrameP95Ms = [Math]::Round((Get-Percentile $FrameTimes 0.95), 2)
		$Result.Hitches = @($FrameTimes | Where-Object { $_ -gt 50 }).Count
		$Result.FramesCaptured = $FrameTimes.Count
		if ($Series.GameThreadTime.Count) { $Result.GameThreadMs = [Math]::Round((Get-Median $Series.GameThreadTime.ToArray()), 2) }
		if ($Series.RenderThreadTime.Count) { $Result.RenderThreadMs = [Math]::Round((Get-Median $Series.RenderThreadTime.ToArray()), 2) }
		if ($Series.GPUTime.Count) { $Result.GpuMs = [Math]::Round((Get-Median $Series.GPUTime.ToArray()), 2) }
	} else { $Problems += "The CSV profile $($Csv.Name) has no frames" }
} elseif ($Rendered) { $Problems += 'No CSV profile was written (did the WorldGenerated event fire?)' }
if ($Run.PeakMB -gt 0) { $Result.PeakMemoryMB = $Run.PeakMB }
$Result.Passes = $Passes

# --- Compare with the history ---------------------------------------------------------------------------
$History = @()
if (Test-Path $HistoryFile) { $History = @(Import-Csv $HistoryFile) }
$Regressions = @()
$Comparison = @{}
foreach ($M in $Metrics) {
	$Current = $Result[$M.Key]
	# Frame numbers only compare with runs that rendered.
	$Past = @($History | Where-Object { $_.($M.Key) -ne $null -and $_.($M.Key) -ne '' -and ($_.Rendered -eq 'True' -or $M.Key -notmatch 'Frame|Thread|Gpu|Hitches') } |
		Select-Object -Last $Baseline | ForEach-Object { [double]::Parse($_.($M.Key), $Inv) })
	$Median = Get-Median $Past
	$Comparison[$M.Key] = $Median
	if ($M.Check -and $null -ne $Current -and $null -ne $Median -and $Past.Count -ge 3) {
		if ($Current -gt $Median * (1 + $Tolerance) -and ($Current - $Median) -ge $M.Floor) {
			$Regressions += '{0}: {1} {3} (median of the last {4} runs: {2} {3}, +{5:0}%)' -f $M.Label, (Format-Number $Current), (Format-Number $Median), $M.Unit, $Past.Count, (100 * ($Current - $Median) / $Median)
		}
	}
}

# Only a complete run joins the history, so one broken night doesn't skew the baseline.
if ($Problems.Count -eq 0) {
	$Row = [ordered]@{ Date = $Result.Date; Label = $Label; Commit = $Result.Commit; Rendered = $Rendered }
	foreach ($M in $Metrics) { $Row[$M.Key] = Format-Number $Result[$M.Key] }
	New-Item -ItemType Directory -Force (Split-Path $HistoryFile) | Out-Null
	[pscustomobject]$Row | Export-Csv $HistoryFile -Append -NoTypeInformation -Encoding ASCII
	$History += [pscustomobject]$Row
}

$Result.Regressions = $Regressions
$Result.Problems = $Problems
$Result | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $OutputDir 'perf.json') -Encoding ASCII
if ($Regressions.Count) { $Regressions | Set-Content (Join-Path $OutputDir 'REGRESSION') -Encoding ASCII }

# --- HTML report ----------------------------------------------------------------------------------------
# Jenkins serves archived files under a strict Content-Security-Policy: no scripts, no inline CSS. So
# the report is plain tables and SVG drawn with presentation attributes only.
function Get-Sparkline([object[]]$Values) {
	$Points = @($Values | Where-Object { $_ -ne $null -and $_ -ne '' } | ForEach-Object { [double]::Parse([string]$_, $Inv) })
	if ($Points.Count -lt 2) { return '' }
	$Min = ($Points | Measure-Object -Minimum).Minimum; $Max = ($Points | Measure-Object -Maximum).Maximum
	$Range = [Math]::Max($Max - $Min, 1e-9)
	$W = 240; $H = 36
	$Coords = for ($I = 0; $I -lt $Points.Count; $I++) {
		'{0},{1}' -f ($I * ($W - 4) / ($Points.Count - 1) + 2).ToString('0.#', $Inv), ($H - 3 - ($Points[$I] - $Min) / $Range * ($H - 6)).ToString('0.#', $Inv)
	}
	$Last = $Coords[-1].Split(',')
	return "<svg width=""$W"" height=""$H"" viewBox=""0 0 $W $H""><polyline points=""$($Coords -join ' ')"" fill=""none"" stroke=""#4a7bd0"" stroke-width=""1.5""/><circle cx=""$($Last[0])"" cy=""$($Last[1])"" r=""2.5"" fill=""#4a7bd0""/></svg>"
}
$Enc = { param($T) [Net.WebUtility]::HtmlEncode([string]$T) }
$Recent = @($History | Select-Object -Last 30)
$Html = New-Object Text.StringBuilder
[void]$Html.Append("<!DOCTYPE html><html><head><meta charset=""utf-8""><title>ChillFarmGame perf $(& $Enc $Label)</title></head><body>")
[void]$Html.Append("<h1>Perf test $(& $Enc $Label)</h1><p>$(& $Enc $Result.Date), commit $(& $Enc $Result.Commit), world $(& $Enc $Result.World), $Frames frames after generation$(if (-not $Rendered) { ', <b>not rendered (-nullrhi): frame numbers missing</b>' }).</p>")
if ($Problems.Count) { [void]$Html.Append('<h2>Problems</h2><ul>' + (($Problems | ForEach-Object { "<li>$(& $Enc $_)</li>" }) -join '') + '</ul>') }
if ($Regressions.Count) { [void]$Html.Append('<h2>Regressions</h2><ul>' + (($Regressions | ForEach-Object { "<li>$(& $Enc $_)</li>" }) -join '') + '</ul>') }
[void]$Html.Append("<table border=""1"" cellpadding=""4"" cellspacing=""0""><tr><th>Number</th><th>This run</th><th>Median of last $Baseline</th><th>Checked</th><th>Last $($Recent.Count) runs</th></tr>")
foreach ($M in $Metrics) {
	[void]$Html.Append("<tr><td>$(& $Enc $M.Label)</td><td align=""right"">$(Format-Number $Result[$M.Key]) $($M.Unit)</td><td align=""right"">$(Format-Number $Comparison[$M.Key])</td><td>$(if ($M.Check) { "&gt;$([int]($Tolerance * 100))%" } else { '' })</td><td>$(Get-Sparkline @($Recent | ForEach-Object { $_.($M.Key) }))</td></tr>")
}
[void]$Html.Append('</table>')
if ($Passes.Count) {
	[void]$Html.Append('<h2>Generation passes</h2><table border="1" cellpadding="4" cellspacing="0"><tr><th>Pass</th><th>Seconds</th></tr>')
	foreach ($Key in $Passes.Keys) { [void]$Html.Append("<tr><td>$(& $Enc $Key)</td><td align=""right"">$(Format-Number $Passes[$Key])</td></tr>") }
	[void]$Html.Append('</table>')
}
[void]$Html.Append('<p>Profile it: run the packaged game with <code>-trace=default</code> and open the .utrace in Unreal Insights; every generation pass is its own scope.</p></body></html>')
Set-Content (Join-Path $OutputDir 'report.html') $Html.ToString() -Encoding UTF8

# --- Summary --------------------------------------------------------------------------------------------
Write-Host ''
foreach ($M in $Metrics) {
	if ($null -ne $Result[$M.Key]) { Write-Host ('  {0,-28} {1,10} {2,-3} (recent median {3})' -f $M.Label, (Format-Number $Result[$M.Key]), $M.Unit, (Format-Number $Comparison[$M.Key])) }
}
Write-Host "  History: $HistoryFile ($($History.Count) runs)"
foreach ($R in $Regressions) { Write-Host "REGRESSION: $R" }
foreach ($P in $Problems) { Write-Host "PROBLEM: $P" }
if ($Problems.Count) { exit 1 }
exit 0
