# System: Attachments

Everything that can be put on a gun: sights, scopes, a magnifier, silencers and brakes, grips, bipods, lasers, flashlights, magazines, stocks, charms.
Players choose them on the [weapons page](weapons-page.md).
A gun with nothing on it looks, sounds and shoots exactly as before.

## Where things are

| What | Where |
|---|---|
| The table: every attachment, every gun, what goes where | `docs/weapons/attachments.js` |
| Makes models, materials, assets and the places on the guns from it (safe to run again) | `docs/weapons/make_attachments.py` |
| Gives a gun's own stock its material slot `OwnStock`, so it can be hidden | `docs/weapons/split_stocks.py` |
| Our own models, built from exact shapes in the style of the pack | `docs/weapons/own_models.py`, `own_models.json` |
| What each one gives and costs | `docs/weapons/attachment_stats.py` |
| Mixes the silenced shots and the small sounds | `SourceAudio/Pro/quiet.py` (not in the repository) |
| One asset per attachment, `DA_<Name>` | `/Game/BluePrints/Weapon/Attachments` |
| Own copies of the models, with material | `/Game/BluePrints/Weapon/Attachments/Models` |
| What an attachment is | `Source/Shooter/Weapon/WeaponAttachment.h` |
| Putting it on, taking it off | `Source/Shooter/Weapon/WeaponAttachments.cpp` (part of `AWeapon`) |
| The flashlight | `Source/Shooter/Weapon/GunLight.*`; the laser is `LaserBeam.*` |

## How it works

- `AWeapon::Mounts` (blueprint): the places on a gun. Each has a slot, a place on the mesh, the gun's own parts that make room (`Replaces`), and what fits (`Fits`), with a nudge and a rail or riser under it (`Base`) where the gun needs one.
- `AWeapon::Attached` (replicated): what is on. One thing per slot. The server calls `Attach(What)` / `Detach(Slot)`; every machine then runs `ApplyAttachments()`, which first puts the gun back to its blueprint values and then adds everything again. So the order does not matter and nothing piles up.
- It stays on the gun: dropped, picked up, on the back.
- `CanAttach(What)` says whether something fits. A menu can list `Mounts` for a gun and show only that.

What an attachment can change today:

| Kind | Effect |
|---|---|
| Red dots, iron sights | another window to aim through, no zoom |
| Combat scopes, magnifier | zoom 2x to 4x with the lit reticle of the machine gun's sight |
| Long scopes | full-screen scope, mouse wheel steps (4 / 8 / 14) |
| Silencers | other shot sounds for each gun, no flash, bots hear it only at 35 %, echo and far report much quieter, barrel gets longer |
| Brakes | flash moves to their end; the flash hider leaves 45 % of it |
| Grips | the left hand holds them, in first person and from outside |
| Laser, flashlight | on the laser key. The laser gives the Glock laser's tighter hip fire. Its colour is "tone" in attachments.js (none = red): beam, dot, glint and the lamp in the HUD follow it. Not on the launchers. The beam fades out over 30 m, the dot from 25 to 60 m (`LaserBeam.cpp`) |
| Magazines | more rounds, slower to load and to raise |
| Stocks | take the place of the gun's own one |
| Charms | looks |

On top of that, each has shares for recoil, spread, speed of aiming, reach, reload and rounds. See [weapons page](weapons-page.md).

## Our own models

Pieces that start with `UA_` are built from nothing by `own_models.py`: run it (`python docs/weapons/own_models.py`), then `make_attachments.py`. Only the models that changed are built again, into `/Game/BluePrints/Weapon/Attachments/Own`.

- Colours come from one small picture, `own_palette.png`. Every face has one colour.
- Each mesh has two material slots and uses only the second. The machine gun paints slot 0 of its parts with its camo, so our colours stay.
- Magazines sit over the gun's own magazine and hide it, and move with its bone. Their shape is in the axes of the gun.
- A drum's round face looks along the barrel. On the AK and the rifle it hangs tilted, as the gun's curved magazine has to fit inside.
- Stocks are in the axes of the gun too and begin just inside the receiver. `split_stocks.py` gives the gun's own stock the slot `OwnStock`; `"hides": "OwnStock"` in the table hides it. Run it again after `make_ar.py`, `make_lmg.py` or `make_m4.py`. The sniper is cut through by `make_sniper.py` itself, at y -9.6; its stocks start with a plate (`l96()`) a little bigger than that face.
- `attachments.js` still lists items that no gun uses any more: their files exist, the game does not offer them.
- A changed mesh or picture sometimes cannot be saved over the old file ("Error moving file"). Delete that `.uasset` and run it again.

## Charms swing

A charm hangs from its own origin like a small pendulum (`Weapon/CharmSwing.*`): down is down whatever way the gun is held, it stays behind when the gun is pulled along, jumps with the recoil, comes to rest after about a second and a half, and never goes into the side of the gun.
Every machine works it out for itself, nothing is sent. There are two of them for whoever holds the gun: the one on the real gun (`UCharmSwing`, asleep while nobody sees it) and the one on the gun on their screen, which the first-person rig moves with the view (`CharmOnScreen`).
The numbers that decide how it feels are at the top of `CharmSwing.cpp`: `Slower` (longer swings), `Damping` (rest sooner), `Most` (how much of a hard jerk it feels).

## Silhouettes

Every attachment has a white side view, drums half turned and charms from their outer side (`Icon` in its asset, `/Game/BluePrints/HUD/AttachmentIcons`). It appears on the upper left, just after the kill message, when a kill unlocks the attachment (`Levels/UnlockNote.*`, see [levels](../levels/README.md)) and on the end screen; the weapons page uses the same pictures.

A camo that opens in a match is shown as the gun itself wearing it: `T_Gun_<gun>` and `T_Camo_<key>` put together by `M_UnlockCamo` (`docs/weapons/make_unlock_camo.py`).
To make them again, after a new line in `attachments.js`:

1. Next to a copy of `docs/weapons/attachment_icons.html`, `attachments.js` and `own_models.json` put `mods.js`: `var M = {...}`, the triangles of the pack's `SM_Wep_Mod_` models (`get_static_mesh_description(0)`, three `[x, y, z]` for each triangle, name without `SM_Wep_Mod_`). It holds bought models, so never in the repository.
2. Open the page in a browser without a window, 2048 x 2176 (128 for each row of eight), transparent: `chrome --headless=new --allow-file-access-from-files --default-background-color=00000000 --timeout=30000 --window-size=2048,2176 --screenshot=sheet.png file:///...`
3. `docs/weapons/attachment_icons.ps1 sheet.png` cuts and trims them into `Art/AttachmentIcons` (not in the repository either).
4. `make_attachments.py` imports them and puts each on its asset.

`unlock ak Scope_02` or `unlock ak Forest camo` in a playtest script shows the note.

## What the numbers do

Every number changes the gun itself, the same one the weapons page shows:

- Accuracy and hip fire: the cone of the shot (`UCombatComponent::GetSpreadDeg`).
- Recoil: how far the view climbs and swings (`AWeapon::TakeRecoil`), with a bipod less while crouched and still.
- Aim speed: how fast sights and zoom come up, and since 2026-12-24 also when a shot is as true as the sights: until they are up its cone is between the hip's and the aimed one (`GetAimedShare`). A heavy gun comes up slower (`CarrySpeed`).
- Mobility: walking, running, walking while aiming, how quickly you lean (`GetLeanPace`), how high you jump (`GetJumpHeight`: M249 0.90, never enough to put a crate out of reach) and how far you slide (`GetSlidePush`), with the gun in the hands.
- Range: where the damage starts to fall.
- Reload speed: the whole clip.
- Magazine: rounds.
- `gun.Truth` in a match (development builds, host) puts every attachment on every gun, measures all of this and says `WRONG` where the page promises something else. Run it after a change of numbers.

## Trying it

Development builds, as the host, gun in hand: `gun.Attach DA_Scope_01 DA_Silencer_01`, `gun.Detach`. In playtest scripts: `attach`, `detach`, `dummyattach`, `dummydetach`, `otherattach`, `attachlist`.

## Not used, and why

- The sniper's own scope is a part of its own (component `Sight`, `make_sniper.py`), so nine others fit in its place: set "sniper".
- Rails, slip rings and the pack's bodies, barrels, stocks and magazines are parts for building guns, not things to put on one. Rails are used as bases.
- The Glock has its laser built in: no side place.
- On a controller fire mode and laser share one button: a tap changes the mode, holding it switches the laser. On guns without fire modes a tap does it.
- The rifle's holographic sight was part of the body. It is a component of its own now (`Sight`, in `BP_AssualtRifle`), in the same place, so another one can replace it.

## More than one sight on a gun (2026-12-28)

While aiming, the mouse wheel (or B, or a tap on D-pad left) goes to the gun's next sight: zoom steps of the scope first, then past the magnifier, then the canted sight. A short line on the screen says so until it was used once.

- **Magnifier:** made of a foot and a top (`UA_Magnifier_Foot`, `UA_Magnifier_Top`). The top folds to the left on its hinge in 0.24 s, then one looks through the dot or the iron sights in front as if it were not there. In `attachments.js` a fourth word `"fold"` marks what goes along. The hinge stands in `Weapon/AimViews.cpp` and in `MapTools/guns/att_own.h`: keep both the same.
- **Canted sights:** M4, AK and sniper. The mount leans 45 degrees to the right (`"lean": 45`), the gun rolls until the small sight stands upright. Never magnified, also on the sniper. Not on the LMG: its carry handle stands in the way. Boxes of a canted sight and an optic may touch (`GunSetups.cpp`): the place was found by eye, look again with pictures when a long scope is new.
- `AWeapon::AimViews` is the list, made in `WeaponAttachments.cpp`; `AimView` is the one in use. The owner changes it at once and tells the server, everyone else hears it from there. A gun on the ground goes back to the first.
- Others see the magnifier fold. They do not see the gun roll.
- Tests: `aim.State word` prints the sight of every gun as this machine sees it, `aim.Sens low mid high` sets the scope sensitivities.
- After `make_attachments.py` always run `attachment_stats.py`. For a few new sounds run `docs/sound/make_hands.py` with `ONLY` set, or all others are looked at too.

## Reticles

Every sight has its own design, drawn by code in `Source/Shooter/HUD/SightReticle.cpp`. There are no pictures: each shape is drawn with an edge that ends in less than a pixel, so it stays sharp at every resolution.

- Which sight has which design and colour is set in `docs/weapons/attachment_stats.py` (`RETICLES` for attachments, `GUNS` for the sights guns come with). Run that script again after every run of `make_attachments.py`, with no other game or editor of this project open, or some files will not save.
- Keep them quiet: one idea for each, thin lines, a small middle, much free room round it, only a breath of glow.
- Designs whose name starts with `Scope` are for zoomed glass, whose opening is 150 units. The others are in screen units.
- Behind a magnifier the design of the sight in front of it is drawn bigger.
- The weapons page shows the design of the chosen sight above the left end of the strip.

## Balance

`docs/weapons/attachment_numbers.py` holds one plain line and the numbers of every attachment, and the rules behind them: one job each, what helps also costs, and in the same place of a gun none is better than another in everything. Run it with plain Python to check that; `attachment_stats.py` puts it into the game.

- Numbers that work in the game: recoil upwards, recoil sideways, recoil while crouched and still (bipods), spread aimed, spread from the hip, speed of aiming, of moving, of reloading, damage range, rounds.
- The weapons page shows the line and, under it, every gain (amber) and cost (red) of the attachment, worked out from the same numbers (`FGunStats::Effects`).
- Lines for players: short, plain, say what it is for. Nothing about bots or how the game works inside.
- Stocks replace the gun's own: the mount names the material slot of the stock (`ReplacesSlot`), and that part of the gun's mesh is hidden while another stock is on.
- Things that only decorate or cannot be used are not offered: underbarrel launchers that do not fire, the pack's canted iron sights, rail covers, bags and cartridge holders.
- A gun taken from a rack or got at a spawn wears its player's attachments. A gun that lies on the ground keeps those of whoever dropped it (`UPlayerGuns::Taken`).

## Metal (2026-12-26)
- All parts except glass, sights' reticles, lasers, lights and charms share `M_Attach_Metal` through `MI_Attachment` (the pack's sheet) and `Own/MI_UA` (our palette). Greys become dark brushed gunmetal, near black stays polymer, brass and gold are metal, clear colours stay.
- Made by `docs/weapons/make_attach_metal.py`. The metal brings a soft light of its own that goes with the camera, or steel would be black: no map has much to mirror. It fades with distance, so nobody is given away.
- Camos read the part's `Sheet` parameter, so it has to stay.
- Run it alone: the editor cannot save the material while a game of this project runs.

## A 3x or 4x on a sniper rifle, over the shoulder (2026-12-30)
The large scopes are one picture and work from both views (`IsScoped`). A 3x or 4x on a rifle made for a scope (L96A1, Dragunov) used to zoom over the shoulder without going to the sight. Now the eye goes to it as well: `WantsEyeAtSight`, and once the camera is there `bEyeAtSight` counts as first person for everything that asks `IsInFirstPersonView`. Other guns keep their small zoom over the shoulder.

While the hands reload or throw there is no sight and no zoom, whatever is on the gun (`AreHandsOffSights`). With aim held, the sight comes back by itself afterwards.
