<#
.SYNOPSIS
	Runs the ChillFarmGame build graph. The same entry point for a local run and for Jenkins.

.EXAMPLE
	powershell -ExecutionPolicy Bypass -File CI\Run-CI.ps1                 # compile, test, validate
	powershell -ExecutionPolicy Bypass -File CI\Run-CI.ps1 -Target Nightly # ... and package
	powershell -ExecutionPolicy Bypass -File CI\Run-CI.ps1 -Target "Run Tests" -TestFilter ChillFarmGame.Sky

	Results go to Saved\CI: Logs\ (UAT and editor logs), Tests\ (index.json, junit.xml), Package\ (nightly build).
	Written for Windows PowerShell 5.1, which is what the Jenkins service runs.
#>
param(
	# A BuildGraph node or aggregate: CI, Nightly, or a single node such as "Run Tests".
	[string]$Target = 'CI',
	# Engine root (the folder that holds Engine\). UE_ROOT overrides the default.
	[string]$EngineDir = '',
	# Automation test prefixes, joined with +. Empty: every test for Nightly; for anything else every
	# top-level group except the slow reports (see $SlowTestGroups).
	[string]$TestFilter = '',
	[ValidateSet('Development', 'Shipping')]
	[string]$Configuration = 'Development',
	# Print the graph's nodes without running them.
	[switch]$ListOnly
)

$ErrorActionPreference = 'Stop'

if (-not $EngineDir) { $EngineDir = $env:UE_ROOT }
if (-not $EngineDir) { $EngineDir = 'W:\Binary Unreal Engine\UE_5.8' }

$RunUAT = Join-Path $EngineDir 'Engine\Build\BatchFiles\RunUAT.bat'
if (-not (Test-Path $RunUAT)) { throw "RunUAT.bat not found under '$EngineDir'. Pass -EngineDir or set UE_ROOT." }

$ProjectDir = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ProjectFile = Join-Path $ProjectDir 'ChillFarmGame.uproject'
$OutputDir = Join-Path $ProjectDir 'Saved\CI'
$Script = Join-Path $PSScriptRoot 'ChillFarmGame.BuildGraph.xml'

# Groups that only produce statistics and take minutes (TerrainStats: ~4 of the ~6 test minutes).
# They run in the nightly build, not on every push.
$SlowTestGroups = @('ChillFarmGame.Reports')

if (-not $TestFilter) {
	if ($Target -eq 'Nightly') {
		$TestFilter = 'ChillFarmGame'
	} else {
		# Read the top-level groups from the test definitions, so a new group is picked up without editing this file.
		$Pattern = '(?:BEGIN_DEFINE_SPEC|IMPLEMENT_SIMPLE_AUTOMATION_TEST|IMPLEMENT_COMPLEX_AUTOMATION_TEST)\s*\(\s*\w+\s*,\s*"(ChillFarmGame\.[A-Za-z0-9_]+)'
		$Groups = Get-ChildItem (Join-Path $ProjectDir 'Source') -Recurse -Include *.cpp, *.h |
			Select-String -Pattern $Pattern -AllMatches |
			ForEach-Object { $_.Matches } | ForEach-Object { $_.Groups[1].Value } |
			Sort-Object -Unique | Where-Object { $SlowTestGroups -notcontains $_ }
		$TestFilter = ($Groups -join '+')
	}
}
Write-Host "Tests: $TestFilter"

New-Item -ItemType Directory -Force (Join-Path $OutputDir 'Logs') | Out-Null
# UAT writes its own logs here instead of into the engine folder.
$env:uebp_LogFolder = Join-Path $OutputDir 'Logs'

$UatArgs = @(
	'BuildGraph',
	"-Script=$Script",
	"-Target=$Target",
	"-set:ProjectFile=$ProjectFile",
	"-set:ProjectDir=$ProjectDir",
	"-set:OutputDir=$OutputDir",
	"-set:TestFilter=$TestFilter",
	"-set:Configuration=$Configuration",
	'-NoP4',
	'-utf8output'
)
if ($ListOnly) { $UatArgs += '-ListOnly' }

Write-Host "RunUAT $($UatArgs -join ' ')"
$Started = Get-Date
& $RunUAT @UatArgs
$Code = $LASTEXITCODE
Write-Host ("BuildGraph target '{0}' finished with exit code {1} in {2:hh\:mm\:ss}" -f $Target, $Code, ((Get-Date) - $Started))
exit $Code
