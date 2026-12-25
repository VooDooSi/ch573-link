# Gives the module on USB its name and key, with the minichlink of ch32fun. Run it with the same name once with only the
# programmer on USB and once with only the dongle: .\pair.ps1 bench
# The key is made at the first run and kept in ch573-keys.conf, which ble_bridge.py reads too.
param([Parameter(Mandatory)][string]$Name)

$ErrorActionPreference = 'Stop'
$minichlink = (Resolve-Path "$PSScriptRoot\ch32fun\minichlink\minichlink.exe").Path
if ($Name -cnotmatch '^[a-z0-9-]{1,16}\z') { throw 'Name: a-z, 0-9 and -, up to 16 characters.' }

$modules = @(Get-CimInstance Win32_PnPEntity -Filter "DeviceID LIKE 'USB\\VID_1209&PID_570F%'")
if ($modules.Count -ne 1) { throw "Exactly one module must be on USB, found $($modules.Count). minichlink cannot tell them apart." }
$serial = ($modules[0].DeviceID -split '\\')[-1] # usb_config.h
if ($serial -notmatch '^573D?(-[0-9A-F]{6})?$') { throw "Not a ch573-link module: $serial" }

$file = "$PSScriptRoot\ch573-keys.conf"
$key = if (Test-Path $file) {
    Get-Content $file | Where-Object { $_ -cmatch "^\s*$Name\s*=\s*([0-9a-f]{32})\s*$" } | ForEach-Object { $Matches[1] } | Select-Object -First 1
}
if (-not $key) {
    $bytes = New-Object byte[] 16
    [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
    $key = -join ($bytes | ForEach-Object { '{0:x2}' -f $_ })
    Add-Content $file "`n$Name = $key" -Encoding Ascii # before a module gets it, so that it cannot be lost
}

# Through cmd: PowerShell 5.1 turns stderr of programs into errors. The output has the key in it, so it is not shown.
function Send-Setting([string]$Command) {
    $out = (cmd /c "`"`"$minichlink`" -X $Command -- -C funprog 2>&1 <nul`"") -join "`n"
    if ($LASTEXITCODE -or $out -notmatch 'Got Custom Vendor Command') { throw 'minichlink could not send the command. Is another minichlink using the module?' }
}

# shortcut: the minichlink of ch32fun does not show the reply, so an error of the module (8 names stored) is not seen here.
# Replace by reading the reply when ch32fun prints it.
if ($serial -notlike '573D*') {
    Send-Setting "set:${Name}:$key"
    Write-Host "Sent to the programmer: $Name. Now the same with only the dongle on USB, if it does not have it yet."
} else {
    Send-Setting "add:${Name}:$key"
    Send-Setting "use:$Name"
    Write-Host "Sent to the dongle: $Name. With the programmer powered, the LED of the dongle goes on: they are paired."
    Write-Host "If it stays off: the dongle holds 8 programmers at most, remove one with minichlink -X del:NAME -- -C funprog"
}
