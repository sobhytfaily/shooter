# Glove skins: the workshop

Gloves are colours and materials: leather, knit, suede, carbon, stitching, piping, patterns. **Nothing glows, nothing moves.** That is for the guns.

| File | What it is |
|---|---|
| `hand.h` | the hand's exact shape, the same formula as `docs/characters/hands/hand.js`. Palm and finger bellies keep its thickness, because every grip was fitted to it |
| `models.cpp` | the three cuts: **Driver** (leather, open knuckles), **Sport** (knit, moulded pads), **Moto** (hard guard, quilted panel, gauntlet over the sleeve) |
| `stuff.cpp` | the materials: nappa, pebble, suede, knit, airmesh, carbon, nylon, croc, snake, satin, rubber, lacquer, brushed metal |
| `skins.cpp` | the designs: a colour for each part, four materials, and a drawing where there is one |
| `forge.cpp` | `forge look <skin> <picture.jpg> [width] [view]`: a studio picture in a few seconds |
| `make.cpp` | `forge make <folder> [model]`: mesh for both hands, flat pieces, baked pictures |
| `worn.cpp` | the glove in the size of the soldier others see (see [systems/gloves.md](../../systems/gloves.md)) |
| `make_cards.py` | the small pictures for the page and the packs |
| `make_gloves.py` | brings all of it into `/Game/BluePrints/Characters/Gloves` |

## From an idea to the game

1. `bash docs/characters/gloves/build.sh`
2. change `skins.cpp`, look with `forge look`
3. `Saved/Gloves/forge.exe make Saved/Gloves/out` (about a minute; only one model: add its name)
4. run `make_gloves.py` in the editor's Python (12 seconds)
5. in the game: `gun.Glove cognac`; empty takes them off

## What was learned

- The studio picture is brighter than the game. Colours are chosen for the game: deep and a little dull, white never above `C9C7BF`.
- Between the pieces of a picture there must be the colours next to them, never black (`fill` in `make.cpp`): the small versions of a picture blend with it, and a glove that is not loaded yet was black.
- Leather looks dead in one flat colour. `make.cpp` dyes it unevenly and lets it go darker in the seams.
- The light of its own in `M_Glove` (`Show`) keeps a hand from going flat or black. Its part from the glove's own colour has to stay small, or strong colours look like plastic.
- Shapes near the thumb: cut them by `Spot::off`, not by the nearest finger, and end the outline before it reaches the thumb. Otherwise the edge gets waves.
- The gloves must take the pose of the arms in the same picture (`RefreshBoneTransforms`, never only `MarkRefreshTransformDirty`): a picture later they slid up to 8.7 cm off the sleeve in a reload. `gun.GloveLate 2` measures it in a run (`[Glove] behind` in the log, must be 0), `gun.GloveLate 1` shows the fault again.
- Embroidery (`sakura` in `skins.cpp`): long stitches from the middle outwards, a thin gold thread round each shape, some flowers seen from the side. Flat pale flowers looked like clip art.
