#!/bin/bash
# Builds the PC driver, the tests and the headset helper. Run from the project root in Git Bash.
set -e; source tools/env.sh; mkdir -p build/pc build/hmd
F="/nologo /std:c++20 /O2 /EHsc /MT /W3 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fobuild/pc/"
"$CL_EXE" $F /LD /Febuild/pc/driver_n3ldp.dll src/driver/driver.cpp /link /DEF:src/driver/driver.def hid.lib setupapi.lib ws2_32.lib iphlpapi.lib user32.lib ole32.lib | grep -E "error|warning" && exit 1
if [ -f src/tests/unit.cpp ]; then "$CL_EXE" $F /Febuild/pc/unit.exe src/tests/unit.cpp | grep -E "error|warning" && exit 1; fi # the tests are not in the public source
NDK=$(ls -d "$LOCALAPPDATA"/Android/Sdk/ndk/27.0.12077973/toolchains/llvm/prebuilt/windows-x86_64/bin)
"$NDK/clang.exe" --target=aarch64-linux-android29 -O2 -s -Wall -Wextra -o build/hmd/n3ldpd src/headset/n3ldpd.c -ldl -lm -landroid

cp build/pc/driver_n3ldp.dll package/pc/n3ldp/bin/win64/
cp build/hmd/n3ldpd package/headset/module/

rm -f build/pc/n3ldp_mirror.exe build/pc/n3ldp_hidden.exe
"$CL_EXE" /nologo /std:c++20 /O2 /EHsc /MT /W3 /Fobuild/pc/ /Febuild/pc/n3ldp_mirror.exe src/mirror/mirror.cpp /link /SUBSYSTEM:WINDOWS /MAP:build/pc/n3ldp_mirror.map | grep -E "error|warning" && exit 1
"$CL_EXE" /nologo /std:c++20 /O2 /EHsc /MT /W3 /Fobuild/pc/ /Febuild/pc/n3ldp_hidden.exe src/mirror/hidden.cpp /link /SUBSYSTEM:WINDOWS | grep -E "error|warning" && exit 1
cp build/pc/n3ldp_mirror.exe build/pc/n3ldp_hidden.exe package/pc/n3ldp/bin/win64/
echo built
