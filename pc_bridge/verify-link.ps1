<#
  verify-link.ps1
  One-shot real-hardware check for the QiaoQiaoCui <-> PC link.

  Sequence (exactly the acceptance sequence):
    PING -> expect QIAOQIAOCUI_READY
    IDLE, wait 3s
    WORKING, wait 8s
    DONE, wait 3s
    IDLE
  Then closes the port. Exit code is always 0.

  Port: -Port > STICKS3_PORT > auto-detect ESP32-S3 USB (VID_303A).
  Log: pc_bridge/logs/serial.log (same file as sticks3-serial.ps1).

  Usage:
    powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\verify-link.ps1
    powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\verify-link.ps1 -Port COM9
#>
[CmdletBinding()]
param(
    [string]$Port = "",
    [int]$BaudRate = 115200
)

$ErrorActionPreference = "Stop"
$LogDir = Join-Path $PSScriptRoot "logs"
$LogFile = Join-Path $LogDir "serial.log"

function Write-Log([string]$Text) {
    try {
        if (-not (Test-Path -LiteralPath $LogDir)) {
            New-Item -ItemType Directory -Path $LogDir -Force | Out-Null
        }
        $line = "{0:yyyy-MM-dd HH:mm:ss} {1}" -f (Get-Date), $Text
        Add-Content -LiteralPath $LogFile -Value $line -Encoding UTF8
    } catch { }
}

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
    } catch { }
    return $null
}

$resolved = Resolve-Port
if (-not $resolved) {
    Write-Log "VERIFY NOPORT"
    Write-Host "no StickS3 serial port detected; nothing sent"
    exit 0
}
$Port = $resolved
Write-Host ("port: {0}" -f $Port)

$sp = $null
try {
    try { Add-Type -AssemblyName System.IO.Ports -ErrorAction Stop | Out-Null } catch { }
    $sp = New-Object System.IO.Ports.SerialPort
    $sp.PortName = $Port
    $sp.BaudRate = $BaudRate
    $sp.Parity = [System.IO.Ports.Parity]::None
    $sp.DataBits = 8
    $sp.StopBits = [System.IO.Ports.StopBits]::One
    $sp.Encoding = [System.Text.Encoding]::ASCII
    $sp.NewLine = "`n"
    $sp.DtrEnable = $false
    $sp.RtsEnable = $false
    $sp.ReadTimeout = 250
    $sp.WriteTimeout = 1000
    $sp.Open()
    Start-Sleep -Milliseconds 200
    $sp.DiscardInBuffer()
    Write-Log "VERIFY open port=$Port"
    Write-Host "port opened"

    # PING up to 3 times, 1s read window each
    $ready = $false
    for ($a = 0; $a -lt 3 -and -not $ready; $a++) {
        try { $sp.WriteLine("PING") } catch { }
        $deadline = [DateTime]::UtcNow.AddMilliseconds(1000)
        while ([DateTime]::UtcNow -lt $deadline) {
            $line = ""
            try { $line = $sp.ReadLine().Trim() } catch { }
            if ($line) {
                Write-Host ("rx: {0}" -f $line)
                Write-Log ("VERIFY rx={0}" -f $line)
                if ($line -match "QIAOQIAOCUI_READY") { $ready = $true; break }
            }
        }
    }
    if ($ready) {
        Write-Host "READY received"
        Write-Log "VERIFY READY"
    } else {
        Write-Host "READY not received (app running? wrong port? try -Port)"
        Write-Log "VERIFY NO_READY"
    }

    $steps = @(
        @{ Cmd = "IDLE"; Ms = 3000 },
        @{ Cmd = "WORKING"; Ms = 8000 },
        @{ Cmd = "DONE"; Ms = 3000 },
        @{ Cmd = "IDLE"; Ms = 0 }
    )
    foreach ($s in $steps) {
        $sp.WriteLine($s.Cmd)
        Write-Host ("sent {0}" -f $s.Cmd)
        Write-Log ("VERIFY OK port={0} sent={1}" -f $Port, $s.Cmd)
        if ($s.Ms -gt 0) { Start-Sleep -Milliseconds $s.Ms }
    }
    Write-Host "sequence complete; port released"
} catch {
    Write-Log ("VERIFY ERROR port={0} error={1}" -f $Port, $_.Exception.Message)
    Write-Host ("error: {0}" -f $_.Exception.Message)
} finally {
    if ($null -ne $sp) {
        try { if ($sp.IsOpen) { $sp.Close() } } catch { }
        try { $sp.Dispose() } catch { }
    }
}

exit 0
