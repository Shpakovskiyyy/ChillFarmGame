<#
.SYNOPSIS
  Takes trees from model to game in one go: prepares, imports, gives the material and rim style, checks, takes pictures.

.DESCRIPTION
  Steps, stopping at the first that fails:
    1. -Glb only: the model becomes a game mesh (blender_prep.py prop).
    2. New or -Split: the crown is split into pads (blender_tree_pads.py).
    3. Unreal: MI_<Name> with its rim style from tools/tree_styles.json, then the import (ue_add_trees.py).
    4. The pad data is read back from Unreal and checked (blender_check_tree_pads.py).
    5. An offscreen game run photographs the farmer behind every tree (CFG.Player.ShowTree) into one sheet.
  Refuses to start while Unreal is open. Everything goes to Saved/TestReports/add-tree/<time>/.
  Exit codes: 0 pass, 1 a step failed, 2 could not start.

.EXAMPLE
  pwsh -NoProfile -File .claude/scripts/add-tree.ps1 -Names Maple -Glb W:\models\Maple.glb -Style broadleaf -Height 5
.EXAMPLE
  pwsh -NoProfile -File .claude/scripts/add-tree.ps1 -Names Oak,Spruce
.EXAMPLE
  pwsh -NoProfile -File .claude/scripts/add-tree.ps1 -StylesOnly                       # after editing the table
.EXAMPLE
  pwsh -NoProfile -File .claude/scripts/add-tree.ps1 -PicturesOnly -Names Oak,Spruce
#>
[CmdletBinding()]
param(
    [string[]]$Names = @(),
    [string]$Glb,
    [ValidateSet('plain', 'broadleaf', 'needles')][string]$Style,
    [double]$Height = 5.5,
    [int]$Triangles = 8000,
    [double]$Scale = 0.75,
    [switch]$Split,
    [switch]$StylesOnly,
    [switch]$PicturesOnly,
    [switch]$NoPictures,
    [string]$Tools = 'W:\Dev\Hunyuan3D-2',
    [string]$Blender = 'W:\Dev\Blender\blender.exe',
    [string]$Engine = 'W:\Binary Unreal Engine\UE_5.8\Engine'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$project = Join-Path $root 'ChillFarmGame.uproject'
$Names = @($Names | ForEach-Object { $_ -split '[,;]' } | Where-Object { $_ })   # -File passes a list as one string
$table = Join-Path $Tools 'tools\tree_styles.json'
$props = Join-Path $Tools 'outputs\ue\props'
$pads = Join-Path $Tools 'outputs\ue\props_pads'
$python = Join-Path $Tools '.venv\Scripts\python.exe'

function Stop-Run([string]$message, [int]$code = 2) {
    Write-Output "STATUS: $(if ($code -eq 2) { 'ERROR' } else { 'FAIL' })`n$message"
    exit $code
}

# Runs a program to its log. True when it exits with 0.
function Invoke-Step([string]$label, [string]$program, [string[]]$arguments) {
    $script:stepLog = Join-Path $runDir "$label.log"
    & $program @arguments *> $script:stepLog
    $passed = $LASTEXITCODE -eq 0
    Write-Output "$label`: $(if ($passed) { 'ok' } else { "FAILED (exit $LASTEXITCODE)" })"
    if (-not $passed) { Stop-Run "See $script:stepLog" 1 }
}

$bad = @($Names | Where-Object { $_ -notmatch '^[A-Za-z][A-Za-z0-9]*$' })
if ($bad.Count) { Stop-Run "Names are the part after SM_, letters and digits: $($bad -join ', ')" }
if (-not $Names.Count -and -not $StylesOnly) { Stop-Run 'Give -Names, or -StylesOnly.' }
if (($Glb -or $Style) -and $Names.Count -ne 1) { Stop-Run '-Glb and -Style go with exactly one name.' }
if ($Glb -and -not (Test-Path -LiteralPath $Glb -PathType Leaf)) { Stop-Run "No model at $Glb" }
$open = @(Get-Process UnrealEditor* -ErrorAction SilentlyContinue)
if ($open.Count) { Stop-Run "Close Unreal first (running: $(($open | ForEach-Object { "$($_.Name) $($_.Id)" }) -join ', '))." }

$runDir = Join-Path $root "Saved\TestReports\add-tree\$(Get-Date -Format 'yyyyMMdd-HHmmss')"
New-Item -ItemType Directory -Force $runDir | Out-Null

if ($Style) {
    $styles = Get-Content -Raw -LiteralPath $table | ConvertFrom-Json -AsHashtable
    if ($styles[$Names[0]] -ne $Style) {
        $styles[$Names[0]] = $Style
        $styles | ConvertTo-Json | Set-Content -LiteralPath $table
        Write-Output "table: $($Names[0]) is $Style"
    }
}

if (-not $StylesOnly -and -not $PicturesOnly) {
    if ($Glb) {
        Invoke-Step 'prepare' $Blender @('-b', '--python-exit-code', '1', '-P', "$Tools\tools\blender_prep.py", '--',
            'prop', (Resolve-Path -LiteralPath $Glb).Path, $props, 'Trees', $Names[0],
            '--fitted', '1', '--height', "$Height", '--tris', "$Triangles")
    }
    $toSplit = @($Names | Where-Object { $Glb -or $Split -or -not (Test-Path "$pads\Trees\SM_$_.json") })
    $missing = @($toSplit | Where-Object { -not (Test-Path "$props\Trees\SM_$_.blend") })
    if ($missing.Count) { Stop-Run "No prepared model for $($missing -join ', '): pass -Glb." 1 }
    if ($toSplit.Count) {
        Invoke-Step 'split' $Blender (@('-b', '--python-exit-code', '1', '-P', "$Tools\tools\blender_tree_pads.py", '--',
            "$props\Trees", $pads) + $toSplit)
    }
}

if (-not $PicturesOnly) {
    $log = Join-Path $runDir 'unreal.log'
    $env:TREE_NAMES = if ($StylesOnly) { '' } else { $Names -join ';' }
    $run = Start-Process "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" -PassThru -NoNewWindow -RedirectStandardOutput "$runDir\unreal.out" -ArgumentList (
        "`"$project`" -ExecutePythonScript=`"$($Tools -replace '\\', '/')/tools/ue_add_trees.py`" -EnablePlugins=PythonScriptPlugin " +
        "-nullrhi -unattended -nosplash -nosound -abslog=`"$log`"")
    $null = $run.Handle
    $minutes = 5 + $Names.Count
    if (-not $run.WaitForExit($minutes * 60000)) { $run.Kill($true); Stop-Run "Unreal timed out after $minutes min. See $log" 1 }
    # Only our own lines: an engine plugin logs Python errors of its own at startup.
    $lines = @(Select-String -LiteralPath $log -Pattern 'LogPython: \w+: \[(AddTrees|TreePads)\] ' |
        ForEach-Object { $_.Line -replace '^(\[[^\]]*\])+LogPython: ', '' } | Where-Object { $_ -notmatch '\] (Oak|Pine): meshes=' })
    $lines | Write-Output
    # The scripts say how much went right; an editor that died early says nothing.
    $done = if ($StylesOnly) { $lines -match 'styles right on (\d+) of \1 trees' } else { $lines -match "\] $($Names.Count) of $($Names.Count) trees imported" }
    if (($lines -match '^Error') -or -not $done) { Stop-Run "The Unreal step did not finish cleanly. See $log" 1 }
}

if (-not $StylesOnly -and -not $PicturesOnly) {
    Invoke-Step 'check' $Blender (@('-b', '--python-exit-code', '1', '-P', "$Tools\tools\blender_check_tree_pads.py", '--', $pads) + $Names)
    $checks = @(Select-String -LiteralPath $script:stepLog -Pattern '^\[check\]' | ForEach-Object Line)
    $checks | Write-Output
    if (-not ($checks -match "$($Names.Count) of $($Names.Count) trees pass")) { Stop-Run "Pad data is wrong. See $script:stepLog" 1 }
}

if ($Names.Count -and -not $NoPictures) {
    # The first tree waits for the world and for freshly changed shaders; the others only for the camera to settle.
    $at = 60
    $commands = @("24:CFG.Player.ShowTree $($Names[0]) $Scale", '26:CFG.Player.Zoom 4')
    foreach ($name in $Names) {
        $commands += "$($at - 6):CFG.Player.ShowTree $name $Scale", "$at`:HighResShot 1"
        $at += 8
    }
    $commands += "$($at - 4):quit"
    $shots = Join-Path $root 'Saved\Screenshots\WindowsEditor'
    $start = Get-Date
    $game = Start-Process "$Engine\Binaries\Win64\UnrealEditor.exe" -PassThru -ArgumentList (
        "`"$project`" /Game/ChillFarmGame/GenerationTest/GenerationTest -game -RenderOffScreen -ResX=1600 -ResY=900 -unattended " +
        "-nosplash -nosound -ExecCmds=`"CFG.Farming.DayLengthSeconds 600`" -CFGExecAfter=`"$($commands -join ';')`" -abslog=`"$runDir\game.log`"")
    if (-not $game.WaitForExit(($at + 240) * 1000)) { $game.Kill($true); Stop-Run "The game timed out. See $runDir\game.log" 1 }
    $shown = @(Select-String -LiteralPath "$runDir\game.log" -Pattern 'Farmer put behind SM_').Count
    $files = @(Get-ChildItem $shots -Filter *.png | Where-Object LastWriteTime -gt $start | Sort-Object LastWriteTime)
    if ($shown -ne $Names.Count + 1 -or $files.Count -ne $Names.Count) {
        Stop-Run "Wanted $($Names.Count) pictures, got $($files.Count); trees shown: $($shown - 1). See $runDir\game.log" 1
    }
    for ($i = 0; $i -lt $files.Count; $i++) { Move-Item -LiteralPath $files[$i].FullName (Join-Path $runDir "$($Names[$i]).png") }
    Invoke-Step 'pictures' $python (@("$Tools\tools\tree_sheet.py", $runDir) + $Names)
    Write-Output "sheet: $runDir\sheet.png"
}

Write-Output "STATUS: PASS`nlogs: $runDir"
exit 0
