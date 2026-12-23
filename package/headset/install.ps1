# Installs the headset helper over adb.
#   (no option)  rooted headset: a Magisk module that starts at every boot, and starts now
#   -NoRoot      starts the helper until the next reboot without root. Experimental: it writes through PICO's own service.
#   -Uninstall   removes it again
param([switch]$NoRoot, [switch]$Uninstall)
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
if ($LASTEXITCODE) { throw "This device lacks PICO's DisplayPort software. The helper is made for the Pico Neo 3 Link only. Nothing was changed." }
Write-Host "Headset found: $($model[0])"
if (-not $NoRoot) {
  Write-Host "Asking for root. If the headset shows a Magisk question, put it on and choose 'Grant'."
  if ("$(& $adb shell 'su -c id 2>&1')" -notmatch 'uid=0') { throw "No root access. The headset must be rooted with Magisk, and 'Shell' must be allowed under Superuser in the Magisk app. Nothing was changed." }
}
$t = '/data/local/tmp/n3ldp'; $m = '/data/adb/modules/n3ldp'
$stop = "pkill -f \`"^[^ ]*(sh|busybox)( [^ ]+)* $m/service.sh *$\`"; pkill -x n3ldpd" # the restart loop first, then the helper
if ($Uninstall) {
  if ($NoRoot) { Invoke-Adb shell "pkill -x n3ldpd; rm -rf $t; echo removed" } else { Invoke-Adb shell "su -c 'touch $m/disable; $stop; rm -rf $m $t; echo removed'" }
  return
}
Invoke-Adb shell "rm -rf $t; mkdir -p $t" | Out-Null
foreach ($f in 'module.prop', 'service.sh', 'n3ldpd') { Invoke-Adb push "$PSScriptRoot\module\$f" "$t/$f" | Out-Null }
if ($NoRoot) {
  Invoke-Adb shell "chmod 755 $t/n3ldpd; pkill -x n3ldpd; sleep 1; setsid $t/n3ldpd --transport=binder >$t/n3ldpd.log 2>&1 </dev/null & sleep 3; cat $t/n3ldpd.log"
} else {
  Invoke-Adb shell "su -c 'touch $m/disable 2>/dev/null; $stop; sleep 1; rm -rf $m; mkdir -p $m && cp $t/module.prop $t/service.sh $t/n3ldpd $m/ && chmod 755 $m $m/service.sh $m/n3ldpd && chmod 644 $m/module.prop && rm -rf $t; sh $m/service.sh </dev/null >/dev/null 2>&1; sleep 4; cat $m/n3ldpd.log'"
  if ("$(& $adb shell "su -c 'pidof n3ldpd' 2>&1")" -notmatch '^\d+') { throw "The helper was copied but is not running. Restart the headset; if touch still does not work, please report the lines above." }
  Write-Host "`nDone. The helper runs now and starts by itself with the headset."
}
