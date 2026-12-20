#!/bin/bash
# brightness of the gun area and of the whole picture for each frame of a take
F="/c/Program Files/Topaz Labs LLC/Topaz Video/ffmpeg.exe"; D="C:/Unreal Projects/Shooter - Copy 5.7/Saved/Trailer"
for n in "$@"; do "$F" -v error -framerate 60 -i "$D/$n/%05d.png" -vf "crop=700:500:1100:580,scale=175:125,signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=lum_$n.txt" -f null - ; "$F" -v error -framerate 60 -i "$D/$n/%05d.png" -vf "scale=240:135,signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=all_$n.txt" -f null - ; done
