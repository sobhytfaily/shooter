# First person hands

Gloves with five real fingers, seen only by the player himself. Everybody else sees the bought body.

| What | Where |
|---|---|
| Shape of the glove | `plain.js` (writes `plain.hnd`, `plain.json` into `Saved/Hands`) |
| Onto the sleeves of all seven bodies, colours | `make_hands.py` (`WHO=Soldier02,Pilot` limits it to some); the old ones stay in `FirstPerson/Old` |
| Fingers on a gun | `docs/weapons/fit_fingers.js` with `finger_hints.json`, then `make_holds.py fit` writes `FirstPersonHolds.inl` |
| Free hand, reloads | `Source/Shooter/ShooterComponent/HandShapes.inl`, explained at its top; a development build reads it again while it runs |
| Knives | `docs/systems/knives.md` |

## Rules

- No hard wrist: the hand turns at most 24 degrees away from the forearm (`MostWrist`), the elbow gives way. Outside view 35.
- The sleeve turns with the glove, or it gapes at the wrist.
- `beat` moves the whole gun during a reload: seconds for guns with a magazine, shares (0 to 1) for LMG, Glock and shotgun, which have a reload of their own.
- After a reload the left hand waits on the grip until the reload is really over.

## Ladder, climbing, bomb

There the player sees the own body as it really moves (`TickOwnBody`): the body without head and forearms (`Trunk`) and the first person forearms on it, shapes `rung`, `steady`, `type`. The first person sleeves end at the elbow, so the upper arms are the body's.
Both copies get a large `BoundsScale`: the engine knows their place only from the rest pose, and bent over the bomb the arms were not drawn.

## Checks

`Shooter.Test.ReloadAt`, `Shooter.Test.LoadAt` (a reload held still), `Shooter.Test.Grip` (writes a grip out), `Shooter.Test.ToLadder`, `Shooter.Test.BombSite`.
