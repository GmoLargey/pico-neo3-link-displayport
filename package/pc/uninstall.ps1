# Takes the driver out of SteamVR and puts PICO Link's driver back. Add -RemoveFiles to delete the installed folder as well.
param([string]$PicoLink = "${env:ProgramFiles(x86)}\PICO Link", [string]$Target = "$env:LOCALAPPDATA\n3ldp", [switch]$RemoveFiles)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\files.ps1"
if (Get-Process vrserver -ErrorAction SilentlyContinue) { throw 'Close SteamVR first.' }
if (Get-Process n3ldp_hidden, n3ldp_mirror -ErrorAction SilentlyContinue) { throw 'Close the "Adjust hidden area" and mirror windows first.' } # their files could not be replaced
$reg = if ($env:VR_PATHREG_OVERRIDE) { $env:VR_PATHREG_OVERRIDE } else { "$env:LOCALAPPDATA\openvr\openvrpaths.vrpath" }
$paths = Get-Content $reg -Raw -Encoding UTF8 | ConvertFrom-Json
$tool = $paths.runtime | ForEach-Object { "$_\bin\win64\vrpathreg.exe" } | Where-Object { Test-Path $_ } | Select-Object -First 1
& $tool removedriver $Target
if (Set-PanelEntry "$(@($paths.config)[0])\steamvr.vrsettings" "$(Split-Path (Split-Path (Split-Path $tool)))\resources\settings\default.vrsettings" $false) { Write-Host "Took the headset's panel out of SteamVR's direct mode list" }
$had = (Test-Path "$Target\openvrpaths.before-n3ldp.vrpath") -and ((Get-Content "$Target\openvrpaths.before-n3ldp.vrpath" -Raw) -match 'PICO Link')
if ($had -and (Test-Path "$PicoLink\driver")) { & $tool adddriver "$PicoLink\driver" }
if ($RemoveFiles -and (Test-Path "$Target\bin\win64\driver_n3ldp.dll")) { Remove-Item $Target -Recurse -Force }
Write-Host "SteamVR drivers now: $((Get-Content $reg -Raw -Encoding UTF8 | ConvertFrom-Json).external_drivers -join '; ')"
