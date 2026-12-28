# System: Weapon classes

A player sets up five classes and starts every life with the chosen one: a primary gun, a pistol, smoke or flash, a knife, and for both guns their own attachments and camo.

On for everybody since 2026-12-28. `Shooter.Classes 0` on the host, before the match starts, is a match without them; the default is in `Source/Shooter/Loadout/GunClasses.cpp`.

The host decides for the whole match. A player who joins gets the answer from the host.

## What the player sees

- **WEAPONS opens on the guns and has the tab CLASSES** (Q / E), in the main menu and the pause menu. Left the five classes with their gun, right the class itself in 3D, as sharp as on the weapons page. Under a gun small pictures show what is on it and its camo; a press on one opens that place, + opens the gun. A press on the gun opens [its page](weapons-page.md): the guns it can be changed for on top, its places around it, its camos below. All of that belongs to this class only. A press on the smoke changes it to the flashbang. 1 to 5 choose a class, F2 gives it a name.
- In a match, changes apply from the next respawn.
- **While waiting for the match or a respawn:** a row with the five names. 1 to 5, the arrow keys or the D-pad choose.

## Rules

- Free For All and Team Deathmatch. Not in Search and Destroy (guns are bought there) and not on the range.
- Rocket and grenade launcher only lie on the map. The racks stay as they are.
- A gun without settings of its own in a class looks as on the WEAPONS page. A knife too.
- Only what a player has unlocked is put on: the host asks the levels server, as for guns from a rack.
- A dropped class gun is gone after 45 seconds, unless someone takes it.
- Bots get a gun too (`PlayerGuns::ArmBot`): mostly a rifle, sometimes MAC-10, M1014, M249 or L96A1, another one each life. Bare, without camo.

## Where things are

| What | Where |
|---|---|
| The five classes, what may be in them, saved as `GunClasses.sav` | `Loadout/GunClasses.*` |
| The tab | `Loadout/WeaponsPageClasses.cpp`, the 3D room `Loadout/GunStage.*`; one gun opens in `UWeaponsPage::Open(PC, Gun, Class)` |
| Attachments and camo of a class | `UGunSetups`: `Class` in `On` and `CamoOf`; `AtClass` while a page edits a class |
| Told to the host, checked, handed out | `Loadout/PlayerGuns.*`: `TellClass`, `ServerClass`, `Arm`; the guns come from `FSearchHands::Start` |
| The row of names | `HUD/MatchIntro.cpp`: `ChooseClass` |
| Tests | `Dev/ClassTest.cpp`: `class.Set`, `class.Choose`, `class.State` |
