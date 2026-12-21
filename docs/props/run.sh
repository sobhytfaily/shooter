#!/bin/bash
# bash docs/props/run.sh cut_props.py    runs one of these scripts in the editor (close the editor first)
P="$(cd "$(dirname "$0")/../.." && pwd -W)"
"/c/Program Files/Epic Games/UE_5.7/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$P/Shooter.uproject" -ExecutePythonScript="$P/docs/props/$1" -EnablePlugins=GeometryScripting -unattended -nosplash -nullrhi -log=Look.log >/dev/null 2>&1
grep -aE "\[LK\]|LogPython: (Error|Warn)" "$P/Saved/Logs/Look.log" | sed 's/^.*\[LK\] //' | cut -c1-300
