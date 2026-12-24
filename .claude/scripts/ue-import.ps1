<#
.SYNOPSIS
  Runs a finished Unreal Python import script headless, without a model, and prints only the lines that matter.

.DESCRIPTION
  The script runs in the pythonscript commandlet, so it must not need editor subsystems. It saves assets itself.
  -InEditor runs it in the full editor instead (no window), for scripts that do need them, such as importing LODs.
  Such a script must quit the editor itself, and has to report something or the run counts as failed.
  Refuses to start while an Unreal editor is open, because saving then fails silently.
  The full log goes to Saved/TestReports/ue-import/.

  Exit codes: 0 pass, 1 the editor or the Python script failed, 2 could not start or timed out.

.EXAMPLE
  pwsh -NoProfile -File .claude/scripts/ue-import.ps1 -Script W:\Dev\Hunyuan3D-2\tools\ue_import_modular_farmers.py
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Script,
    [switch]$InEditor,
    [int]$TimeoutMinutes = 8,
    [string]$Engine = 'W:\Binary Unreal Engine\UE_5.8\Engine',
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
$maxLines = 40

function Stop-Run([string]$message) { Write-Output "STATUS: ERROR`n$message"; exit 2 }

$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$project = Join-Path $root 'ChillFarmGame.uproject'
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
if (-not (Test-Path -LiteralPath $Script -PathType Leaf)) { Stop-Run "No script at $Script" }
if (-not (Test-Path -LiteralPath $editor)) { Stop-Run "No editor at $editor" }
$scriptPath = (Resolve-Path -LiteralPath $Script).Path
if ($scriptPath -match '\s') { Stop-Run "The commandlet cannot take a script path with spaces: $scriptPath" }

$runDir = Join-Path $root ("Saved\TestReports\ue-import\{0}-{1}" -f (Get-Date -Format 'yyyyMMdd-HHmmss'),
    [IO.Path]::GetFileNameWithoutExtension($scriptPath))
$log = Join-Path $runDir 'editor.log'
$mode = if ($InEditor) { "-ExecutePythonScript=$scriptPath -nullrhi" } else { "-run=pythonscript -script=$scriptPath" }
$arguments = "`"$project`" -EnablePlugins=PythonScriptPlugin $mode " +
    "-unattended -nopause -nosplash -nosound -nop4 -abslog=`"$log`""

if ($DryRun) { Write-Output "`"$editor`" $arguments"; exit 0 }
$open = @(Get-Process UnrealEditor* -ErrorAction SilentlyContinue)
if ($open.Count) { Stop-Run "Close Unreal first (running: $(($open | ForEach-Object { "$($_.Name) $($_.Id)" }) -join ', '))." }

New-Item -ItemType Directory -Force $runDir | Out-Null
$process = Start-Process -FilePath $editor -ArgumentList $arguments -PassThru -NoNewWindow `
    -RedirectStandardOutput (Join-Path $runDir 'stdout.log')
$null = $process.Handle   # without it ExitCode stays empty
if (-not $process.WaitForExit($TimeoutMinutes * 60 * 1000)) {
    $process.Kill($true)
    Stop-Run "Timed out after $TimeoutMinutes min. Log: $log"
}
if (-not (Test-Path -LiteralPath $log)) { Stop-Run "The editor wrote no log (exit $($process.ExitCode)). See $runDir" }

# The scripts report through unreal.log_warning, the only Python output a commandlet shows.
$python = @(Select-String -LiteralPath $log -Pattern '^(\[[^\]]*\])*LogPython: (Warning|Error)' |ForEach-Object { $_.Line -replace '^(\[[^\]]*\])+', '' })
$failures = @($python | Where-Object { $_ -match 'LogPython: Error' })
$engineErrors = @(Select-String -LiteralPath $log -Pattern '^(\[[^\]]*\])*Log(?!Python)\w+: Error:|Fatal error' |
    ForEach-Object { $_.Line -replace '^(\[[^\]]*\])+', '' })
# In the editor a script that never ran leaves no error behind, only silence.
$passed = $process.ExitCode -eq 0 -and -not $failures.Count -and (-not $InEditor -or $python.Count)

Write-Output "STATUS: $(if ($passed) { 'PASS' } else { 'FAIL' }) (editor exit $($process.ExitCode))"
if ($failures.Count) { $failures | Select-Object -First $maxLines | Write-Output }
else { $python | Select-Object -Last $maxLines | Write-Output }
if ($engineErrors.Count) {
    Write-Output "engine errors: $($engineErrors.Count)"
    $engineErrors | Select-Object -First 5 | Write-Output
}
$changed = @(git -C $root status --porcelain -- Content Config .gitignore)
Write-Output "uncommitted in Content, Config, .gitignore: $($changed.Count)"
$changed | Select-Object -First 20 | Write-Output
Write-Output "log: $log"
exit $(if ($passed) { 0 } else { 1 })
