#!/bin/bash
# chk.sh video out from every : contact sheet, one picture every n frames
F="/c/Program Files/Topaz Labs LLC/Topaz Video/ffmpeg.exe"; "$F" -y -v error -i $1 -vf "select='gte(n,$3)*not(mod(n-$3,$4))',scale=300:-1,tile=6x8" -frames:v 1 -fps_mode passthrough $2
