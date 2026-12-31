# System: Gloves

Fourteen pairs in three cuts (Driver, Sport, Moto), colours and materials only, no effects. How they are made: [characters/gloves/README.md](../characters/gloves/README.md).

## Rules
- "gloves" is kept like a gun whose camo is the pair, the same way as "knife": in the setups, in every class and on the levels server. None = the soldier's own (STANDARD).
- They only come out of packs, look MYTHIC like the knives, and a pair is never won twice: Standard 0.4 %, Match Grade 1 %, Custom Shop 2 %, the same as the knives and on top of the knife's own odds (until 2027-01-01 it was double that). All pairs are equally likely.
- A game that does not know them never gets one: it has to send `gloves: true` (`docs/levels/server/levels.py`). The server is updated first, then the game.
- All cuts end under the sleeve.
- They change nothing about play.

## Where things are
| | |
|---|---|
| `ShooterComponent/Gloves` | the table of the pairs, their meshes and materials, own hands and others' hands |
| `Knife/KnifeComponent` | which pair a player wears (`Gloves`, replicated), whether it may be shown (`MayShow`), `ShowGloves` |
| `Loadout/GunStage`, `WeaponsPage`, `PacksPage` | the pair in the menu, on the class page and in a pack |
| `Characters/Gloves/Body` | what others see: `SK_Soldier_*_Bare`, `SK_Glove_*_Body` |

## On the soldiers
The soldiers wear mittens that are bigger than the first-person hand, and no glove fits over them. So each soldier exists once more without his hands (`_Bare`, `make_gloves.py`, `DO=body`), and the glove once more in his size (`forge worn`). `UKnifeComponent::ShowGloves` puts both on. The player's own body wears them too: it is seen in third person, and in first person the glove hides with it (`UBodyGlove` copies who may see the body every picture); the own shadow is always made from the whole soldier. The plain soldier stays for everybody without gloves and while one is still being printed by the drone. A fallen body keeps the gloves until it fades.

**Finger length.** The soldier's finger bones are a mitten's: every finger as long as the middle one, the thumb 13 cm. A glove skinned straight to them gets claws as soon as a finger bends, however it is fitted at rest. So the glove is a `UBodyGlove`: every picture it takes the hand and the bend of each joint from the body and keeps the length of its own fingers. Where its joints are is in `BodyGloveJoints.inl`, written by `forge worn` (last argument); all three cuts share them. After a change there: build the game and run `DO=body`.

Judge it with bent fingers (knife, pistol, rifle), from close up. The knife fist's thumb and the pistol's left hand are posed in `ShooterAnimInstance.cpp` (`HoldKnife`, `UpdateHandsPush`), for all soldiers.

After a change to a soldier's mesh, or a new soldier: run `DO=body` again. Each outfit's sleeve ends somewhere else: `SLEEVE` in `make_gloves.py` has the line for each, read from the `[Trim] piece` lines in the log (past the closing edge's start, before the glove's). A wrong number leaves thorns or a torn sleeve. Look at the wrist from behind the elbow and from outside (`orbit me 60 60 330 0 48 45`, `orbit me 80 60 130 0 48 45`), for every outfit (`wear side look`, also on Black Ice). The glove's cuff bends with the forearm but rolls with the hand (`UBodyGlove`), so it reaches far into the sleeve. A soldier without a `_Bare` mesh simply shows his own hands.

## Trying it
`gun.Glove heatwave` (empty takes them off), `con` in a playtest script. Two players: others' gloves show once this machine has logged in to the levels server.
