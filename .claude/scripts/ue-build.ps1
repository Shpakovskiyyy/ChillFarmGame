<#
.SYNOPSIS
  Builds the editor target without a model and prints only the errors.

.DESCRIPTION
  Used as the Verification Command of Codex code briefs, and by hand. The full log goes to Saved/TestReports/ue-build/.

  Exit codes: 0 built, 1 build failed, 2 could not start.

.EXAMPLE
  pwsh -NoProfile -File .claude/scripts/ue-build.ps1
  pwsh -NoProfile -File .claude/scripts/ue-build.ps1 -Target ChillFarmGame
#>
[CmdletBinding()]
param(
    [ValidateSet('ChillFarmGameEditor', 'ChillFarmGame')][string]$Target = 'ChillFarmGameEditor',
    [string]$Engine = 'W:\Binary Unreal Engine\UE_5.8\Engine'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$project = Join-Path $root 'ChillFarmGame.uproject'
$build = Join-Path $Engine 'Build\BatchFiles\Build.bat'
if (-not (Test-Path -LiteralPath $build)) { Write-Output "STATUS: ERROR`nNo build script at $build"; exit 2 }

$logDir = Join-Path $root 'Saved\TestReports\ue-build'
New-Item -ItemType Directory -Force $logDir | Out-Null
$log = Join-Path $logDir ("{0}-{1}.log" -f (Get-Date -Format 'yyyyMMdd-HHmmss'), $Target)

$arguments = @($Target, 'Win64', 'Development', "-Project=$project", '-WaitMutex')
if ($Target -like '*Editor') { $arguments += '-NoHotReloadFromIDE' }
& $build @arguments *> $log
$code = $LASTEXITCODE

if ($code -eq 0) { Write-Output "STATUS: PASS ($Target)`nlog: $log"; exit 0 }
Write-Output "STATUS: FAIL ($Target, exit $code)"
$errors = @(Select-String -LiteralPath $log -Pattern '(\berror\b[^:]*:|Fatal error|Unable to build)' | ForEach-Object { $_.Line.Trim() } | Select-Object -Unique)
if ($errors.Count) { $errors | Select-Object -First 25 | Write-Output }
else { Get-Content -LiteralPath $log -Tail 15 | Write-Output }
Write-Output "log: $log"
exit 1
