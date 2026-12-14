# status.ps1 - send STATUS to the StickS3 and print the reply line.
# Read-only diagnostic: no prompt data, no state changes.
param(
    [string]$Port = "",
    [int]$BaudRate = 115200,
    [int]$TimeoutMs = 1200
)

$ErrorActionPreference = "SilentlyContinue"

function Resolve-Port {
    if ($Port) { return $Port }
    if ($env:STICKS3_PORT) { return $env:STICKS3_PORT }
    $devs = @(Get-CimInstance Win32_PnPEntity |
        Where-Object { $_.Name -match '\((COM\d+)\)' })
    $esp = $devs | Where-Object { $_.DeviceID -match 'VID_303A' } | Select-Object -First 1
    if ($esp -and $esp.Name -match '\((COM\d+)\)') { return $Matches[1] }
    return $null
}

$p = Resolve-Port
if (-not $p) { Write-Output "no StickS3 port found"; exit 1 }

$sp = $null
try {
    $sp = New-Object System.IO.Ports.SerialPort $p, $BaudRate, "None", 8, "One"
    $sp.DtrEnable = $false
    $sp.RtsEnable = $false
    $sp.ReadTimeout = $TimeoutMs
    $sp.WriteTimeout = 1000
    $sp.Open()
    Start-Sleep -Milliseconds 120
    $sp.DiscardInBuffer()
    $sp.WriteLine("STATUS")
    $deadline = (Get-Date).AddMilliseconds($TimeoutMs)
    $line = ""
    while ((Get-Date) -lt $deadline) {
        try { $line = $sp.ReadLine().Trim() } catch { break }
        if ($line) { break }
    }
    if ($line) { Write-Output $line } else { Write-Output "no reply on $p" }
} catch {
    Write-Output ("status failed: " + $_.Exception.Message)
} finally {
    if ($sp) { try { if ($sp.IsOpen) { $sp.Close() } } catch { }; try { $sp.Dispose() } catch { } }
}
