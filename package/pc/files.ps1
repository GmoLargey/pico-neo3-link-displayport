# Shared by install.ps1 and the test setup: puts the driver together in $Target.
# PICO's controller models and icons are copied from the PICO Link installation on this PC. The package brings its own controller textures, menu binding and lens profile.
function Copy-DriverFiles([string]$Source, [string]$PicoLink, [string]$Target) {
  $ErrorActionPreference = 'Stop'
  New-Item -ItemType Directory -Force $Target | Out-Null
  $res = "$PicoLink\driver\resources"
  foreach ($d in 'icons', 'rendermodels\pico_neo3_leftcontroller', 'rendermodels\pico_neo3_rightcontroller') {
    New-Item -ItemType Directory -Force "$Target\resources\$d" | Out-Null
    try { Copy-Item "$res\$d\*" "$Target\resources\$d" -Recurse -Force } catch { throw "Files are in use. Close Steam completely (Steam > Exit) and try again. ($($_.Exception.Message))" } # Steam itself can hold the controller models
  }
  foreach ($s in 'left', 'right') { Copy-Item "$Source\..\skins\$s.tga" "$Target\resources\rendermodels\pico_neo3_${s}controller\${s}_controller_texture.tga" -Force } # short names in the download: Windows limits the length of a path
  $keepIni = Test-Path "$Target\n3ldp.ini"; $keepLens = Test-Path "$Target\distortion.ini"
  Get-ChildItem $Source | Where-Object { -not ($keepIni -and $_.Name -eq 'n3ldp.ini') -and -not ($keepLens -and $_.Name -eq 'distortion.ini') } | Copy-Item -Destination $Target -Recurse -Force
  if (-not $keepLens -and (Test-Path "$PicoLink\driver\bin\win64\distortion.ini")) { Copy-Item "$PicoLink\driver\bin\win64\distortion.ini" $Target -Force } # someone's own lens values from a custom driver pack
  foreach ($f in 'distortion.dll', 'distortion.ini') { if (Test-Path "$Target\bin\win64\$f") { Remove-Item "$Target\bin\win64\$f" } } # put there by earlier versions
  if ($keepIni) { # new settings are added, the values already set are kept
    $mine = @{}; foreach ($l in [IO.File]::ReadAllLines("$Target\n3ldp.ini")) { if ($l -match '^\s*([A-Za-z]\w*)\s*=\s*(.*?)\s*$') { $mine[$Matches[1]] = $Matches[2] } }
    if ($mine['minHapticMs'] -eq '50') { $mine.Remove('minHapticMs') } # an old default that was too short, not a choice
    $known = @{}; $out = foreach ($l in [IO.File]::ReadAllLines("$Source\n3ldp.ini")) { if ($l -match '^([A-Za-z]\w*)\s*=') { $k = $Matches[1]; $known[$k] = 1; if ($mine.ContainsKey($k)) { "$k = $($mine[$k])" } else { $l } } else { $l } }
    $rest = $mine.Keys | Where-Object { -not $known[$_] } | ForEach-Object { "$_ = $($mine[$_])" }
    [IO.File]::WriteAllLines("$Target\n3ldp.ini", [string[]](@($out) + @($rest)), (New-Object Text.UTF8Encoding $false))
  }
  foreach ($f in 'legacy_bindings_pico_controller.json') {
    $text = [IO.File]::ReadAllText("$res\input\$f").Replace('{pico}', '{n3ldp}')
    [IO.File]::WriteAllText("$Target\resources\input\$f", $text, (New-Object Text.UTF8Encoding $false))
  }
}

# SteamVR only takes a panel off the Windows desktop (direct mode) if the panel is in the "direct_mode" list of its settings,
# and it reads that list before it loads drivers. This adds or removes the Neo 3 Link panel (EDID vendor 0x3241, product 8).
# The rest of the file is kept character for character.
function Set-PanelEntry([string]$File, [string]$DefaultsFile, [bool]$Present) {
  $utf8 = New-Object System.Text.UTF8Encoding($false)
  $old = if (Test-Path $File) { [IO.File]::ReadAllText($File) } else { "{`r`n}`r`n" }
  $json = $old | ConvertFrom-Json
  $base = (Get-Content $DefaultsFile -Raw -Encoding UTF8 | ConvertFrom-Json).direct_mode
  $cur = $json.direct_mode
  $m = [ordered]@{}; if ($cur) { foreach ($p in $cur.PSObject.Properties) { $m[$p.Name] = $p.Value } }
  $count = if ($m.Contains('count')) { [int]$m['count'] } elseif ($base) { [int]$base.count } else { 0 }
  $at = -1; for ($i = 0; $i -lt $count; $i++) { if ($m["edidVid$i"] -eq 12865 -and $m["edidPid$i"] -eq 8) { $at = $i } }
  if ($Present) {
    if ($at -ge 0 -and $m['enable'] -ne $false) { return $false }
    if ($at -lt 0) { $m["edidVid$count"] = 12865; $m["edidPid$count"] = 8; $m['count'] = $count + 1 }
    if ($m['enable'] -eq $false) { $m['enable'] = $true }
  } else {
    if ($at -lt 0) { return $false }
    if ($at -ne $count - 1) { Write-Warning "The headset is not the last entry of direct_mode in $File, so it was left there."; return $false }
    $m.Remove("edidVid$at"); $m.Remove("edidPid$at"); $m['count'] = $at
    if ($base -and $at -eq [int]$base.count) { $m.Remove('count') }
  }
  $lines = foreach ($k in $m.Keys) { $v = $m[$k]; '      "' + $k + '" : ' + $(if ($v -is [bool]) { "$v".ToLower() } else { [string]$v }) }
  $section = '   "direct_mode" : {' + "`r`n" + ($lines -join ",`r`n") + "`r`n   }"
  $find = [regex]'(?s)[ \t]*"direct_mode"\s*:\s*\{[^{}]*\}'
  if ($cur) {
    if ($m.Count) { $new = $find.Replace($old, $section, 1) }
    else { $new = ([regex]'(?s)[ \t]*"direct_mode"\s*:\s*\{[^{}]*\}\s*,[ \t]*\r?\n?').Replace($old, '', 1); if ($new -eq $old) { $new = ([regex]'(?s),\s*"direct_mode"\s*:\s*\{[^{}]*\}').Replace($old, '', 1) } }
  } else {
    $comma = if (@($json.PSObject.Properties).Count) { ',' } else { '' }
    $new = ([regex]'\{[ \t]*\r?\n?').Replace($old, "{`r`n$section$comma`r`n", 1)
  }
  $check = $new | ConvertFrom-Json # must still be valid, with every other section there
  $a = @($json.PSObject.Properties.Name | Where-Object { $_ -ne 'direct_mode' }) -join '|'; $b = @($check.PSObject.Properties.Name | Where-Object { $_ -ne 'direct_mode' }) -join '|'
  if ($a -ne $b) { throw "Could not edit $File safely, so it was left as it is." }
  [IO.File]::WriteAllText($File, $new, $utf8)
  return $true
}
