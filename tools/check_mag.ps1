$ErrorActionPreference = 'Stop'
$portName = 'COM34'
$baud = 115200
$port = New-Object System.IO.Ports.SerialPort $portName, $baud, 'None', 8, 'One'
$port.ReadTimeout = 500
$port.NewLine = "`n"
try {
    $port.Open()
    Write-Host "OPEN OK on $portName"
    Start-Sleep -Seconds 2
    $port.DiscardInBuffer()
    $port.WriteLine('mag_status')
    $deadline = (Get-Date).AddSeconds(12)
    while ((Get-Date) -lt $deadline) {
        try {
            $line = $port.ReadLine().Trim()
            if ($line) {
                Write-Host $line
                if ($line.StartsWith('{')) { break }
            }
        } catch [System.TimeoutException] {
            Start-Sleep -Milliseconds 50
        }
    }
} catch {
    Write-Host "ERR: $($_.Exception.Message)"
    exit 1
} finally {
    if ($port.IsOpen) { $port.Close() }
}
