# Closing the trigger hand on a grip

In an inspect the grip is seen from the side, so middle, ring and little finger have to lie on the gun with their tips on its left panel. The normal hold is made for the eye from behind and stays as it is.

1. In a match with the gun in the hands: `Shooter.Test.Grip <name>` writes the gun's surface and the hand's bones to `Saved/Grips/<name>.txt` (`w_<gun>` during the inspect, `h_<gun>` in the plain hold; the MAC-10 needs the plain hold). `Shooter.Test.HandPose hp` writes the resting hand.
2. `node fit.js w_BP_Glock ...` bends each finger joint by joint until it touches, moves the hand a little on the grip and presses the thumb on. `DOWN` and `LEFT` give the places to try, in cm. The result goes to `fit_<number>.json`.
3. Put the curls and fans into a `shape look_grip<gun>` line and the rest into `close <gun> <shape> <down> <left> <press> <ahead>` in `Source/Shooter/ShooterComponent/InspectMoves.inl`. The game reads the file live in a development run; a package needs a build.
4. Look at it from the side, close up, with a thin and a thick glove, in both inspects. `hand.Fingers <name>` and `hand.Fingers` measure only the gaps between fingers, not whether they hold the gun.

The dumps hold bought models: they never go into the repository. The rocket launcher has no line, its hold already closes.
