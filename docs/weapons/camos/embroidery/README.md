# Painted camos: Red Silk (AK-47) and Khokhloma (Dragunov)

Two camos are one big picture along the whole gun instead of a pattern from formulas. Everything in them is drawn by our own code, no outside pictures.

1. `build.sh` builds the painter. From this folder: `embroider.exe <redsilk|khokhloma> <pixels per cm> [see]` (it lies in `Saved/Embroidery`).
   With `see` it only makes previews; without, it writes the colour picture (relief in alpha) and the marks (gold, fire, direction).
   Used for the game: `redsilk 120`, `khokhloma 100`.
2. `bring_in.py` imports both pictures to `Weapon/Camos/Pictures`. They must never stream: the shader reads them by its own size, and the game would load a blurry copy.
3. `make_camos.py` with `CAMOS=redsilk,khokhloma` builds the materials (`Pic` and `Note` in `looks.txt`). Then photograph the gun in the hand in 4K, twice: the first run is white while the material compiles.

- The picture is pinned to real centimetres of the gun (`q /= Big_`). Change the canvas (`X0`, `X1` in `embroider.cpp`) and the same numbers in `looks.txt` together.
- `ruler` draws a centimetre grid on the gun. Eyes and faces belong on flat metal, never on a step.
- Khokhloma's relief fades when the gun is small on the screen; there it only made grey spots.
- The painter needs the gun's shape (`ak.bin`, `dragunov.bin` in `Saved/Embroidery`). Those are bought models: never into the repo.
