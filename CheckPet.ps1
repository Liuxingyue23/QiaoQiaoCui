param([ValidatePattern('^COM[0-9]+$')][string]$Port="COM9", [switch]$Demo)
$ErrorActionPreference = 'Stop'
$p=[System.IO.Ports.SerialPort]::new($Port,115200,[System.IO.Ports.Parity]::None,8,[System.IO.Ports.StopBits]::One)
$p.ReadTimeout=500
$p.WriteTimeout=500
# Keep control lines low: asserting DTR on the S3 USB-JTAG CDC can reset the
# chip into download mode, which makes the port unusable until a physical reset.
$p.DtrEnable=$false
$p.RtsEnable=$false
$ok=$false
try {
  $p.Open()
  Start-Sleep -Milliseconds 450
  $p.DiscardInBuffer()
  for ($i=0;$i -lt 8;$i++){
    $p.WriteLine("PING")
    try { if($p.ReadLine().Trim() -eq "QIAOQIAOCUI_READY"){ $ok=$true;break } } catch [TimeoutException] {}
    Start-Sleep -Milliseconds 180
  }
  if(!$ok){throw "No QIAOQIAOCUI_READY on $Port. Check firmware, port and USB CDC."}
  Write-Output "QIAOQIAOCUI_READY $Port"
  if($Demo){
    $p.WriteLine("IDLE")
    Start-Sleep -Milliseconds 1300
    $p.WriteLine("WORKING")
    Start-Sleep -Milliseconds 2800
    $p.WriteLine("DONE")
    Start-Sleep -Milliseconds 2200
    Write-Output "Demo commands sent: IDLE, WORKING, DONE"
  }
} finally { $p.Dispose() }
