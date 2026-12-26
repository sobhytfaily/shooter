# Performance

## Measuring
`game.Frames <name>` starts a stretch (and ends the one before), `game.Frames` ends the last one. The log then holds one line for each stretch
(`[Frames]`): usual and mean frame time, the time 99 of 100 frames stay under, the worst frame, what the game, draw and graphics card threads
need, and every hitch with its frame number. Development builds only. Measure alone on the computer: a second game doubles the numbers.

`r.PSO.RuntimeCreationHitchThreshold 4` with `-LogCmds="LogPSOHitching Verbose"` names every shader that was made too late.

Reference, 2026-12-25, 4K, DLSS Balanced, everything on High: Weapons page 5.6 ms (99 of 100 under 7.8), Search & Destroy on Black Ice with
nine bots 3.7 ms (99 of 100 under 5.9), with one picture of 33 ms when a new round puts everybody back.

## First pictures of a camo
The drawing itself was never slow. The first picture of a camo on a computer is: the graphics driver makes its shader programs at that moment, 35 to 45 ms each, and keeps them for good.
So it stutters after an update or on a new computer, and a second look measures nothing. Compare only with camos the driver has never seen.
`AGunStage::Warm` now has them made before: as soon as a gun is opened, `UWeaponsPage::LoadCoats` loads its camos, the nearest to the one that is on first,
and the stage puts one paint per frame on a hidden twin of the gun, which asks the engine to prepare it in the background.
The twins are never drawn. `-NoWarm` turns it off to compare. With everything known to the driver, 38 of 40 camos come in without a hitch and two cost one picture of 37 ms.

## Packs page
What the page and the weapons page need is loaded in the background as soon as the menu is up (`UPacksPage::Prepare`). What a pack holds is built out of sight during the climb of the colours
(`AGunStage::Ready`), because building it at the moment it appears held the picture for half a second the first time.

## Big letters
Letters too big for the shared font texture get one of their own. The engine throws the whole font memory away and rebuilds every widget as soon as there are two of them, which a growing banner at 4K does five times in half a second.
`Config/DefaultEngine.ini`, `[SystemSettings]`: `Slate.MaxFontNonAtlasTexturesBeforeFlush=48`, `Slate.MaxFontAtlasPagesBeforeFlush=3`. That file is not in git: carry it over by hand. Count `FontCache flush requested` in a log to check.
