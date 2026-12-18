#!/bin/bash
# shot_html.sh in.html out.png w h [transparent]
D="C:/Users/sobhy/AppData/Local/Temp/claude/8949704ba9e346f2/41f9f940-d4da-4901-81c0-5eb8346a9a6c/scratchpad/art"; BG=""; [ "$5" ] && BG="--default-background-color=00000000"
timeout 100 "/c/Program Files/Google/Chrome/Application/chrome.exe" --headless=new --no-first-run --no-default-browser-check --user-data-dir="$D/prof" --allow-file-access-from-files --hide-scrollbars --force-device-scale-factor=1 $BG --timeout=${6:-5000} --window-size=$3,$4 --screenshot="$D/$2" "file:///$D/$1" 2>&1 | tail -2
ls -la "$D/$2"
