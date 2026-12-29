#!/bin/bash
[ -f package/headset/n3ldp.apk ] || { echo "run tools/build_app.sh first"; exit 1; }
# Makes the download (zip) and the public source tree in build/release ("public": only the source tree). Run from the project root in Git Bash, after tools/build.sh.
set -e; ver() { grep -oE "[ ,]$1 = \"[^\"]+" src/window/headset.cs | cut -d'"' -f2; }; V=$(ver Version); A=$(ver AppVersion); grep -q "versionName=\"$A\"" src/app/AndroidManifest.xml; [[ "$V" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-beta\.[0-9]{2})?$ ]] || { echo "version $V: write the beta number with two digits (09, 12). GitHub sorts releases of the same day by name, as text, so 9 would stand above 11"; exit 1; }; O=build/release; N=Neo3Link-DisplayPort-$V
rm -rf "$O/public"; mkdir -p "$O/public"
if [ "$1" != public ]; then rm -rf "$O/$N" "$O/$N.zip"; mkdir -p "$O/$N/files"
[ -f "package/Neo 3 Link.exe" ] || { echo "run tools/build_window.sh first"; exit 1; }
cp -r package/. "$O/$N/files/"; mv "$O/$N/files/Neo 3 Link.exe" "$O/$N/"; cp package/headset/n3ldp.apk "$O/Neo3Link-headset-app-$A.apk" # also offered alone, for the headset's own browser
 # one thing to click at the top
 cp LICENSE "$O/$N/LICENSE.txt"; cp THIRD-PARTY.txt "$O/$N/"; cp tools/README-download.txt "$O/$N/READ ME FIRST.txt"
sed -i 's/$/\r/' "$O/$N/LICENSE.txt" "$O/$N/THIRD-PARTY.txt" "$O/$N/READ ME FIRST.txt"
(cd "$O" && "/c/Program Files/7-Zip/7z.exe" a -tzip -mx9 -bso0 "$N.zip" "$N"); echo "$O/$N.zip"; fi
cp -r .github package docs linux README.md LICENSE THIRD-PARTY.txt .gitattributes .clang-format .clang-format-ignore "$O/public/"; printf 'build/\nsigning/\n' > "$O/public/.gitignore"
mkdir -p "$O/public/src/headset" "$O/public/tools"; cp -r src/common src/driver src/mirror src/app src/window "$O/public/src/"; cp src/headset/n3ldpd.c "$O/public/src/headset/"
cp tools/build.sh tools/build_app.sh tools/build_window.sh tools/shader.sh tools/env.sh tools/build_linux.sh tools/release_linux.sh tools/gen_legacy.py tools/gen_hand.py tools/gen_thumb.py tools/gen_hand_device.py tools/gen_controller.py tools/gen_icons.py tools/glb.py tools/release.sh tools/format.sh tools/README-download.txt "$O/public/tools/"
echo "$O/public"
