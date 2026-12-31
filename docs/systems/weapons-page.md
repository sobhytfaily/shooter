# System: Weapons page and your own guns

Menu line WEAPONS: every gun, its level and numbers, and a page to change what is on it. What is chosen there is on the gun in matches.

## In a match

- A gun from its place in the map (Free for All, Team Deathmatch, range), the start rifle in Search and Destroy and the start pistol come with what their player has chosen. Taken from a dead player or off the ground, a gun stays as it was.
- The pickup card shows the gun as this player would get it: the gun white, what is on it amber, and the bars with it counted in.
- Each player's game sends its choice to the host (`UPlayerGuns`, on the player controller). The host puts it on, throws out what does not fit, and asks the levels server (`/v1/guns`) what that player has really opened; what is not opened comes off again. Without the levels server nobody is checked.
- Bots play bare guns.
- `Bare` on the gun: its iron sights, there while the sight place is empty. They give and cost nothing, are not in the list, and the empty item is called IRON SIGHTS. Set in `docs/weapons/attachments.js` ("bare"). The sniper rifle keeps its scope.

- **Changed in the middle of a match** (pause menu, WEAPONS): it counts from the player's next life on. In Search and Destroy it counts from the next match on, everybody goes through a match with what they came with. In the range it is there at once. The host keeps the later choice aside (`UPlayerGuns::Next`) until the new body is there (`Arrived`). It takes a change every five seconds at most.
- While the page is open in a match, the view belongs to it (`AShooterPlayerController::HoldView`): the respawn, the cameras for watching and the opening wait until it is let go. The rest of the screen is moved out of the picture. When the match ends the page closes.
- What was earned in the match that is being played says so. It is there when the server has settled the match.

## One gun: attachments and camos

On top the other guns (click, Q / E, L1 / R1), under them two sides, ATTACHMENTS and CAMOS (click, Tab, Triangle / Y). ATTACHMENTS: the places around the gun; one that is pressed shows below what fits there, pressed again or with Esc it closes. CAMOS: the gun large, the row of cards under it, nothing else in the way of turning it. How camos are made: [camos](../weapons/camos/README.md).

**What fits in a place:** what is open stands on the left, what is still locked on the right. Both sides keep the same order by kind: small dots before holos before scopes, muzzle brakes before silencers, and so on, with a thin line between kinds. The order is `Families` in `WeaponsPage.cpp`; a new attachment that is missing there goes to the end and the log says "has no place in the order".

**CAMOS:** one row of cards that slides, the chosen camo large in the middle. Under it the four kinds: PATTERNS, PRECIOUS, LIVING (earned with the gun) and PACKS (from [packs](packs.md)). Left and right change the camo, up and down the kind, the wheel moves the row. A click puts an open one on; a locked one shows what it takes and how far one is.

**The way back** goes one step at a time (Esc, circle / B, right mouse button): from an open place to the whole gun with all its places, from there to the list, from the list to the menu. What was only looked at is off again. A camo that is not owned stays on the gun as long as CAMOS is open, also while it is turned. Pressing what is worn already changes nothing: X / square or the empty one takes it off.

**The rows** follow a damped spring (`CriticallyDampedSmoothing` in `NativeTick`): they keep their speed from one step to the next. Pictures in a row are drawn without snapping to whole pixels. A camo is painted onto the gun when the row has nearly come to rest, and all paints of a gun load in the background as soon as its page opens.

A camo covers the gun, its magazine, stock, muzzle or silencer, grip and bipod. Sights, lasers, lights and charms stay as they are: glass and reticles must stay readable.

## Where things are

| What | Where |
|---|---|
| The page | `Source/Shooter/Loadout/WeaponsPage.*` |
| The dark room the gun hangs in: lamps, turning, zoom | `Source/Shooter/Loadout/GunStage.*`, materials from `docs/weapons/make_stage.py` |
| What the player has chosen (file `GunSetups`), and the silhouettes | `Source/Shooter/Loadout/GunSetups.*`, `docs/weapons/make_gun_white.py` |
| Bringing it into the match | `Source/Shooter/Loadout/PlayerGuns.*` |
| The ten bars | `Source/Shooter/Weapon/GunStats.*`: worked out from the gun's real values, never written by hand |
| What each attachment gives and costs | `docs/weapons/attachment_stats.py`, run in the editor's Python after `make_attachments.py` |
| What opens when | `docs/levels/make_unlocks.py`: damage, kills or headshots with the gun. `docs/levels/unlock_goals.html` shows all of it |

## Rules for the numbers

A bare gun is exactly as it always was. Nothing is only better, except small things worth a few per cent. Everything together stays within limits (`FAttachSum::Close`): recoil and spread 75 to 125 %, aiming 65 to 120 %, reach 70 to 120 %, reloading 65 to 120 %. Damage never changes.

## Trying it

Development builds: `-LevelsAll` opens everything, `-MyGuns=ar:Silencer_02,Reddot_04;pistol:Laser_02` chooses without the page, `-GunPictures` writes the silhouettes to `Saved/GunPictures`. Playtest scripts keep their choice in a file of their own (`GunSetupsTest`). `drag x y right down` turns the gun.

## Groups (2026-12-30)
Twelve guns, the knife and the gloves stand in six groups: ASSAULT, CLOSE RANGE, SNIPERS, PISTOLS, LAUNCHERS, KNIFE & GLOVES (`WeaponsPage::Groups`). Only the group of the chosen gun is unfolded, the others show their name. A click on a name goes to the gun one was last at in there; up/down and Q/E step through all guns as before and unfold on the way. The strip above an open gun works the same, and so does the list behind a class's cell. A new gun: add its key to its group.
