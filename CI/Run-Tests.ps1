<#
.SYNOPSIS
	Runs the automation tests in a headless editor and writes a JUnit report for Jenkins.

	The editor's exit code doesn't say whether tests passed, so this reads the JSON report
	(-ReportExportPath) instead. Exits 1 when a test fails, none ran, or the report is missing.
	Called by the "Run Tests" node in ChillFarmGame.BuildGraph.xml; can be run on its own too.
#>
param(
	[Parameter(Mandatory)] [string]$EditorCmd,
	[Parameter(Mandatory)] [string]$ProjectFile,
	[string]$Filter = 'ChillFarmGame',
	[Parameter(Mandatory)] [string]$OutputDir
)

$ErrorActionPreference = 'Stop'

if (Test-Path $OutputDir) { Remove-Item $OutputDir -Recurse -Force }
New-Item -ItemType Directory -Force $OutputDir | Out-Null
$LogFile = Join-Path $OutputDir 'Editor.log'

$EditorArgs = @(
	"`"$ProjectFile`"",
	"-ExecCmds=`"Automation RunTests $Filter`"",
	'-TestExit="Automation Test Queue Empty"',
	"-ReportExportPath=`"$OutputDir`"",
	"-abslog=`"$LogFile`"",
	'-unattended', '-nopause', '-nosplash', '-nullrhi', '-nosound', '-nop4',
	'-stdout', '-FullStdOutLogOutput', '-utf8output'
)

Write-Host "Running tests '$Filter'"
$Process = Start-Process -FilePath $EditorCmd -ArgumentList $EditorArgs -NoNewWindow -Wait -PassThru
Write-Host "Editor exited with code $($Process.ExitCode)"

$IndexFile = Join-Path $OutputDir 'index.json'
if (-not (Test-Path $IndexFile)) {
	Write-Host "ERROR: no test report at $IndexFile (the editor probably crashed or failed to start; see $LogFile)"
	exit 1
}

# The report is UTF-8 with a BOM; Windows PowerShell 5.1 needs the encoding spelled out.
$Report = Get-Content $IndexFile -Raw -Encoding UTF8 | ConvertFrom-Json

function Get-XmlText([string]$Text) {
	if ($null -eq $Text) { return '' }
	# Drop the control characters XML 1.0 can't hold, then escape.
	$Clean = [regex]::Replace($Text, '[\x00-\x08\x0B\x0C\x0E-\x1F]', '')
	return [System.Security.SecurityElement]::Escape($Clean)
}

$Tests = @($Report.tests)
$Failed = @($Tests | Where-Object { $_.state -eq 'Fail' })
$Skipped = @($Tests | Where-Object { $_.state -ne 'Success' -and $_.state -ne 'Fail' })

$Xml = New-Object System.Text.StringBuilder
[void]$Xml.AppendLine('<?xml version="1.0" encoding="UTF-8"?>')
[void]$Xml.AppendLine(('<testsuites tests="{0}" failures="{1}" skipped="{2}" time="{3}">' -f $Tests.Count, $Failed.Count, $Skipped.Count, $Report.totalDuration))
[void]$Xml.AppendLine(('  <testsuite name="{0}" tests="{1}" failures="{2}" skipped="{3}" time="{4}">' -f (Get-XmlText $Filter), $Tests.Count, $Failed.Count, $Skipped.Count, $Report.totalDuration))
foreach ($Test in $Tests) {
	# fullTestPath "ChillFarmGame.Sky.Wind.Some case": class = everything before the last dot.
	$Path = [string]$Test.fullTestPath
	$Dot = $Path.LastIndexOf('.')
	$ClassName = if ($Dot -gt 0) { $Path.Substring(0, $Dot) } else { $Path }
	$Name = if ($Dot -gt 0) { $Path.Substring($Dot + 1) } else { $Path }
	$Time = if ($Test.PSObject.Properties['duration']) { $Test.duration } else { 0 }
	[void]$Xml.Append(('    <testcase classname="{0}" name="{1}" time="{2}"' -f (Get-XmlText $ClassName), (Get-XmlText $Name), $Time))

	$Errors = @($Test.entries | Where-Object { $_.event.type -eq 'Error' } | ForEach-Object { $_.event.message })
	$Warnings = @($Test.entries | Where-Object { $_.event.type -eq 'Warning' } | ForEach-Object { $_.event.message })

	if ($Test.state -eq 'Success' -and $Warnings.Count -eq 0) {
		[void]$Xml.AppendLine(' />')
		continue
	}
	[void]$Xml.AppendLine('>')
	if ($Test.state -eq 'Fail') {
		$First = if ($Errors.Count -gt 0) { $Errors[0] } else { 'Failed' }
		[void]$Xml.AppendLine(('      <failure message="{0}">{1}</failure>' -f (Get-XmlText $First), (Get-XmlText ($Errors -join "`n"))))
	} elseif ($Test.state -ne 'Success') {
		[void]$Xml.AppendLine(('      <skipped message="{0}" />' -f (Get-XmlText $Test.state)))
	}
	if ($Warnings.Count -gt 0) {
		[void]$Xml.AppendLine(('      <system-out>{0}</system-out>' -f (Get-XmlText (($Warnings | ForEach-Object { "Warning: $_" }) -join "`n"))))
	}
	[void]$Xml.AppendLine('    </testcase>')
}
[void]$Xml.AppendLine('  </testsuite>')
[void]$Xml.AppendLine('</testsuites>')
[System.IO.File]::WriteAllText((Join-Path $OutputDir 'junit.xml'), $Xml.ToString(), (New-Object System.Text.UTF8Encoding($false)))

Write-Host ("Tests: {0} run, {1} passed, {2} failed, {3} not run" -f $Tests.Count, ($Report.succeeded + $Report.succeededWithWarnings), $Failed.Count, $Skipped.Count)
foreach ($Test in $Failed) {
	Write-Host "  FAILED $($Test.fullTestPath)"
	$Test.entries | Where-Object { $_.event.type -eq 'Error' } | Select-Object -First 3 | ForEach-Object { Write-Host "    $($_.event.message)" }
}

if ($Tests.Count -eq 0) { Write-Host "ERROR: no tests matched '$Filter'"; exit 1 }
if ($Failed.Count -gt 0) { exit 1 }
exit 0
