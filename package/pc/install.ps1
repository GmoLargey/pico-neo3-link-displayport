# Installs the Neo 3 Link DisplayPort driver for SteamVR. Needs PICO Link installed (its controller models and icons are copied from there). No admin rights needed.
param([string]$PicoLink = "${env:ProgramFiles(x86)}\PICO Link", [string]$Target = "$env:LOCALAPPDATA\n3ldp")
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\files.ps1"
if (Get-Process vrserver -ErrorAction SilentlyContinue) { throw 'Close SteamVR first.' }
if (Get-Process n3ldp_hidden, n3ldp_mirror -ErrorAction SilentlyContinue) { throw 'Close the "Adjust hidden area" and mirror windows first.' } # their files could not be replaced
if (-not (Test-Path "$PicoLink\driver\resources")) { throw "PICO Link was not found in '$PicoLink'. Install PICO Link first, in the folder it suggests, then start this installer again. (Installed elsewhere? Run pc\install.ps1 -PicoLink 'its folder'.)" }
$reg = if ($env:VR_PATHREG_OVERRIDE) { $env:VR_PATHREG_OVERRIDE } else { "$env:LOCALAPPDATA\openvr\openvrpaths.vrpath" }
if (-not (Test-Path $reg)) { throw 'SteamVR has not been set up for this Windows user yet: start it once, then run this again.' }
$paths = Get-Content $reg -Raw -Encoding UTF8 | ConvertFrom-Json
$tool = $paths.runtime | ForEach-Object { "$_\bin\win64\vrpathreg.exe" } | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $tool) { throw 'SteamVR not found.' }
Copy-DriverFiles "$PSScriptRoot\n3ldp" $PicoLink $Target
$backup = "$Target\openvrpaths.before-n3ldp.vrpath"
if (-not (Test-Path $backup)) { Copy-Item $reg $backup }
$settings = "$(@($paths.config)[0])\steamvr.vrsettings"; $defaults = "$(Split-Path (Split-Path (Split-Path $tool)))\resources\settings\default.vrsettings"
if ((Test-Path $settings) -and -not (Test-Path "$Target\steamvr.before-n3ldp.vrsettings")) { Copy-Item $settings "$Target\steamvr.before-n3ldp.vrsettings" }
if (Set-PanelEntry $settings $defaults $true) { Write-Host "Added the headset's panel to SteamVR's direct mode list" }
& $tool adddriver $Target
# PICO Link's driver would claim the same headset. Only its entry in SteamVR's list goes; its files stay. PICO Connect is not touched.
foreach ($d in @($paths.external_drivers)) { if ($d -and $d.Replace('/', '\').TrimEnd('\') -eq "$PicoLink\driver") { & $tool removedriver $d } }
$now = (Get-Content $reg -Raw -Encoding UTF8 | ConvertFrom-Json).external_drivers
if (@($now) -notcontains $Target) { throw "SteamVR did not register the driver. Its driver list is unchanged in $backup" }
Write-Host "Installed to $Target`nSettings: $Target\n3ldp.ini`nSteamVR drivers now: $($now -join '; ')"
