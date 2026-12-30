#!/bin/bash
# build.sh : compiles the forge into Saved/Gloves (Visual Studio, no Unreal)
cd "$(dirname "$0")"; D="$(pwd -W)"; mkdir -p ../../../Saved/Gloves/obj; O="$(cd ../../../Saved/Gloves && pwd -W)"; V=$(ls -d "/c/Program Files/Microsoft Visual Studio"/*/*/VC/Auxiliary/Build/vcvars64.bat | tail -1); H=$(ls -t *.h | head -1); NEW=""
for s in *.cpp; do o="$O/obj/${s%.cpp}.obj"; if [ ! -f "$o" ] || [ "$s" -nt "$o" ] || [ "$H" -nt "$o" ]; then NEW="$NEW $s"; fi; done
B="$O/obj/b_$$.bat"; { echo "@echo off"; echo "call \"$(cygpath -w "$V")\" >nul 2>&1"; echo "cd /d \"$D\""; [ -n "$NEW" ] && echo "cl /nologo /c /MP8 /std:c++20 /O2 /arch:AVX2 /fp:fast /EHsc /MD /openmp:llvm /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /wd4244 /wd4305$NEW /Fo:\"$(cygpath -w "$O/obj")\\\\\" || exit /b 1"; echo "link /nologo /STACK:16777216 /OUT:\"$(cygpath -w "$O/forge.exe")\" \"$(cygpath -w "$O/obj")\\*.obj\""; } > "$B"
MSYS_NO_PATHCONV=1 cmd.exe /c "$(cygpath -w "$B")" 2>&1 | grep -E "error|fatal|unresolved" | cut -c1-300 | head -30; rm -f "$B"
