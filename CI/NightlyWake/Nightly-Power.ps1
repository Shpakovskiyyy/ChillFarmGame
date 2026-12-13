<#
.SYNOPSIS
	Keeps the PC awake for the Jenkins nightly build, then puts it back the way it was (asleep or off).

	Run by the "ChillFarmGame Nightly Build Wake" scheduled task (Install-NightlyWake.ps1), as SYSTEM, a few
	minutes before the nightly build. It:
	  1. works out how the PC got here: woken from sleep, booted from off (BIOS RTC alarm), or already on;
	  2. holds the PC awake (Windows would put a timer-woken PC back to sleep after ~2 idle minutes);
	  3. waits for the nightly Jenkins build to start and finish (reads the build logs on disk, no login needed);
	  4. returns the PC to sleep / shuts it down, but only if it was asleep or off before, and nobody is using it.
	If the PC was already on, or someone is signed in and active, it never sleeps or shuts down.

	Log: %ProgramData%\ChillFarmGameCI\nightly-power.log
	Written for Windows PowerShell 5.1. Keep this file ASCII.
#>
param(
	# What to do after the build. Auto: back to sleep if it was asleep, shut down if it was off.
	[ValidateSet('Auto', 'Sleep', 'Hibernate', 'Shutdown')]
	[string]$ReturnTo = 'Auto',
	[string]$JobDir = (Join-Path $env:ProgramData 'Jenkins\.jenkins\jobs\ChillFarmGame'),
	# A wake or boot this recent counts as "the timer did it".
	[int]$WokeWithinMinutes = 15,
	# How long to wait for the nightly build to appear, and then to finish.
	[int]$StartTimeoutMinutes = 45,
	[int]$BuildTimeoutMinutes = 240,
	# An unlocked session with input in the last N minutes means someone is using the PC.
	[int]$UserIdleMinutes = 15,
	# Text in the build log that marks the nightly build (Run-CI.ps1 prints the BuildGraph target).
	[string]$TargetPattern = '-Target=Nightly',
	# Only builds started after this count; defaults to two minutes before this script started. For testing.
	[datetime]$BuildsSince = (Get-Date).AddMinutes(-2),
	# Log what would happen, never sleep or shut down.
	[switch]$DryRun,
	[string]$LogFile = (Join-Path $env:ProgramData 'ChillFarmGameCI\nightly-power.log')
)

$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force (Split-Path $LogFile) | Out-Null

function Write-Log([string]$Message) {
	$Line = '{0:yyyy-MM-dd HH:mm:ss} {1}' -f (Get-Date), $Message
	Write-Host $Line
	try { Add-Content -Path $LogFile -Value $Line } catch { }
}

# The task runs unattended, so an error nobody catches has to reach the log.
trap { Write-Log "Failed at line $($_.InvocationInfo.ScriptLineNumber): $_"; break }

# Jenkins keeps the log open while the build runs, so read it with sharing allowed.
function Read-SharedText([string]$Path) {
	try {
		$Stream = [IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
		try { return (New-Object IO.StreamReader($Stream)).ReadToEnd() } finally { $Stream.Dispose() }
	} catch { return '' }
}

Add-Type -Namespace CFG -Name Power -MemberDefinition @'
[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint esFlags);
[DllImport("powrprof.dll", SetLastError = true)] public static extern bool SetSuspendState(bool hibernate, bool forceCritical, bool disableWakeEvent);
'@
$ES_CONTINUOUS = [uint32]2147483648
$ES_SYSTEM_REQUIRED = [uint32]1

# --- 1. How did we get here? ----------------------------------------------------------------------------
$Now = Get-Date
$Window = New-TimeSpan -Minutes $WokeWithinMinutes
$Boot = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime
$ResumeEvent = Get-WinEvent -FilterHashtable @{ LogName = 'System'; ProviderName = 'Microsoft-Windows-Power-Troubleshooter'; Id = 1 } -MaxEvents 1 -ErrorAction SilentlyContinue
$Resume = if ($ResumeEvent) { $ResumeEvent.TimeCreated } else { [datetime]::MinValue }

if (($Now - $Boot) -lt $Window) { $PriorState = 'Off' }
elseif (($Now - $Resume) -lt $Window) { $PriorState = 'Asleep' }
else { $PriorState = 'On' }
Write-Log "Started. Booted $Boot, last resume $(if ($ResumeEvent) { $Resume } else { 'never' }) -> PC was $PriorState. DryRun=$DryRun"

# --- 2. Stay awake until we're done ---------------------------------------------------------------------
[void][CFG.Power]::SetThreadExecutionState($ES_CONTINUOUS -bor $ES_SYSTEM_REQUIRED)

# --- 3. Wait for the nightly build ----------------------------------------------------------------------
$BuildsDir = Join-Path $JobDir 'builds'
$Nightly = $null
$Deadline = (Get-Date).AddMinutes($StartTimeoutMinutes)
while (-not $Nightly -and (Get-Date) -lt $Deadline) {
	$Candidates = Get-ChildItem $BuildsDir -Directory -ErrorAction SilentlyContinue |
		Where-Object { $_.Name -match '^[0-9]+$' -and $_.CreationTime -gt $BuildsSince } |
		Sort-Object { [int]$_.Name }
	foreach ($Build in $Candidates) {
		if ((Read-SharedText (Join-Path $Build.FullName 'log')).Contains($TargetPattern)) { $Nightly = $Build; break }
	}
	if (-not $Nightly) { Start-Sleep -Seconds 30 }
}

if ($Nightly) {
	Write-Log "Nightly build #$($Nightly.Name) started; waiting for it to finish."
	$Log = Join-Path $Nightly.FullName 'log'
	$Deadline = (Get-Date).AddMinutes($BuildTimeoutMinutes)
	$Result = $null
	while (-not $Result -and (Get-Date) -lt $Deadline) {
		$Match = [regex]::Match((Read-SharedText $Log), '(?m)^Finished: (\w+)')
		if ($Match.Success) { $Result = $Match.Groups[1].Value } else { Start-Sleep -Seconds 30 }
	}
	if ($Result) { Write-Log "Nightly build #$($Nightly.Name) finished: $Result." }
	else { Write-Log "Nightly build #$($Nightly.Name) still running after $BuildTimeoutMinutes minutes; giving up waiting." }
} else {
	Write-Log "No nightly build started within $StartTimeoutMinutes minutes (is Jenkins running? is the job's nightly time later than this task?)."
}

# --- 4. Put the PC back ---------------------------------------------------------------------------------
if ($PriorState -eq 'On') {
	Write-Log 'The PC was already on before this task; leaving it on.'
	exit 0
}

# Someone using the PC: an Active session that isn't locked and had input recently.
$UserPresent = $false
$Locked = @(Get-Process LogonUI -ErrorAction SilentlyContinue | ForEach-Object { $_.SessionId })
# With nobody signed in, query writes "No User exists" to stderr. Under 'Stop', Windows PowerShell turns
# that redirected line into a terminating error and the script would end here without shutting down.
$ErrorActionPreference = 'Continue'
$Sessions = @(query user 2>$null | Select-Object -Skip 1)
$ErrorActionPreference = 'Stop'
if (-not $Sessions) { Write-Log 'Nobody is signed in.' }
foreach ($Line in $Sessions) {
	# USERNAME  SESSIONNAME  ID  STATE  IDLE TIME  LOGON TIME   (SESSIONNAME can be empty)
	$Match = [regex]::Match($Line, '\s(\d+)\s+(Active|Disc)\s+(\S+)\s')
	if (-not $Match.Success -or $Match.Groups[2].Value -ne 'Active') { continue }
	$SessionId = [int]$Match.Groups[1].Value
	$Idle = $Match.Groups[3].Value
	if ($Locked -contains $SessionId) { Write-Log "Session $SessionId is locked."; continue }
	# Idle time: 'none' or '.' = under a minute, 'M', 'H:MM', 'D+HH:MM'.
	$IdleMinutes = 0
	if ($Idle -match '^(\d+)\+(\d+):(\d+)$') { $IdleMinutes = [int]$Matches[1] * 1440 + [int]$Matches[2] * 60 + [int]$Matches[3] }
	elseif ($Idle -match '^(\d+):(\d+)$') { $IdleMinutes = [int]$Matches[1] * 60 + [int]$Matches[2] }
	elseif ($Idle -match '^\d+$') { $IdleMinutes = [int]$Idle }
	Write-Log "Session $SessionId is unlocked, idle $Idle."
	if ($IdleMinutes -lt $UserIdleMinutes) { $UserPresent = $true }
}
if ($UserPresent) {
	Write-Log 'Someone is using the PC; leaving it on.'
	exit 0
}

$Action = if ($ReturnTo -ne 'Auto') { $ReturnTo } elseif ($PriorState -eq 'Off') { 'Shutdown' } else { 'Sleep' }
if ($DryRun) {
	Write-Log "DryRun: would now $Action."
	exit 0
}

Write-Log "Done; going to $Action."
[void][CFG.Power]::SetThreadExecutionState($ES_CONTINUOUS)
switch ($Action) {
	# Five minutes' notice; 'shutdown /a' cancels it.
	'Shutdown' { & shutdown.exe /s /t 300 /c "ChillFarmGame nightly build finished. Shutting down in 5 minutes; run 'shutdown /a' to cancel." }
	# disableWakeEvent = false, so the next night's wake timer still works.
	'Sleep' { [void][CFG.Power]::SetSuspendState($false, $false, $false) }
	'Hibernate' { [void][CFG.Power]::SetSuspendState($true, $false, $false) }
}
