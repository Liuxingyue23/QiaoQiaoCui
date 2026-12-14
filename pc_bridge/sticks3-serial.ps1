<#
  sticks3-serial.ps1
  PC-to-StickS3 serial bridge (Windows PowerShell).

  Sends one ASCII line to a serial port (115200 baud by default).
  Used from Qoder Hooks:
    UserPromptSubmit -> WORKING, Stop -> DONE, SessionEnd -> IDLE.

  Safety rules built in:
    - Serial errors never propagate: every failure is caught, logged, exit code is always 0.
    - The script never reads stdin and never logs prompt content, only fixed state words.
    - Port resolution: -Port > STICKS3_PORT env var > auto-detect ESP32-S3 USB serial
      (VID_303A, e.g. "USB JTAG/serial debug unit (COMx)") > give up silently.
    - The port is opened per message and closed immediately, so flashing is never blocked.
    - DTR/RTS are disabled on open so the native-USB (CDC) board is not reset.
    - The same state repeated within -DedupeMs (default 1500 ms) is skipped.
      Use -DedupeMs 0 to disable dedupe.

  Usage:
    powershell -NoProfile -ExecutionPolicy Bypass -File sticks3-serial.ps1 -Message WORKING
    powershell -NoProfile -ExecutionPolicy Bypass -File sticks3-serial.ps1 -Message DONE -Port COM8
    powershell -NoProfile -ExecutionPolicy Bypass -File sticks3-serial.ps1 -Message "hello" -DryRun
    powershell -NoProfile -ExecutionPolicy Bypass -File sticks3-serial.ps1 -Mode test
    powershell -NoProfile -ExecutionPolicy Bypass -File sticks3-serial.ps1 -Mode manual
#>
[CmdletBinding()]
param(
    # Line to send. Hook entries pass WORKING, DONE or IDLE here.
    [Parameter(Position = 0)]
    [string]$Message = "",

    # Serial port. Empty means: STICKS3_PORT env var, then auto-detect.
    [string]$Port = "",

    [int]$BaudRate = 115200,

    # send   : send one -Message line (default)
    # test   : send WORKING, wait, send DONE (manual test)
    # manual : interactive, type lines to send ('q' or empty to quit)
    [ValidateSet("send", "test", "manual")]
    [string]$Mode = "send",

    # Validate and print frames without touching any serial port (offline check).
    [switch]$DryRun,

    # Suppress console output (hooks use this to stay silent).
    [switch]$Quiet,

    # Skip an identical state if it was sent less than this many ms ago.
    [int]$DedupeMs = 1500
)

$ErrorActionPreference = "Stop"
$NewLine = "`n"
$LogDir = Join-Path $PSScriptRoot "logs"
$LogFile = Join-Path $LogDir "serial.log"
$StateFile = Join-Path $LogDir "last_state.txt"

function Ensure-LogDir {
    try {
        if (-not (Test-Path -LiteralPath $LogDir)) {
            New-Item -ItemType Directory -Path $LogDir -Force | Out-Null
        }
    } catch {
        # Logging must never break the hook.
    }
}

function Write-Log([string]$Text) {
    try {
        Ensure-LogDir
        $line = "{0:yyyy-MM-dd HH:mm:ss} {1}" -f (Get-Date), $Text
        Add-Content -LiteralPath $LogFile -Value $line -Encoding UTF8
    } catch {
        # Logging must never break the hook.
    }
}

function Write-Info([string]$Text) {
    if (-not $Quiet) { Write-Host $Text }
}

# Prefer an ESP32-S3 native USB serial port; fall back to the only port present.
function Resolve-Port {
    if (-not [string]::IsNullOrWhiteSpace($Port)) { return $Port }
    if ($env:STICKS3_PORT) { return $env:STICKS3_PORT }
    try {
        $devs = @(Get-CimInstance Win32_PnPEntity -ErrorAction Stop |
            Where-Object { $_.Name -match '\((COM\d+)\)' })
        $esp = $devs | Where-Object { $_.DeviceID -match 'VID_303A' } | Select-Object -First 1
        if (-not $esp) {
            $esp = $devs | Where-Object { $_.Name -match 'JTAG|Espressif|CH340|CP210|USB Serial' } |
                Select-Object -First 1
        }
        if ($esp -and $esp.Name -match '\((COM\d+)\)') { return $Matches[1] }
        $names = @([System.IO.Ports.SerialPort]::GetPortNames())
        if ($names.Count -eq 1) { return $names[0] }
    } catch {
        # Detection failure is not a send failure; fall through.
    }
    return $null
}

function Test-Duplicate([string]$Text) {
    if ($DedupeMs -le 0) { return $false }
    try {
        if (-not (Test-Path -LiteralPath $StateFile)) { return $false }
        $raw = (Get-Content -LiteralPath $StateFile -Raw).Trim()
        $parts = $raw -split '\|', 2
        if ($parts.Count -ne 2 -or $parts[0] -ne $Text) { return $false }
        [long]$prev = 0
        if (-not [long]::TryParse($parts[1], [ref]$prev)) { return $false }
        $now = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
        return (($now - $prev) -lt $DedupeMs)
    } catch {
        return $false
    }
}

function Save-State([string]$Text) {
    if ($DedupeMs -le 0) { return }
    try {
        Ensure-LogDir
        $now = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
        Set-Content -LiteralPath $StateFile -Value ("{0}|{1}" -f $Text, $now) -Encoding ASCII
    } catch {
        # State persistence is best-effort only.
    }
}

function Send-Line([string]$Text) {
    $Text = $Text.Trim()
    if ([string]::IsNullOrWhiteSpace($Text)) { return $false }

    if ($DryRun) {
        $shownPort = if ($Port) { $Port } else { '<auto>' }
        Write-Info ("[dry-run] would send '{0}{1}' to {2} @ {3} baud" -f $Text, '\n', $shownPort, $BaudRate)
        Write-Log "DRYRUN sent=$Text"
        return $true
    }

    if (Test-Duplicate $Text) {
        Write-Log ("DEDUPE sent={0} window={1}ms" -f $Text, $DedupeMs)
        Write-Info ("dedupe: '{0}' within {1} ms, skipped" -f $Text, $DedupeMs)
        return $true
    }

    $sp = $null
    try {
        # Windows PowerShell 5.1 already has System.IO.Ports; PowerShell 7 loads it here.
        # A failure here is harmless and must not skip the real send path.
        try { Add-Type -AssemblyName System.IO.Ports -ErrorAction Stop | Out-Null } catch { }
        $sp = New-Object System.IO.Ports.SerialPort
        $sp.PortName = $Port
        $sp.BaudRate = $BaudRate
        $sp.Parity = [System.IO.Ports.Parity]::None
        $sp.DataBits = 8
        $sp.StopBits = [System.IO.Ports.StopBits]::One
        $sp.Encoding = [System.Text.Encoding]::ASCII
        $sp.NewLine = $NewLine
        $sp.DtrEnable = $false
        $sp.RtsEnable = $false
        $sp.WriteTimeout = 1000
        $sp.Open()
        $sp.Write($Text + $NewLine)
        $sp.BaseStream.Flush()
        Save-State $Text
        Write-Log "OK port=$Port sent=$Text"
        Write-Info ("sent '{0}' -> {1}" -f $Text, $Port)
        return $true
    } catch {
        Write-Log ("SKIP port={0} sent={1} error={2}" -f $Port, $Text, $_.Exception.Message)
        Write-Info ("serial unavailable ({0}): {1}" -f $Port, $_.Exception.Message)
        return $false
    } finally {
        if ($null -ne $sp) {
            try { if ($sp.IsOpen) { $sp.Close() } } catch { }
            try { $sp.Dispose() } catch { }
        }
    }
}

# --- main -----------------------------------------------------------------
try {
    if (-not $DryRun) {
        $resolved = Resolve-Port
        if (-not $resolved) {
            Write-Log "NOPORT no StickS3 serial port found"
            Write-Info "no StickS3 serial port detected; nothing sent"
            exit 0
        }
        $Port = $resolved
        Write-Log "PORT resolved=$Port"
        Write-Info ("port: {0}" -f $Port)
    }

    switch ($Mode) {
        "send" {
            if ([string]::IsNullOrWhiteSpace($Message)) {
                Write-Info "nothing to send: pass -Message WORKING|DONE|IDLE|<text>"
            } else {
                Send-Line $Message | Out-Null
            }
        }
        "test" {
            $shownPort = if ($Port) { $Port } else { '<auto>' }
            Write-Info ("manual test: WORKING, then DONE (port {0})" -f $shownPort)
            Send-Line "WORKING" | Out-Null
            Start-Sleep -Milliseconds 600
            Send-Line "DONE" | Out-Null
            Write-Info "done (see pc_bridge/logs/serial.log)"
        }
        "manual" {
            $shownPort = if ($Port) { $Port } else { '<auto>' }
            Write-Info ("manual mode on {0} @ {1} (empty line or 'q' quits)" -f $shownPort, $BaudRate)
            while ($true) {
                $line = Read-Host "line"
                if ([string]::IsNullOrWhiteSpace($line) -or $line -eq "q") { break }
                Send-Line $line | Out-Null
            }
        }
    }
} catch {
    # Absolute last resort: still exit 0 so Qoder is never affected.
    Write-Log ("FATAL error={0}" -f $_.Exception.Message)
}

exit 0
