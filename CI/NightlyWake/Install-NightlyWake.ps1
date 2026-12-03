<#
.SYNOPSIS
	Sets up the PC to wake for the Jenkins nightly build and go back to sleep (or shut down) afterwards.
	Run once from an ADMIN PowerShell. See Docs/CI.md, "Nightly build while the PC sleeps".

	- copies Nightly-Power.ps1 to %ProgramData%\ChillFarmGameCI (only Administrators and SYSTEM can change it,
	  since a SYSTEM task runs it);
	- turns on "Allow wake timers" in the active power plan, on mains and battery;
	- registers the "ChillFarmGame Nightly Build Wake" task: daily at -At, as SYSTEM, allowed to wake the PC.
	  It doesn't run late: a missed 03:20 is skipped, never run in the morning.

.EXAMPLE
	.\Install-NightlyWake.ps1                      # wake at 03:20 for the 03:30 nightly
	.\Install-NightlyWake.ps1 -ReturnTo Hibernate  # hibernate afterwards instead of sleeping
	.\Install-NightlyWake.ps1 -Uninstall           # remove the task (wake timers stay on)
#>
param(
	# Ten minutes before the job's nightly time (Jenkins job > Configure > Build periodically shows it).
	[string]$At = '03:20',
	[ValidateSet('Auto', 'Sleep', 'Hibernate', 'Shutdown')]
	[string]$ReturnTo = 'Auto',
	[switch]$Uninstall
)

$ErrorActionPreference = 'Stop'
$TaskName = 'ChillFarmGame Nightly Build Wake'
$Dir = Join-Path $env:ProgramData 'ChillFarmGameCI'

$Admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $Admin) { throw "Run this from an admin PowerShell (Run as administrator). Nothing changed." }

if ($Uninstall) {
	Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false -ErrorAction SilentlyContinue
	Write-Host "Removed the '$TaskName' task. Wake timers in the power plan are left on; turn them off in Power Options if you like."
	exit 0
}

# The script runs as SYSTEM, so ordinary users must not be able to change it.
New-Item -ItemType Directory -Force $Dir | Out-Null
& icacls.exe $Dir /inheritance:r /grant:r '*S-1-5-18:(OI)(CI)F' '*S-1-5-32-544:(OI)(CI)F' '*S-1-5-32-545:(OI)(CI)RX' | Out-Null
Copy-Item (Join-Path $PSScriptRoot 'Nightly-Power.ps1') $Dir -Force

# Allow wake timers (RTCWAKE: 1 = enable) on mains and battery, in the active plan.
& powercfg.exe /setacvalueindex SCHEME_CURRENT SUB_SLEEP RTCWAKE 1
& powercfg.exe /setdcvalueindex SCHEME_CURRENT SUB_SLEEP RTCWAKE 1
& powercfg.exe /setactive SCHEME_CURRENT

$Action = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument ('-NoProfile -ExecutionPolicy Bypass -File "{0}" -ReturnTo {1}' -f (Join-Path $Dir 'Nightly-Power.ps1'), $ReturnTo)
$Trigger = New-ScheduledTaskTrigger -Daily -At $At
$Settings = New-ScheduledTaskSettingsSet -WakeToRun -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -DontStopOnIdleEnd `
	-ExecutionTimeLimit (New-TimeSpan -Hours 5) -MultipleInstances IgnoreNew
$Principal = New-ScheduledTaskPrincipal -UserId 'SYSTEM' -LogonType ServiceAccount -RunLevel Highest
Register-ScheduledTask -TaskName $TaskName -Action $Action -Trigger $Trigger -Settings $Settings -Principal $Principal -Force | Out-Null

$Task = Get-ScheduledTask -TaskName $TaskName
Write-Host "Registered '$TaskName': daily at $At, wakes the PC: $($Task.Settings.WakeToRun), runs late if missed: $($Task.Settings.StartWhenAvailable)."
Write-Host ("Wake timers: AC {0}, DC {1} (1 = on)." -f `
	((& powercfg.exe /q SCHEME_CURRENT SUB_SLEEP RTCWAKE | Select-String 'Current AC Power Setting Index') -replace '.*: ', ''),
	((& powercfg.exe /q SCHEME_CURRENT SUB_SLEEP RTCWAKE | Select-String 'Current DC Power Setting Index') -replace '.*: ', ''))
Write-Host "Log after each night: $Dir\nightly-power.log"
