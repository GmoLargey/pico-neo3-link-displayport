#!/bin/bash
[ -f package/headset/n3ldp.apk ] || { echo "run tools/build_app.sh first"; exit 1; }
# Makes the download (zip) and the public source tree in build/release. Run from the project root in Git Bash, after tools/build.sh.
set -e; V=$(sed -n 's/^version=//p' package/headset/module/module.prop | tr -d '\r'); O=build/release; N=Neo3Link-DisplayPort-$V
rm -rf "$O/$N" "$O/public" "$O/$N.zip"; mkdir -p "$O/$N" "$O/public"
cp -r package/. "$O/$N/"; cp LICENSE "$O/$N/LICENSE.txt"; cp THIRD-PARTY.txt "$O/$N/"; cp tools/README-download.txt "$O/$N/READ ME FIRST.txt"
sed -i 's/$/\r/' "$O/$N/LICENSE.txt" "$O/$N/THIRD-PARTY.txt" "$O/$N/READ ME FIRST.txt" "$O/$N/extras/menu binding/How to install.txt"
(cd "$O" && "/c/Program Files/7-Zip/7z.exe" a -tzip -mx9 -bso0 "$N.zip" "$N")
cp -r package README.md LICENSE THIRD-PARTY.txt .gitattributes "$O/public/"; printf 'build/\nsigning/\n' > "$O/public/.gitignore"
mkdir -p "$O/public/src/headset" "$O/public/tools"; cp -r src/common src/driver src/mirror src/app "$O/public/src/"; cp src/headset/n3ldpd.c "$O/public/src/headset/"
cp tools/build.sh tools/build_app.sh tools/env.sh tools/gen_hand.py tools/glb.py tools/release.sh tools/README-download.txt "$O/public/tools/"
echo "$O/$N.zip"
