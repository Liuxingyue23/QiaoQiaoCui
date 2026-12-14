<#
  hook.ps1
  Session-gated hook entry for the StickS3 serial link.

  Hook mapping (configured in .qoder/settings.json):
    UserPromptSubmit -> -Event working
    Stop             -> -Event done
    SessionEnd       -> -Event idle

  Why a gate:
    - Stop and SessionEnd used to race (IDLE could arrive before DONE),
      cancelling the task before it was settled.
    - A SessionEnd from an unrelated chat could cancel the current task.
    This script keeps one active session id in pc_bridge/state/active.json and
    only lets the owning session send DONE/IDLE. It never reads or logs prompt
    content; only the session id is used locally and never leaves the machine.

  Safety:
    - Always exits 0 and never throws into Qoder.
    - Serial send failures are swallowed by sticks3-serial.ps1.
    - -DryRun prints decisions without touching the port.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("working", "done", "idle")]
    [string]$Event,

    [switch]$DryRun,
    [switch]$Quiet
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$StateDir = Join-Path $Root "state"
$ActiveFile = Join-Path $StateDir "active.json"
$LockFile = Join-Path $StateDir "hook.lock"
$LogFile = Join-Path $Root "logs\hook.log"
$Sender = Join-Path $Root "sticks3-serial.ps1"
$StaleMs = 12 * 60 * 60 * 1000

function Write-Info([string]$Text) {
    if (-not $Quiet) { Write-Host $Text }
}

function Write-Log([string]$Text) {
    try {
        $dir = Split-Path -Parent $LogFile
        if (-not (Test-Path -LiteralPath $dir)) {
            New-Item -ItemType Directory -Path $dir -Force | Out-Null
        }
        Add-Content -LiteralPath $LogFile -Encoding UTF8 -Value (
            "{0:yyyy-MM-dd HH:mm:ss} {1}" -f (Get-Date), $Text)
    } catch { }
}

function Get-SessionId {
    # Qoder passes a JSON payload on stdin; read it only when redirected so a
    # manual run never blocks waiting for console input. Only session_id is
    # extracted; all other fields (including prompts) are discarded.
    try {
        if ([Console]::IsInputRedirected) {
            $raw = [Console]::In.ReadToEnd()
            if ($raw) {
                $m = [regex]::Match($raw, '"session_?[Ii]d"\s*:\s*"([^"]{1,128})"')
                if ($m.Success) { return $m.Groups[1].Value }
            }
        }
    } catch { }
    return "unknown"
}

function Read-Active {
    try {
        if (Test-Path -LiteralPath $ActiveFile) {
            $o = Get-Content -LiteralPath $ActiveFile -Raw | ConvertFrom-Json
            if ($o -and $o.session) {
                return [pscustomobject]@{
                    session = [string]$o.session
                    at      = [long]$o.at
                }
            }
        }
    } catch { }
    return $null
}

function Save-Active([string]$Session) {
    try {
        if (-not (Test-Path -LiteralPath $StateDir)) {
            New-Item -ItemType Directory -Path $StateDir -Force | Out-Null
        }
        $obj = [pscustomobject]@{
            session = $Session
            at      = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
        }
        Set-Content -LiteralPath $ActiveFile -Value ($obj | ConvertTo-Json -Compress) -Encoding ASCII
    } catch { }
}

function Clear-Active {
    try {
        if (Test-Path -LiteralPath $ActiveFile) { Remove-Item -LiteralPath $ActiveFile -Force }
    } catch { }
}

function Send-State([string]$State) {
    if ($DryRun) {
        Write-Info "[dry-run] would send $State"
        Write-Log "DRYRUN send=$State"
        return
    }
    try {
        & $Sender -Message $State -Quiet | Out-Null
    } catch { }
}

function Same-Session([string]$a, [string]$b) {
    if ($a -eq "unknown" -or $b -eq "unknown") { return $true }
    return $a -eq $b
}

# Serialize concurrent hook invocations (Stop/SessionEnd can overlap).
$lock = $null
try {
    if (-not (Test-Path -LiteralPath $StateDir)) {
        New-Item -ItemType Directory -Path $StateDir -Force | Out-Null
    }
    for ($i = 0; $i -lt 60; $i++) {
        try {
            $lock = [System.IO.File]::Open($LockFile, 'CreateNew', 'Write', 'None')
            break
        } catch {
            Start-Sleep -Milliseconds 20
        }
    }
} catch { }

try {
    $sid = Get-SessionId
    $active = Read-Active
    $now = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()

    if ($active -and ($now - $active.at) -gt $StaleMs) {
        Clear-Active
        $active = $null
    }

    if ($Event -eq "working") {
        if ($active -and (-not (Same-Session $active.session $sid))) {
            Send-State "IDLE"
            Write-Log "EVENT working action=cancel_prev"
            Clear-Active
        }
        Send-State "WORKING"
        Save-Active $sid
        Write-Log "EVENT working action=start"
        Write-Info "working: started"
    } elseif ($Event -eq "done") {
        if ($active -and (Same-Session $active.session $sid)) {
            Send-State "DONE"
            Clear-Active
            Write-Log "EVENT done action=settle"
            Write-Info "done: settled"
        } else {
            Write-Log "EVENT done action=skip"
            Write-Info "done: skipped (not the active task)"
        }
    } else {
        if ($active -and (Same-Session $active.session $sid)) {
            Send-State "IDLE"
            Clear-Active
            Write-Log "EVENT idle action=cancel_active"
            Write-Info "idle: cancelled active task"
        } else {
            Write-Log "EVENT idle action=skip"
            Write-Info "idle: skipped (no matching task)"
        }
    }
} catch {
    Write-Log ("FATAL {0}" -f $_.Exception.Message)
} finally {
    if ($lock) {
        try { $lock.Dispose() } catch { }
        try { Remove-Item -LiteralPath $LockFile -Force -ErrorAction SilentlyContinue } catch { }
    }
}

exit 0
