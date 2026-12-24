#!/bin/bash
# Turns src/driver/picture.hlsl into src/driver/picture_shader.h. Only needed after a change to the shader.
set -e; X=$(ls "/c/Program Files (x86)/Windows Kits/10/bin/"*/x64/fxc.exe | tail -1); mkdir -p build/pc
for s in vs ps; do MSYS_NO_PATHCONV=1 "$X" /nologo /O3 /Qstrip_reflect /Qstrip_debug /T ${s}_5_0 /E $s /Vn kPicture_$s /Fh build/pc/$s.h src/driver/picture.hlsl > /dev/null; done
{ echo "// Generated from picture.hlsl by tools/shader.sh"; echo "#pragma once"; grep -hvE '^//|^ *//' build/pc/vs.h build/pc/ps.h | sed '/^#if 0/,/^#endif/d' | tr -s '\n'; } > src/driver/picture_shader.h
