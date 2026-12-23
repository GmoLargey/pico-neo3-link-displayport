# Installs the headset part over adb: the app for every headset and, if the headset is rooted, the helper as a Magisk module that starts with it.
#   -Uninstall   removes both again
param([switch]$Uninstall)
$ErrorActionPreference = 'Stop'
# adb is Google's tool for talking to the headset. Not included here.
$adb = @((Get-Command adb -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source), "$PSScriptRoot\..\platform-tools\adb.exe", "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe") +
  @(Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\Google.PlatformTools*\platform-tools\adb.exe" -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName }) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $adb) { throw "Google's adb tool is missing. Open the Start menu, type 'powershell', press Enter and run this line:`n`n    winget install Google.PlatformTools`n`nThen start this installer again." }
function Invoke-Adb { $out = & $adb @args; if ($LASTEXITCODE) { throw "adb $($args -join ' ') failed: $out" }; $out }
$found = @(& $adb devices | Where-Object { $_ -match "\t" })
if ($found.Count -eq 0) { throw "No headset found.`n - Connect it by USB, and do NOT start DisplayPort mode yet.`n - Turn on USB debugging in the headset's developer settings.`nThen start this installer again." }
if ($found.Count -gt 1) { throw "More than one Android device is connected. Unplug the others, or close Android emulators, and start this installer again." }
if ($found[0] -match 'unauthorized') { throw "The headset doesn't trust this PC yet. Put it on, choose 'Allow' at the USB debugging question, and start this installer again." }
if ($found[0] -notmatch "\tdevice$") { throw "The headset is not ready ($($found[0])). Unplug it, plug it in again and start this installer again." }
$model = @(& $adb shell 'getprop pxr.vendorhw.product.name; ls /system/lib64/libpxrstreamingserviceclient.so /system/lib64/libtrackingclient.pxr.so')
if ($LASTEXITCODE) { throw "This device lacks PICO's DisplayPort software. It is made for the Pico Neo 3 Link only. Nothing was changed." }
Write-Host "Headset found: $($model[0])"
$app = 'io.github.gmolargey.n3ldp'; $rooted = "$(& $adb shell 'command -v su')".Trim() -ne ''
if (-not $Uninstall) {
  $out = "$(& $adb install -r "$PSScriptRoot\n3ldp.apk" 2>&1)"
  if ($out -notmatch 'Success') { throw "The headset did not accept the app: $out" }
  $name = "'Neo 3 Link touch and trackers'" # the headset does not open apps while it shows its boundary or see-through screen
  if ("$(& $adb shell "am start -n $app/.Main 2>&1")" -match 'Warning|Error') { Write-Host "App installed. Now put the headset on and open $name from the app library." } else { Write-Host "App installed and started: $name" }
  if (-not $rooted) { Write-Host "`nDone. This headset is not rooted, so the app sends touch and body tracking over your home Wi-Fi.`nAfter a restart of the headset, open the app again before you play."; return }
} elseif ("$(& $adb shell "pm list packages $app")" -match 'n3ldp') { & $adb uninstall $app | Out-Null; Write-Host 'App removed' }
if ($Uninstall -and -not $rooted) { return }
Write-Host "This headset is rooted. Asking for root. If the headset shows a Magisk question, put it on and choose 'Grant'."
if ("$(& $adb shell 'su -c id 2>&1')" -notmatch 'uid=0') { throw "No root access, so the helper was left as it is. Allow 'Shell' under Superuser in the Magisk app and start this again. (The app works without it.)" }
$t = '/data/local/tmp/n3ldp'; $m = '/data/adb/modules/n3ldp'
$stop = "pkill -f \`"^[^ ]*(sh|busybox)( [^ ]+)* $m/service.sh *$\`"; pkill -x n3ldpd" # the restart loop first, then the helper
if ($Uninstall) {
  if ("$(& $adb shell "su -c 'ls -d $m' 2>/dev/null")" -match 'n3ldp') { Invoke-Adb shell "su -c 'touch $m/disable; $stop; rm -rf $m $t; echo Helper removed'" }
  return
}
Invoke-Adb shell "rm -rf $t; mkdir -p $t" | Out-Null
foreach ($f in 'module.prop', 'service.sh', 'n3ldpd') { Invoke-Adb push "$PSScriptRoot\module\$f" "$t/$f" | Out-Null }
Invoke-Adb shell "su -c 'touch $m/disable 2>/dev/null; $stop; sleep 1; rm -rf $m; mkdir -p $m && cp $t/module.prop $t/service.sh $t/n3ldpd $m/ && chmod 755 $m $m/service.sh $m/n3ldpd && chmod 644 $m/module.prop && rm -rf $t; sh $m/service.sh </dev/null >/dev/null 2>&1; sleep 4; cat $m/n3ldpd.log'"
if ("$(& $adb shell "su -c 'pidof n3ldpd' 2>&1")" -notmatch '^\d+') { throw "The helper was copied but is not running. Restart the headset; if touch still does not work, please report the lines above." }
Write-Host "`nDone. The helper runs now and starts by itself with the headset. You need the app only for motion trackers."
