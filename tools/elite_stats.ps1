# TEST: read the groovebox's CPU stats over its USB serial port (felucca.c cdc_task: P, H, h).
#   powershell.exe -NoProfile -ExecutionPolicy Bypass -File elite_stats.ps1 [-Port COM7] [-Seconds 20]
# One STAT line a second (the worst half of that second), then HIST: the overloads by 1/16 of the bar.
param([string]$Port = "COM7", [int]$Seconds = 20)
$sp = New-Object System.IO.Ports.SerialPort $Port, 115200
$sp.DtrEnable = $true
$sp.ReadTimeout = 1500
$sp.NewLine = "`n"
$sp.Open()
$sp.Write("h")
for ($i = 0; $i -lt $Seconds; $i++) {
    Start-Sleep -Milliseconds 1000
    $sp.Write("P")
    try { $sp.ReadLine() } catch { "no answer" }
}
$sp.Write("H")
try { $sp.ReadLine() } catch { "no answer" }
$sp.Close()
