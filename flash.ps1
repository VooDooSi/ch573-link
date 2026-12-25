# Flashes the CH573 programmer or dongle with firmware\main.bin, your own build, or without one with dist\ch573-link.bin.
# A running module is sent to its bootloader first; otherwise hold BOOT (PB22 to GND) while plugging in USB.
# Usage: .\flash.ps1 [other.bin]
# A new module is a programmer; minichlink -X role:dongle -- -C funprog makes it a dongle.
param([string]$Image = "$PSScriptRoot\firmware\main.bin")
if (-not $PSBoundParameters.ContainsKey('Image') -and -not (Test-Path $Image)) { $Image = "$PSScriptRoot\dist\ch573-link.bin" }

$ErrorActionPreference = 'Stop'
$minichlink = (Resolve-Path "$PSScriptRoot\ch32fun\minichlink\minichlink.exe").Path
if (-not (Test-Path $Image)) { throw "$Image not found." }
$Image = (Resolve-Path $Image).Path

# Through cmd: PowerShell 5.1 turns stderr of programs into errors. Without stdin minichlink cannot wait for a key.
function Invoke-Minichlink([string]$Arguments) {
    $script:out = (cmd /c "`"`"$minichlink`" $Arguments 2>&1 <nul`"") -join "`n"
    return $LASTEXITCODE -eq 0
}

function Test-Usb([string]$Id) {
    [bool](Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE 'USB\\%$Id%'")
}

# minichlink needs a target unless -X is the first argument, and it skips the argument after the command (--).
$running = @(Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE 'USB\\VID_1209&PID_570F%'")
if ($running.Count -gt 1) { throw 'More than one module is on USB, minichlink cannot tell them apart. Leave one.' }
if ($running) {
    Write-Host 'Module found, sending it to the bootloader ...'
    [void](Invoke-Minichlink '-X boot -- -C funprog')
} else {
    Write-Host 'Hold BOOT (PB22 to GND) and plug in USB ...'
}

$deadline = (Get-Date).AddSeconds(60)
while (-not ((Test-Usb 'PID_55E0') -and (Invoke-Minichlink '-C isp -i') -and $out -match 'Detected')) {
    if ((Get-Date) -gt $deadline) {
        if (Test-Usb 'PID_55E0') { throw "The bootloader is there but does not answer. Does it have the WinUSB driver (Zadig)?`n$out" }
        throw 'No bootloader on USB.'
    }
    Start-Sleep -Milliseconds 500
}
if ($out -notmatch 'Detected CH573') { throw "Not a CH573, nothing written.`n$out" }
if ($out -match 'Debug - enabled') {
    throw 'Debug is enabled, the bootloader cannot write. Nothing written. Turn it off once: minichlink -C isp -n'
}

Write-Host "CH573 found, writing $Image ..."
if (-not (Invoke-Minichlink "-C isp -w `"$Image`" flash -b") -or $out -notmatch 'Image written') { throw "Writing failed.`n$out" }

$deadline = (Get-Date).AddSeconds(15)
while (-not ((Invoke-Minichlink '-X test -- -C funprog') -and $out -match 'Programmer firmware version')) {
    if ((Get-Date) -gt $deadline) { throw "Written, but the module does not answer. Unplug and plug in USB.`n$out" }
    Start-Sleep -Milliseconds 500
}
Write-Host "Done, the module answers. Role: $(if (Test-Usb 'PID_570F\\573D') { 'dongle' } else { 'programmer' })." -ForegroundColor Green
