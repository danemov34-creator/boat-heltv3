# Flash pico2_sensor_node UF2 when BOOTSEL drive appears
$uf2Path = "C:\Users\Home\Desktop\boat-heltec\navigation\pico2_sensor_node\.pio\build\pico2_sensor_node\firmware.uf2"
if (-not (Test-Path $uf2Path)) {
    Write-Host "Building sensor node..."
    Set-Location "C:\Users\Home\Desktop\boat-heltec\navigation\pico2_sensor_node"
    python -m platformio run -e pico2_sensor_node
}
Write-Host "UF2: $uf2Path"
Write-Host "Hold BOOTSEL, plug USB, release BOOTSEL"
Write-Host "Waiting for RP2350 / RPI-RP2..."
for ($i = 0; $i -lt 60; $i++) {
    $vol = Get-Volume -ErrorAction SilentlyContinue | Where-Object {
        $_.DriveLetter -and ($_.FileSystemLabel -match 'RP2350|RPI-RP2|RP2')
    }
    if ($null -ne $vol) {
        $letter = $vol.DriveLetter
        $dest = "${letter}:\firmware.uf2"
        Copy-Item $uf2Path $dest -Force
        Write-Host "OK: copied to $dest"
        exit 0
    }
    Start-Sleep -Seconds 2
}
Write-Host "TIMEOUT: BOOTSEL disk not seen"
exit 1
