# After the handover (main session, 2026-12-19)

- OilTown is copied into the main project and connected: both menus, minimap, opening view, loading screen, cook list. Edit the main project's copy from now on.
- The 80 % attacker win rate was not the map. Bots aimed 1.5 times worse with the AK, which only the defenders carry. With that eased and team tactics for the bots, attackers won 30 of 51 rounds (59 %).
- Ladder links: both ends on walkable floor, rebuild the navigation after moving one.
- New since then: flashbangs (instead of smoke), bots use ladder tops as lookouts.
- Attackers won too often (65 %) because the bots never defused, not because of the map or the rifles (both kill in the same time). Fixed in the code; now 43 % over 44 rounds. No retuning of cover or starts needed.
- The finished visuals of the map are still to be imported. Afterwards: navigation, minimap if the outline changed, and the same bot matches again.

## Collision rebuilt on 2026-12-19 (after the import)

The plain blocks inside the houses (`Grey/bld`) and on the porch posts (`Grey/posts`) are gone; houses, doors, wall slabs, landmarks
and the dark filling are solid themselves, with their exact shape. The border boxes (`Grey/edge`, moved 1.5 m back) and the fillings
of the wrecks (`Grey/clip`) stop bodies only. Script: `docs/wave_0.5.0/oiltown_exact_collision.py`. Building the map again with
`MapTools/build.py` brings the blocks back: run the script after it, then rebuild navigation.
