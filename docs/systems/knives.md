# System: Knives

Everybody always has a knife. It takes no gun slot, needs no ammo, and can be neither dropped nor picked up. From behind one hit kills any enemy, from the front it takes three. Bots don't use it.
First what it does, then how it looks and where the special ones come from.

## Files

| What | Where |
|---|---|
| The knife: in and out of the hand, moves, hits, what the server believes. All numbers in `KnifeRules` | `Source/Shooter/Knife/KnifeComponent.h/.cpp`, one on every `AShooterCharacter` (`GetKnife()`) |
| Hanging the guns, dropping one, `KnifeOut()` | `CombatComponent` (`AttachActorToBackPack`, `CrossOnBack`, `TurnGuns`, `DropWeapon`) |
| The faster feet | `ShooterMovementComponent` (`bWantsKnife`), `AShooterCharacter::GetGroundMoveSpeed` |
| Checking a hit in the past | `LagCompensationComponent::ConfirmKnife` |
| Tests | `Source/Shooter/Dev/KnifeTest.cpp` |

## Buttons

| Action | Key | Controller |
|---|---|---|
| `Knife`: takes it, again brings the gun back | 3 | hold the button that changes guns |
| gun back | 1, 2, wheel | tap that button |
| slash (hold to go on) / stab | fire / aim | the same |
| look at it | F, with nothing to pick up near | the button for looking a gun over |
| `DropWeapon`: lets go of the gun in the hand | N | none: no button and no hold is free. It can be set in the settings |

1 and 2: with one pistol and one bigger gun, 1 is the bigger one and 2 the pistol. With two of a kind 1 is the one that was in the hand last.

## Numbers

| | Slash | Stab |
|---|---|---|
| hits after | 0.13 s | 0.20 s |
| next one after | 0.42 s | 0.85 s |
| reach, eye to the surface of the body | 115 cm | 130 cm |
| so far beside the body | 14 degrees | 7 degrees |

- Measured to the body as it is seen (`SeenMiddle`), not to the hull: the model stands half a metre behind it, so an enemy with the back to you was missed and one facing you was hit from too far away.
- The blade is 18 cm "thick" on top of that. Over the shoulder whoever is under the crosshair is hit as well, if the arm reaches them. A press in the last 0.2 s before the next one is possible is remembered.
- Ready 0.35 s after taking it. Back to the gun: 0.3 s away, then 0.45 s until it fires.
- Whoever kneels (crouched, planting, defusing) is below a level look: the hand comes down on them, up to 45 degrees (`Kneels`). `knife.Kneels 0` shows how it was before: every cut went over them.
- **From behind, right at the back** (85 cm from the eye to the body, `BackReach`; from further away the same button is an ordinary cut) (within 60 degrees of straight behind the target; the server allows 78 for the delay): either button becomes the backstab, a move of its own (`backstab` in KnifeMoves.inl; `stab` for a knife without one). The knife turns in the hand first and points down, then comes the blow: it hits after 0.33 s, the next one is possible 1.05 s after it began, and it always kills. Whose back it was counts when the move begins (`NoteBacks`, on the server): turning round or running on (up to 170 cm, `BackFollow`) while the knife is on its way saves nobody. Others hear only the blow, 0.08 s before it lands. Everything else takes a third of full health, so three hits kill (`FrontHits`, `BehindAngle`, `BehindSpare`).
- Pace: 1.08 times that of the bare pistol, walking and sprinting. Attacks don't stop a sprint.

## Rules

- Teammates: in Search and Destroy a knife hurts and kills them as bullets do (an enemy in reach always comes first), in the other modes never. Spawn protection and the quiet phases of Search and Destroy still hold. Attacking ends one's own protection.
- Nothing is hit through a wall. A blow that meets one leaves a tiny scratch, and props break.
- Taking it cuts a reload short. In the middle of a swap or a throw it comes as soon as the hands are free (up to 1.2 s).
- A grenade, the bomb, a ladder, the flag or a gun picked up: the knife is gone at once. Afterwards the gun is in the hand.
- No gun at all: the knife comes by itself, also after a throw, the bomb or a ladder.
- The gun of before hangs on the back or the thigh. Of two long ones the second hangs the other way round, so they cross; a second pistol goes on the left leg.
- A dropped gun keeps its camo, attachments and rounds, and anybody can take it. It lies there as long as every dropped gun (`DestroyWeaponTime`), then it is gone. That includes the starting pistol, which goes with its owner only when they die with it.

## Online

- The owner is ahead: draws, strikes and puts away at once and tells the server (`ServerTake`, `ServerAttack`, ...). Each change has a number, so a late answer never undoes a newer one. Where the two differ the server says so (`ClientIs`) and the owner follows.
- Everybody else gets `bOut` and `Seen`: one byte with the move and a counter, so the same move twice starts anew. The wall marks others see they find by themselves.
- The owner's machine finds who was hit, at the moment of the hit. The server believes it only if the knife is out, an attack runs that has not hit yet (one hit each, no faster than the numbers above), the eye is within 2.6 m of where the server has it with no wall between, and the body was within reach then, with nothing in between, looked up in the past like a shot.
- The pace is flag `FLAG_Custom_2` of every move, like sprinting. The server allows it while the knife is out, and for 0.8 s around that.

## Kills

`LastDamageCause` is `CauseKnife`, the gun for the levels is "other": score, XP and daily tasks count, no gun gets anything. The levels server knows "other" already.
The kill feed shows `/Game/BluePrints/HUD/WeaponIcons/T_Gun_Knife_Field` if it exists, or else a plain painted blade.

## Sounds

`/Game/Sound/Knife`: `Knife_Draw_1`, `Knife_Swing_1..4`, `Knife_Stab_1..2`, `Knife_HitBody_1..3`, `Knife_HitWall_1..3`, `Knife_Away_1`. Whatever is there is played, one after the other of a set; what is missing is silent.
Without its own sounds a hit uses those of a bullet that meets a body or a wall.

## Looks

- Eight knives: field (everybody has it), bayonet, karambit, butterfly, kukri, stiletto, tanto, dagger. `KnifeLook::All()` holds the pieces, the joints and where the guard is. The meshes are made by `docs/weapons/knives/make_knives.py` out of `shapes.py`.
- Eleven finishes, in `docs/weapons/knives/finishes.txt`, each a piece of shader code for blade, metal parts and handle. `FINISHES=magma make_knives.py` makes only those materials (`Finishes/M_Finish_*`). The colour sheets of the plain knives are in `metals.txt`.
- The finishes have their own helpers, `docs/weapons/knives/helpers.hlsl`. Chance comes from a small picture (`Textures/T_Knife_Dust`, made by the script, read exactly with no blending), not from a calculated number. A calculated number loses its last digits when the time has grown large; then the two sides of a square get different values and the square shows (this cut the lightning of Thunderstorm). A pattern made of separate things (drops, stars, scales, sparks) must also look at the neighbour squares.
- For a finish: `Way2` = centimetres along and across the blade, bent with the karambit and the kukri. `Wrap` = the handle unrolled without a seam. `Over` is already added to `p` on the blade so that the pattern runs over its back; a shape that must stay true (the moon) takes it off again. `g.fine(waves)` and `g.grain(p, waves)` fade out what is smaller than a pixel, so nothing flickers when the knife moves. Each pixel is painted three times; soft clouds go under `if (First)` into `K0` to `K5` and are calculated once.
- First person: `KnifeHands.*`. Holds and moves are text, `KnifeMoves.inl`; a development build reads it again while it runs. The wrist never bends more than 24 degrees from the forearm.
- Third person: `FKnifeWork` in `ShooterAnimInstance.*`. The upper body holds and moves the knife by itself, for everybody who is seen; the wrist stays within 35 degrees.
- Weapon block of the HUD: with the knife out its silhouette stands where the gun in hand stands (`T_WeaponIcon_Knife_<knife>`, drawn from the models by `make_silhouettes.js`, brought in by `make_icon.py`).
- Pictures for the WEAPONS page: `Cards/T_Knife_<knife>_<finish>`, brought in by `make_cards.py`.

## Whose is it

- A special knife is `<knife>.<finish>`, for example `karambit.opal`, under the gun `knife` on the levels server. It comes only out of packs (see [packs](packs.md)).
- WEAPONS has a row KNIFE if the server gives knives out. What is chosen there is kept like a camo (`PutCamo("knife", ...)`) and told to the host with the guns (`PlayerGuns`). It counts from the next life, in Search and Destroy from the next match.
- Everybody's game asks the levels server itself before it shows somebody's special knife (`UKnifeComponent::MayShow`). Until it hears a yes, and after a no, it shows the field knife. No finish changes anything about a hit.

## Tests

- `knife.Truth` (host, in a match with bots): checks all of the rules above by itself and says `done: n checked, m wrong`.
- `Shooter.Knife <name> [finish]`: another knife in the own hand.
- `Shooter.Test.KnifeState`: what every player holds, as this machine sees it. `Shooter.Test.KnifeCheat far|eye|none|twice` on a client: hits that never were.
- `gun.Truth` measures the pace of guns: only with the gun in the hand.

## Motion of the hand (2026-12-25)

Two files, both read again by a development build while it runs:
- `KnifeMoves.inl`: where the hand goes (`at`, `aim`, `view`, sounds). `smooth` runs through all keys without a jump in speed or push. `FWeight` gives the hand weight: the arm follows quickly, the wrist a moment later.
- `KnifeTracks.inl`: what the knife does in the hand and what every finger does, 60 rows a second. Planned, never written by hand: `docs/weapons/knives/hands`.

The planner has the real shapes: the glove's skin (`Saved/Hands/plain.json`) and the knives (`Saved/Knives/meshes`, the `.mesh` files of `knife_models.py`).
- `hold.js`: how each knife lies in the fist. Pushed out of the palm, fingers and thumb closed on the surface.
- `moves.js`: what the knife does, per knife and move: spins, joints, tosses (`flights`, real gravity), and what each finger would like (`w` wrap, `h` half, `l` loose, `s` half stretched, `f` stretched).
- Thumb: `thumb_at` in `KnifeMoves.inl` says where its tip lies in the closed hand (bent, on the fingers or by the ring), `thumb_pull` how much that counts. Never let it stretch across the handle.
- Between the tricks nothing stands still (`make.js`): the knife rocks a few degrees between the fingers, and at the times in `regrip` the fingers shift their grip one after the other.
- A toss turns already before it leaves the hand and still a little when it is caught (`on`, `off`).
- `plan.js`: the way of every finger through the whole move. It knows what comes and gets out of the way in time, then the way is made smooth.
- `make.js`: `node make.js karambit butterfly:draw` plans, says where skin is deeper than 1.5 mm in steel, and draws a sheet into `Saved/Knives`. `pack.js` then writes `KnifeTracks.inl`.
- After a change of `at` or `aim` plan that move again, or a toss no longer lands in the hand.

Every knife has its own pull-out (0.9 to 1.1 s, cuts after 0.35 s as before): field swings up, bayonet one-turn toss, karambit two turns on the finger, butterfly opens, kukri swings up heavily, stiletto snaps out, tanto is flicked and rolled, dagger flips out of the reverse grip.

- The turning steel pulls at the hand: a throw pushes the wrist back, a catch takes it along; in the air it pulls at nothing.
- Between two of the 60 rows the game runs in a curve (`FKnifeGrasp::Along`), so there is no kink at any picture rate.
- A move that is cut short blends fingers and knife into the next one.
- Others see the same way of the knife from their fist (`ShooterAnimInstance`), their fingers stay closed.
- Rules for an inspect: a dip before every throw and at every catch, tosses inside the picture, the flat of the blade to the eyes and never the back of the glove.
- Looks changed on 2026-12-25: karambit = in the middle half a turn round the finger into the long grip (claw ahead of the fist, thumb on the handle, `longGrip` in moves.js), then one and a half turns home; bayonet = after the toss one full turn on the open palm; dagger and field knife = the hand stays higher at the catches and the throws are lower, so the knife never leaves the picture.

### Added the same day

- **Sizes and holds are settled** (`size`, `at`, `lean`, `left...` at the top of `KnifeMoves.inl`, sections `any`, `karambit`, `kukri`, `butterfly`, `stiletto`): they were tried in the game and approved. Every move starts and ends exactly there.
- `left`, `left_aim`, `left_curl`, `left_thumb`, `left_wide`: the free hand. It rests beside the knife and takes part in some looks; never let it float at the edge of the picture.
- `weight a b`: how fast arm and wrist follow, beats a second. Higher is snappier. No quick wrist flicks to drive a spin: they shook the whole hand by centimetres. The knife turns, the hand stays calm.
- `slash_left2`, `stab2` and so on are further versions of a move; they come in turn.
- `backstab`: the kill from behind, one for each knife (the karambit goes once round the finger and has its own hand, the rest share `any`; what the blade does in the fist is planned for all eight, `flip` and `ringed` in moves.js, and the kukri also rolls over so that its belly leads). The knife is flipped into the reverse grip, a hammer blow goes into the back, it is ripped out and flipped home: never a poke with the point forward, that was tried and looked weird. Contact at 0.33 s for all eight (`BackHit`), back in the hold at about 1.15 s. The free hand takes the shoulder and lets go when the body falls. Aimed at the neck of somebody who stands 1 to 1.7 m away.
- Butterfly: the hand leads every swing by a few degrees and a centimetre or two and gives way when steel lands. The handles are simulated against that very hand, so a change of `at` or `aim` there needs the swing worked out anew, not only `make.js`.
- Stiletto, inspect (new on 2026-12-26, `stilettoShow` in moves.js): the knife never leaves the hand. The forearm turns over while the blade shuts, and it springs out on the other side; the third time with a jab forward, then a long look with two half rolls between thumb and first finger, and one more shut and open on the way down. The blade's own times are `SHUT` (4 pictures) and `FIRE` (3 pictures), 60 a second; the pull-out uses the same fast spring. The hand's keys are written by `stiletto_keys.js` (never by hand): each turn starts just before the blade shuts, runs through in one go and overlaps the next, and the knocks of the blade are a quarter of the first version (`KNOCK=.25`; the turns `SWING=.75`, the jab `JAB=.4`: the calmer fourth version, 2026-12-26). `stiletto_jitter.js` measures what is left of the hand's shaking while the blade snaps: 0.18 cm in place and 0.36 cm at the fingers, in the first version 0.75 and 1.17.
- Stiletto: the blade locks 0.31 s into the draw. `Knife_Snap` peaks 10 ms after it starts, so its cue stands 10 ms before the lock.
- `left_thumb` is a point the tip of the thumb goes for: the nearer to the hand, the more the last joint bends.
- A blow that meets a body or a wall holds the arm for a moment (the brake is in `FKnifeHands::Tick`).
- Tanto: the blade is drawn over two fingers of the left hand, turned up, dropped into the reverse grip and whipped back. Two fingers and not the open palm, or the others go through the steel.
- `film.js knife out.mp4 "draw@0 inspect@1.3"` films moves without the game. `toss.js` makes the hand throw and catch by real gravity. `holes.js` finds gaps in the models.
- **Versions side by side:** `Saved/Knives/sets/<name>/KnifeMoves.inl` + `KnifeTracks.inl`. F8 in a development build goes through them (knife in the hand), `Shooter.KnifeSet <name>` picks one, without a name the game's own. A set that equals the game's own looks as if F8 did nothing.
- One piece of text in `KnifeMoves.inl` may have 16 kB for the compiler, all together 64 kB: hence the cuts `)KM"` / `R"KM(`.
- Every knife has sounds of its own: `Knife_<what>_<Knife>_<n>` before `Knife_<what>_<n>`.
