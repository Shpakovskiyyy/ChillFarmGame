<#
.SYNOPSIS
  Runs named automation specs headless, without a model, and prints only the counts, spec notes and errors.

.DESCRIPTION
  Used after ue-build.ps1 in the Verification Command of Codex code briefs, and by hand.
  The report and full log go to Saved/TestReports/ue-spec/.

  Exit codes: 0 all passed, 1 a spec failed, 2 could not run (no report, no matching spec or timeout).

.EXAMPLE
  pwsh -NoProfile -File .claude/scripts/ue-spec.ps1 -Spec ChillFarmGame.World.Regions,ChillFarmGame.TileWorld.Generation
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string[]]$Spec,
    [int]$TimeoutMinutes = 15,
    [int]$MaxLines = 34,
    [string]$Engine = 'W:\Binary Unreal Engine\UE_5.8\Engine'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$project = Join-Path $root 'ChillFarmGame.uproject'
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
if (-not (Test-Path -LiteralPath $editor)) { Write-Output "STATUS: ERROR`nNo editor at $editor"; exit 2 }

# -File passes "A,B" as one string.
$names = @($Spec | ForEach-Object { $_ -split '[,+]' } | Where-Object { $_ })
$report = Join-Path $root ("Saved\TestReports\ue-spec\{0}" -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Force $report | Out-Null
$log = Join-Path $report 'spec.log'

$arguments = "`"$project`" -ExecCmds=`"Automation RunTests $($names -join '+');Quit`" -TestExit=`"Automation Test Queue Empty`"" +
    " -unattended -nullrhi -nosplash -ReportExportPath=`"$report`" -abslog=`"$log`""
$process = Start-Process -FilePath $editor -ArgumentList $arguments -PassThru -WindowStyle Hidden
if (-not $process.WaitForExit($TimeoutMinutes * 60 * 1000)) {
    $process.Kill($true)
    Write-Output "STATUS: ERROR`nTimed out after $TimeoutMinutes min. Log: $log"
    exit 2
}

$index = Join-Path $report 'index.json'
if (-not (Test-Path -LiteralPath $index)) { Write-Output "STATUS: ERROR`nNo report (editor exit $($process.ExitCode)). Log: $log"; exit 2 }
$result = Get-Content -LiteralPath $index -Raw | ConvertFrom-Json
$missing = @($names | Where-Object { $name = $_; -not @($result.tests | Where-Object { $_.fullTestPath.StartsWith($name) }).Count })
if ($missing.Count) { Write-Output "STATUS: ERROR`nNo tests ran for: $($missing -join ', '). Log: $log"; exit 2 }

# Spec notes carry the measured numbers, errors the failed checks.
$lines = @(foreach ($test in $result.tests) {
    foreach ($entry in $test.entries) {
        $type = $entry.event.type
        if ($type -eq 'Error') { "FAIL | $($test.testDisplayName) | $($entry.event.message)" }
        elseif ($type -eq 'Info') { "note | $($entry.event.message)" }
    }
}) | Select-Object -Unique

$passed = $result.succeeded + $result.succeededWithWarnings
$status = if ($result.failed -or $result.notRun) { 'FAIL' } else { 'PASS' }
# The counts go last: callers that keep only the tail of the output still see them.
$lines | Select-Object -First $MaxLines | Write-Output
if ($lines.Count -gt $MaxLines) { Write-Output "... $($lines.Count - $MaxLines) more lines in $index" }
Write-Output "STATUS: $status ($passed passed, $($result.failed) failed, $($result.notRun) not run)"
Write-Output "log: $log"
if ($status -eq 'PASS') { exit 0 }
exit 1
