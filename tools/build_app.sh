#!/bin/bash
# Builds the headset app (package/headset/n3ldp.apk) without Gradle. Run from the project root in Git Bash. Needs Android Studio's Java, an Android SDK and the NDK.
# Signed with signing/n3ldp.jks if that is there (updates must be signed with the same key), else with a new test key.
set -e; S="$LOCALAPPDATA/Android/Sdk"; B="$S/build-tools/35.0.0"; J="$(cygpath -w "$S/platforms/android-34/android.jar")"; O=build/app
export PATH="/c/Program Files/Android/Android Studio/jbr/bin:$PATH"
NDK=$(ls -d "$S"/ndk/27.0.12077973/toolchains/llvm/prebuilt/windows-x86_64/bin)
mkdir -p $O/cls2 $O/gen $O/lib/arm64-v8a
"$NDK/clang.exe" --target=aarch64-linux-android29 -O2 -s -shared -fPIC -Wall -Wextra -o $O/lib/arm64-v8a/libn3ldp.so src/app/link.c -ldl -lm
"$B/aapt2.exe" compile -o $O/res.zip --dir src/app/res
"$B/aapt2.exe" link -o $O/n.apk -I "$J" --manifest src/app/AndroidManifest.xml --java $O/gen $O/res.zip
P=io/github/gmolargey/n3ldp
javac -Xlint:none -source 8 -target 8 -bootclasspath "$J" -classpath "$(cygpath -w "$B/core-lambda-stubs.jar")" -d $O/cls2 src/app/java/$P/*.java $O/gen/$P/R.java
java -cp "$(cygpath -w "$B/lib/d8.jar")" com.android.tools.r8.D8 --release --min-api 29 --lib "$J" --output $O $O/cls2/$P/*.class
(cd $O && "$B/aapt.exe" add n.apk classes.dex lib/arm64-v8a/libn3ldp.so >/dev/null)
"$B/zipalign.exe" -f 4 $O/n.apk $O/m.apk
K=signing/n3ldp.jks; W=signing/password.txt
if [ ! -f $K ]; then K=$O/test.jks; W=$O/test.txt; echo android > $W; [ -f $K ] || keytool -genkeypair -keystore $K -storepass android -alias n3ldp -keyalg RSA -validity 9000 -dname "CN=test" 2>/dev/null; fi
java -jar "$(cygpath -w "$B/lib/apksigner.jar")" sign --ks $K --ks-pass file:$W --out package/headset/n3ldp.apk $O/m.apk
rm -f package/headset/n3ldp.apk.idsig; echo built package/headset/n3ldp.apk
