<#
.SYNOPSIS
  Deterministic bridge from Claude to the Codex CLI: no LLM tokens on the Claude side.

.DESCRIPTION
  Draft mode (-Task): reads .claude/handoff/<ID>/BRIEF.md and runs `codex exec` with Art/Generated/<ID>/
  as its only writable folder, then (without any LLM) runs the brief's Verification Command, checks that
  only Target Files changed, and retries Codex once if verification fails.
  -FixNotes sends one correction round to Codex for an existing draft. -VerifyOnly re-runs verification.

  Read-only modes: -Review reviews the uncommitted changes (or <Base>...HEAD with -Base);
  -Ask answers one analysis question. Codex cannot write anything in either.

  Codex's chatter goes to .claude/handoff/runs/<run>/, stdout is a short summary for the orchestrator.

  Exit codes: 0 pass, 1 verification failed, 2 brief/codex error or timeout,
              3 verification passed but sandbox files outside Target Files changed.

.EXAMPLE
  pwsh -NoProfile -File .claude/scripts/run-codex.ps1 -Task T-008
  pwsh -NoProfile -File .claude/scripts/run-codex.ps1 -Task T-008 -FixNotes "Hat brim clips the ears in the side view."
  pwsh -NoProfile -File .claude/scripts/run-codex.ps1 -Review -Focus "replication and lifetime bugs"
  pwsh -NoProfile -File .claude/scripts/run-codex.ps1 -Ask "Which classes still hard-reference assets?"
#>
[CmdletBinding(DefaultParameterSetName = 'Draft')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Draft')][ValidatePattern('^T-\d+$')][string]$Task,
    [Parameter(ParameterSetName = 'Draft')][switch]$ParseOnly,
    [Parameter(ParameterSetName = 'Draft')][switch]$VerifyOnly,
    [Parameter(ParameterSetName = 'Draft')][switch]$NoRetry,
    [Parameter(ParameterSetName = 'Draft')][string]$FixNotes,

    [Parameter(Mandatory, ParameterSetName = 'Review')][switch]$Review,
    [Parameter(ParameterSetName = 'Review')][string]$Base,
    [Parameter(ParameterSetName = 'Review')][string]$Focus,

    [Parameter(Mandatory, ParameterSetName = 'Ask')][string]$Ask,

    [Parameter(ParameterSetName = 'Review')][Parameter(ParameterSetName = 'Ask')][string]$Model = 'gpt-6.2-sol',
    [Parameter(ParameterSetName = 'Review')][Parameter(ParameterSetName = 'Ask')]
    [ValidateSet('low', 'medium', 'high', 'xhigh', 'max')][string]$Effort = 'medium',
    [Parameter(ParameterSetName = 'Review')][Parameter(ParameterSetName = 'Ask')][int]$TimeoutMinutes = 15
)

$ErrorActionPreference = 'Stop'
$root = (git rev-parse --show-toplevel).Trim()
Set-Location $root
$handoff = Join-Path $root '.claude/handoff'
$mode = $PSCmdlet.ParameterSetName
$maxVerifyLines = 30

function Fail([int]$code, [string]$msg) { Write-Output "STATUS: ERROR`n$msg"; exit $code }

function New-RunDir([string]$name) {
    $dir = Join-Path $handoff ("runs/{0}-{1}" -f (Get-Date -Format 'yyyyMMdd-HHmmss'), $name)
    New-Item -ItemType Directory -Force $dir | Out-Null
    $dir
}

function Invoke-Codex([string]$prompt, [string]$tag, [string]$sandboxMode, [string]$workDir) {
    $promptFile = Join-Path $runDir "prompt-$tag.md"
    Set-Content -LiteralPath $promptFile -Value $prompt -Encoding utf8
    $codexArgs = @('exec', '-m', $Model, '-c', "model_reasoning_effort=$Effort",
        '-s', $sandboxMode, '-C', $workDir, '--ephemeral', '--color', 'never',
        '-o', (Join-Path $runDir "last-message-$tag.md"), '-')
    $p = Start-Process -FilePath 'codex' -ArgumentList $codexArgs -NoNewWindow -PassThru `
        -RedirectStandardInput $promptFile `
        -RedirectStandardOutput (Join-Path $runDir "codex-$tag.log") `
        -RedirectStandardError (Join-Path $runDir "codex-$tag.err.log")
    if (-not $p.WaitForExit($TimeoutMinutes * 60 * 1000)) {
        $p.Kill($true)
        return 'timeout'
    }
    $p.ExitCode
}

# ---------- read-only modes ----------
if ($mode -ne 'Draft') {
    $runDir = New-RunDir $mode.ToLower()
    $common = @"
You are a read-only second pair of eyes for ChillFarmGame (Unreal Engine 5.8, C++). Claude Code owns the engineering and will verify what you report.
Do not edit anything, build, run Unreal or change git state. Read only what you need.
"@
    if ($mode -eq 'Review') {
        $scope = if ($Base) { "the diff of: git diff $Base...HEAD" } else { 'the uncommitted changes (git status --porcelain, git diff HEAD, and new untracked source files)' }
        $prompt = @"
$common
Review $scope. Ignore binary assets and Art/Generated/.
$(if ($Focus) { "Focus: $Focus" })
Report only real defects you can point to: bugs, crashes, lifetime/GC and replication mistakes, broken project conventions. No style remarks, no praise.
Reply with at most 10 lines, most severe first, each: <high|medium|low> | <file>:<line> | <problem and concrete failure> | <fix>
If there is nothing, reply exactly: NO FINDINGS
"@
    }
    else {
        $prompt = "$common`nQuestion: $Ask`nAnswer in at most 30 lines, with file:line references. Say what you did not check."
    }
    $exit = Invoke-Codex $prompt 'a1' 'read-only' $root
    if ($exit -eq 'timeout') { Fail 2 "Codex timed out after $TimeoutMinutes min. Logs: $runDir" }
    $answer = Join-Path $runDir 'last-message-a1.md'
    if ($exit -ne 0 -or -not (Test-Path $answer)) { Fail 2 "Codex failed (exit $exit). Logs: $runDir" }
    Write-Output "STATUS: OK ($($mode.ToLower()), $Model/$Effort)"
    Get-Content $answer -TotalCount 40 | Write-Output
    Write-Output "full answer: $($answer | Resolve-Path -Relative)"
    exit 0
}

# ---------- parse the brief ----------
$brief = Join-Path $handoff "$Task/BRIEF.md"
$sandbox = "Art/Generated/$Task/"
$sandboxAbs = Join-Path $root $sandbox
$resultPath = Join-Path $sandboxAbs 'RESULT.md'
if (-not (Test-Path $brief)) { Fail 2 "No brief at .claude/handoff/$Task/BRIEF.md" }
$text = Get-Content $brief -Raw

function Get-Section([string]$heading) {
    # Body of a '## <heading>...' section up to the next '## '.
    $m = [regex]::Match($text, "(?ms)^##\s+$([regex]::Escape($heading))[^\r\n]*\r?\n(.*?)(?=^##\s|\z)")
    if ($m.Success) { $m.Groups[1].Value } else { $null }
}
function Get-Field([string]$section, [string]$name) {
    $m = [regex]::Match($section, "(?m)^\s*-\s*$name\s*:\s*(\S+)")
    if ($m.Success) { $m.Groups[1].Value.Trim() } else { $null }
}

$cfg = Get-Section 'Codex Execution Config'
if (-not $cfg) { Fail 2 "BRIEF has no '## Codex Execution Config' section." }
$Model = Get-Field $cfg 'model'
$Effort = Get-Field $cfg 'effort'
$timeoutRaw = (Get-Field $cfg 'timeout_minutes') ?? '20'
$TimeoutMinutes = if ($timeoutRaw -match '^\d+$') { [int]$timeoutRaw } else { 20 }
if (-not $Model -or $Model -match '[<>|]') { Fail 2 "BRIEF model is missing or still a placeholder: '$Model'." }
if ($Effort -notin 'low', 'medium', 'high', 'xhigh', 'max') { Fail 2 "BRIEF effort must be low|medium|high|xhigh|max, got '$Effort'." }

$targets = @(((Get-Section 'Target Files') ?? '') -split "\r?\n" |
    Where-Object { $_ -match '^\s*-\s+(\S.*)$' } |
    ForEach-Object { ($Matches[1].Trim() -replace '\\', '/').Trim('`') })
if ($targets.Count -eq 0 -or ($targets | Where-Object { $_ -match '[<>]' })) { Fail 2 "BRIEF Target Files are missing or still placeholders." }
$outside = @($targets | Where-Object { -not $_.StartsWith($sandbox) -or $_ -match '\.\.' })
if ($outside.Count) { Fail 2 "Target Files outside $sandbox are not allowed for Codex: $($outside -join ', ')." }

$verifyMatch = [regex]::Match(((Get-Section 'Verification Command') ?? ''), '(?ms)```(?:powershell|pwsh|ps1)?\s*\r?\n(.*?)```')
$verify = if ($verifyMatch.Success) { $verifyMatch.Groups[1].Value.Trim() } else { '' }
if (-not $verify) { Fail 2 "BRIEF has no Verification Command code block." }
$verifyLines = @($verify -split "\r?\n" | Where-Object { $_.Trim() -and -not $_.Trim().StartsWith('#') }).Count
if ($verifyLines -gt $maxVerifyLines) { Fail 2 "Verification Command is $verifyLines lines (max $maxVerifyLines). Use .claude/scripts/check_images.py or a check script Codex writes in the sandbox." }

if ($ParseOnly) {
    Write-Output "task=$Task model=$Model effort=$Effort timeout=${TimeoutMinutes}m verify_lines=$verifyLines"
    Write-Output "targets: $($targets -join ', ')"
    Write-Output "verify:`n$verify"
    exit 0
}

# ---------- helpers ----------
$runDir = New-RunDir $Task
New-Item -ItemType Directory -Force $sandboxAbs | Out-Null

function Get-SandboxSnapshot {
    # Read from disk, not git: generated art is git-ignored.
    $snap = @{}
    Get-ChildItem -LiteralPath $sandboxAbs -Recurse -File -Force | ForEach-Object {
        $rel = [IO.Path]::GetRelativePath($root, $_.FullName) -replace '\\', '/'
        $snap[$rel] = "$($_.Length):$($_.LastWriteTimeUtc.Ticks)"
    }
    $snap
}

function Get-RepoSnapshot {
    # path -> blob hash for changed/untracked paths outside this task's sandbox.
    $raw = git -c core.quotepath=off status --porcelain=v1 -uall -z
    $entries = ($raw -join "`0") -split "`0" | Where-Object { $_ }
    $snap = @{}
    for ($i = 0; $i -lt $entries.Count; $i++) {
        $e = $entries[$i]
        $p = $e.Substring(3)
        if ($e[0] -in 'R', 'C') { $i++ }   # rename/copy: next entry is the source path
        if ($p.StartsWith($sandbox) -or $p -like '.claude/handoff/*') { continue }
        $snap[$p] = if (Test-Path -LiteralPath $p -PathType Leaf) { (git hash-object -- $p).Trim() } else { '<deleted>' }
    }
    $snap
}

function Get-Changed($before, $after) {
    @(@($after.Keys | Where-Object { $before[$_] -ne $after[$_] }) +
      @($before.Keys | Where-Object { -not $after.ContainsKey($_) }) | Sort-Object -Unique)
}

function Test-IsTarget([string]$path) {
    if ($path -eq "${sandbox}RESULT.md" -or $path -like '*__pycache__/*') { return $true }
    foreach ($t in $targets) {
        if ($path -like $t) { return $true }
        if ($t.EndsWith('/') -and $path.StartsWith($t)) { return $true }
    }
    $false
}

function Invoke-Verify([string]$tag) {
    $vFile = Join-Path $runDir 'verify.ps1'
    $vLog = Join-Path $runDir "verify-$tag.log"
    # A failing native command (python, blender) stops the script with a non-zero exit.
    Set-Content -LiteralPath $vFile -Value "`$ErrorActionPreference = 'Stop'`n`$PSNativeCommandUseErrorActionPreference = `$true`n`$env:PYTHONPYCACHEPREFIX = '$runDir'`nSet-Location '$root'`n$verify`nexit 0" -Encoding utf8
    & pwsh -NoProfile -NonInteractive -File $vFile *> $vLog
    @{ Code = $LASTEXITCODE; Log = $vLog }
}

if ($VerifyOnly) {
    $v = Invoke-Verify 'local'
    if ($v.Code -eq 0) { Write-Output "VERIFY: PASS"; exit 0 }
    Write-Output "VERIFY: FAIL (exit $($v.Code))"
    Get-Content $v.Log -Tail 15 | Write-Output
    exit 1
}

$rules = @"
You are a sandboxed asset and draft worker for an Unreal Engine 5.8 game (ChillFarmGame).
The repository root is $root. Your working directory is $root/$sandbox and it is the only place you can write.
Read $root/.claude/handoff/$Task/BRIEF.md in full and carry it out. Paths in the brief are relative to the repository root.
Rules:
- Create or modify ONLY the paths listed under 'Target Files', plus RESULT.md in your working directory.
- Do not commit, stash, switch branches or otherwise change git state.
- Do not build, cook or run the Unreal project or its automation specs. Blender is at W:\Dev\Blender\blender.exe (use -b for headless).
- If Python cannot import PIL, add W:\Dev\_codex_pylib to PYTHONPATH.
- Before finishing, run the brief's Verification Command from the repository root and fix failures.
- Finally write $root/${sandbox}RESULT.md following $root/.claude/handoff/RESULT.template.md. Keep it short.
"@

# ---------- run ----------
$repoBefore = Get-RepoSnapshot
$before = Get-SandboxSnapshot
Remove-Item -LiteralPath $resultPath -ErrorAction SilentlyContinue
$started = Get-Date

$prompt = $rules
if ($FixNotes) {
    $prompt += "`nA draft already exists in your working directory. Do not start over: apply only these corrections, then re-verify.`n$FixNotes"
    $NoRetry = $true
}

$exit = Invoke-Codex $prompt 'a1' 'workspace-write' $sandboxAbs
if ($exit -eq 'timeout') { Fail 2 "Codex timed out after $TimeoutMinutes min. Logs: $runDir" }
if ($exit -ne 0 -and -not (Test-Path $resultPath)) { Fail 2 "Codex failed (exit $exit). Logs: $runDir" }
$v = Invoke-Verify 'a1'
$attempts = 1

if ($v.Code -ne 0 -and -not $NoRetry) {
    $tail = (Get-Content $v.Log -Tail 40) -join "`n"
    $retryPrompt = "$rules`nYour previous attempt FAILED the Verification Command (exit $($v.Code)). Last output:`n``````n$tail`n``````n" +
        "Fix the cause, re-run the verification, and rewrite RESULT.md."
    $exit = Invoke-Codex $retryPrompt 'a2' 'workspace-write' $sandboxAbs
    if ($exit -eq 'timeout') { Fail 2 "Codex retry timed out after $TimeoutMinutes min. Logs: $runDir" }
    $v = Invoke-Verify 'a2'
    $attempts = 2
}

# ---------- scope check ----------
$changed = Get-Changed $before (Get-SandboxSnapshot)
$inScope = @($changed | Where-Object { (Test-IsTarget $_) -and $_ -notlike '*__pycache__/*' })
$outOfScope = @($changed | Where-Object { -not (Test-IsTarget $_) })
$elsewhere = Get-Changed $repoBefore (Get-RepoSnapshot)

# ---------- summary ----------
$resultStatus = if (Test-Path $resultPath) {
    ([regex]::Match((Get-Content $resultPath -Raw), '(?ms)^##\s+Status\s*\r?\n\s*(\S+)')).Groups[1].Value
} else { 'MISSING' }

$status = if ($v.Code -ne 0) { 'VERIFY_FAILED' } elseif ($outOfScope.Count) { 'OUT_OF_SCOPE' } else { 'PASS' }
$code = @{ PASS = 0; VERIFY_FAILED = 1; OUT_OF_SCOPE = 3 }[$status]
$mins = [math]::Round(((Get-Date) - $started).TotalMinutes, 1)

$summary = @(
    "STATUS: $status"
    "task: $Task | codex: $Model/$Effort | attempts: $attempts | $mins min"
    "verify exit: $($v.Code) (log: $($v.Log | Resolve-Path -Relative))"
    "RESULT.md: $resultStatus"
    "changed targets ($($inScope.Count)): $(($inScope | Select-Object -First 8) -join ', ')"
)
if ($outOfScope.Count) { $summary += "OUT OF SCOPE ($($outOfScope.Count)): $(($outOfScope | Select-Object -First 8) -join ', ')" }
if ($elsewhere.Count) { $summary += "note: $($elsewhere.Count) file(s) outside the sandbox changed during the run (likely another session): $(($elsewhere | Select-Object -First 4) -join ', ')" }
if ($v.Code -ne 0) { $summary += "verify tail:"; $summary += (Get-Content $v.Log -Tail 6) }
$summary += "run dir: $($runDir | Resolve-Path -Relative)"
$summary | Set-Content (Join-Path $runDir 'summary.txt') -Encoding utf8
$summary | Write-Output
exit $code
