# Step 1: what was looked at and measured

Pictures are in `pictures/`: `teams_reference.png` (the Teams town at eye height), `kit_pieces_0..3.png` (the kit pieces I plan to use, each from two sides), `kit_floorplans_*.png` (floor plans of the houses and shops, 1 pixel = 10 cm).

## The player (measured in the game or read from the character blueprint)

| What | Value | Source |
|---|---|---|
| Capsule | radius 32 cm, 158 cm tall, 80 cm crouched | blueprint |
| Walk | 450 cm/s | measured |
| Sprint | 650 cm/s | blueprint; measured again on the greybox |
| Crouch walk | 300 cm/s | blueprint |
| Step height | 50 cm | blueprint |
| Jump | about 143 cm high (jump speed 700, gravity 1.75) | computed; checked on the greybox |
| Camera | about 150 cm above the ground standing, 90 cm crouched | measured |

The brief assumed sprint 600 to 750. With 650 the timing targets need about 112 m between the two spawns, not 100.

## Cover heights used in the plan

| Kind | Height | Meaning |
|---|---|---|
| Crouch cover | 120 cm | hides a crouched player, a standing one shoots over it |
| Standing cover | 190 cm | hides a standing player; too high to jump on |
| Upper level | 350 cm | the one level you can stand on (bridge, terrace, roof) |
| Wall | 450 cm | cannot be climbed |
| Building | 700 cm and more | full cover |

Nothing between 130 and 180 cm is used, so nothing can be climbed by accident.

## The Teams map (the reference)

- Town quarter about 120 x 70 m, built from the `SM_Bld_Shop_*` houses, ruins, barriers, tents and wrecks of `/Game/MilitaryPolygon`.
- Ground: overlapping `SM_Env_Ground_Hill_Flat_Square_01` tiles with material `PolygonMilitary_Texture_02_C_Mat`. The new map uses the same tiles and material.
- Sky and light: one sun (pitch -55.6, yaw 163.7, intensity 2.42, colour 255/175/178), height fog, post process, sky atmosphere, the `PaintedSky_Sunset` backdrop, cloud and light ray effects. The new map keeps these actors unchanged (it starts as a copy of Teams with everything else removed).
- Every kit piece in Teams has its material set by hand to one of the palette materials `PolygonMilitary_Texture_0{1-4}_{A,B,C}_Mat`. Without that the pieces are white. The builder does the same.

## Two things about the kit that matter

1. Only the kit pieces already used in Teams block the player. The others have no usable collision. The new map therefore uses its own copies of 97 pieces in `/Game/BluePrints/Maps/OilTown/Kit/` with collision switched on. The originals are untouched.
2. The village houses 01 to 07 have real rooms, doors and windows. The shop houses are mostly closed boxes with arcades.

## A mistake of mine, already repaired

While making a test map, a save went into `Content/Maps/Teams.umap` of my copy (not the main project). I restored the file from the main project and checked it is byte-identical. The scripts now refuse to save anything but the OilTown maps.
