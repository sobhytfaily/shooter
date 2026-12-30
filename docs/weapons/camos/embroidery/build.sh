#!/bin/bash
# build.sh : compiles the embroiderer into Saved/Embroidery (Visual Studio, no Unreal)
cd "$(dirname "$0")"; D="$(pwd -W)"; mkdir -p ../../../../Saved/Embroidery/obj; O="$(cd ../../../../Saved/Embroidery && pwd -W)"; V=$(ls -d "/c/Program Files/Microsoft Visual Studio"/*/*/VC/Auxiliary/Build/vcvars64.bat | tail -1); B="$O/obj/b_$$.bat"
{ echo "@echo off"; echo "call \"$(cygpath -w "$V")\" >nul 2>&1"; echo "cd /d \"$D\""; echo "cl /nologo /MP4 /std:c++20 /O2 /arch:AVX2 /fp:fast /EHsc /MD /openmp:llvm /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /wd4244 /wd4305 embroider.cpp ..\\..\\..\\characters\\gloves\\image.cpp /Fo:\"$(cygpath -w "$O/obj")\\\\\" /Fe:\"$(cygpath -w "$O/embroider.exe")\" /link /STACK:16777216"; } > "$B"
MSYS_NO_PATHCONV=1 cmd.exe /c "$(cygpath -w "$B")" 2>&1 | grep -E "error|fatal|unresolved" | cut -c1-300 | head -30; rm -f "$B"
