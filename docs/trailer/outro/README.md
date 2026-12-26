# The end card of the trailer

288 pictures (4.8 s at 60), made on the processor only: a cut opens the black, the logo stands behind it in metal, the eyes light up, the words come in.

* `logo.raw`: the logo with see-through ground at 2560 x 1440, rgba. `text.raw`: the words "OUT NOW ON STEAM", grey, 2560 x 1440. Both beside the scripts, made with ffmpeg.
* `poly.js`: draws clean outlines from the logo and writes how far every point is from them (`sT.bin`).
* `outro.js from to scale folder [pictures]`: the pictures from..to; with a list at the end only those, as PNG. The first run writes `sE.bin` (the emblem) and its own `sT.bin`: run `poly.js` after it.
