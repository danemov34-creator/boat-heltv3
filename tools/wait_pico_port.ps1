for ($i = 0; $i -lt 15; $i++) {
    $ports = [System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object -Unique
    Write-Host "try $($i+1): $($ports -join ', ')"
    $extra = $ports | Where-Object { $_ -notin @('COM1','COM2') }
    if ($extra) {
        Write-Host "FOUND $($extra[0])"
        exit 0
    }
    Start-Sleep -Seconds 2
}
exit 1
