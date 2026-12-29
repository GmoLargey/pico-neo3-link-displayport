#!/bin/bash
# Makes the public Linux download in build/release. Run from the project root in Git Bash, after tools/build_linux.sh in Linux. Contains nothing of PICO's.
set -e; V=${1:-preview14}; O=build/release; N=Neo3Link-DisplayPort-Linux-$V; D=$O/$N; rm -rf "$D" "$O/$N.tar.gz"; mkdir -p "$D/n3ldp/bin/linux64"
cp linux/start.sh linux/check.sh linux/measure.py "$D/"; cp linux/README.md "$D/README.md"; cp LICENSE "$D/LICENSE.txt"; cp THIRD-PARTY.txt "$D/"
cp build/linux/driver_n3ldp.so "$D/n3ldp/bin/linux64/"; cp -r package/pc/n3ldp/resources "$D/n3ldp/"
sed 's/"11584\.\*"/"*.*"/' package/pc/n3ldp/driver.vrdrivermanifest > "$D/n3ldp/driver.vrdrivermanifest"; cp package/pc/n3ldp/distortion.ini "$D/n3ldp/"
sed 's/^renderScale = .*/renderScale = 0.8/' package/pc/n3ldp/n3ldp.ini > "$D/n3ldp/n3ldp.ini"
sed -i 's/"renderResolution": 1.5/"renderResolution": 0.8/' "$D/n3ldp/resources/settings/default.vrsettings"; grep -q '"renderResolution": 0.8' "$D/n3ldp/resources/settings/default.vrsettings" # what "Reset defaults" in SteamVR goes back to
find "$D" -type f ! -name '*.so' ! -name '*.png' ! -name '*.tga' -exec sed -i 's/\r$//' {} +
$(command -v py || command -v python3) -I - "$D/n3ldp/resources/settings" <<'P' # Linux has no PC window, so the picture timing is on SteamVR's page. 11.501 tells the driver of a reset
import json, sys
s, d = (sys.argv[1] + '/' + n + '.vrsettings' for n in ('settingsschema', 'default')); j = json.load(open(s, encoding='utf8')); v = j[0]['values']; k = '/driver_n3ldp/pictureTimingMs'
at = next(i for i, x in enumerate(v) if x['name'].endswith('/eyeDepth')); v.insert(at, dict(name='/settings' + k, type='float', control='slider', label='Picture timing (ms)', min=k + '/min', max=k + '/max', detent=k + '/snap', step=0.5, decimals=1, advanced_only=True))
json.dump(j, open(s, 'w', encoding='utf8', newline='\n'), indent=1, ensure_ascii=False); q = json.load(open(d, encoding='utf8')); q['driver_n3ldp']['pictureTimingMs'] = 11.501; json.dump(q, open(d, 'w', encoding='utf8', newline='\n'), indent=1)
P
grep -q '"\*\.\*"' "$D/n3ldp/driver.vrdrivermanifest"; grep -q '^renderScale = 0.8$' "$D/n3ldp/n3ldp.ini"
tar -C "$O" --owner=0 --group=0 --numeric-owner --mode='u+rwX,go+rX,go-w' -czf "$O/$N.tar.gz" "$N"; echo "$O/$N.tar.gz"
