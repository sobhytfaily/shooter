#!/bin/bash
# sheet.sh out.png cols name/frame ... : contact sheet of filmed pictures
S="C:/Users/sobhy/AppData/Local/Temp/claude/8949704ba9e346f2/41f9f940-d4da-4901-81c0-5eb8346a9a6c/scratchpad"; D="C:/Unreal Projects/Shooter - Copy 5.7/Saved/Trailer"
o=$1; c=$2; shift 2; w=$((1800/c)); h=$((w*9/16)); n=$#; r=$(((n+c-1)/c)); N=$(basename $o .png)
{ echo "<body style='margin:0;background:#000;display:grid;grid-template-columns:repeat($c,${w}px)'>"; for i in "$@"; do echo "<div style='position:relative;width:${w}px;height:${h}px'><img src='file:///$D/$i.png' style='width:100%;height:100%'><b style='position:absolute;left:4px;bottom:2px;color:#ff0;font:13px sans-serif;background:#000'>$i</b></div>"; done; } > $S/art/$N.html
bash $S/shot_html.sh $N.html $N.png $((w*c)) $((h*r)) | tail -1 | cut -c1-60; cp $S/art/$N.png $o
