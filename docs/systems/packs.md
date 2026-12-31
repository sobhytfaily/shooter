# System: Packs

A pack holds one camo for one gun. Packs are earned, or bought with brass, the money of the game. Brass comes from the tasks of the day.

## Rules

- **Won by:** every fifth player level, and one to begin with. Those are Standard ones.
- **Brass:** the three tasks of a day bring 20, 30 and 50, twice as much at the weekend and on special days.
- **Three boxes.** The page shows the odds of each:

| Box | Brass | Common | Rare | Epic | Legendary | For which gun |
|---|---|---|---|---|---|---|
| Standard | 100 | 62 % | 27 % | 8 % | 3 % | by chance |
| Match Grade | 250 | 10 % | 62 % | 20 % | 8 % | by chance |
| Custom Shop | 400 | 5 % | 47 % | 33 % | 15 % | the player says |

- **Knives:** the rarest of all, red. By the rules in the repository 0.4 %, 1 % and 2 % of a Standard, Match Grade and Custom Shop box; the most common rarity gives them up. The chance is always the same: nothing raises it, not the tenth pack either, and nobody can end up buying a sure one. An older game that does not ask for `knives` never gets one.
- **Gloves** (2026-12-30): as rare a sight as the knives and just as red: 0.4 %, 1 % and 2 %, beside the knife (halved 2027-01-01). The most common rarity gives them up as well, so a Standard box shows 61.2 % common. See [gloves](gloves.md).
- Nobody gets the same camo twice.
- **The chances never move.** Whoever opens many packs is no nearer to a legendary one with the next. A pack that lands on a rarity they have all of pays 60 % of its price back in brass (`brass_back`): 60, 150 or 240. INSIDE shows it beside that rarity.
- After nine packs of a kind without an epic or a legendary one the tenth of that kind is an epic one. It is a legendary one as often as any other pack, not more: so the cheap box is no cheap way to them (about 3,300, 3,100 and 2,700 brass for each legendary one).
- A game older than 0.20.0 cannot show brass that comes back: it is paid all the same, the page says that there is no connection, and is right again when it is opened anew.
- No camo has a fixed price.
- Up to ten packs of a kind can be bought in one go (minus and plus under the price): all of them or none, and the brass goes into the case as one heap.
- OPEN CRATE beside BUY is lit when there is one to open; one press opens it. Holding the mouse anywhere on the page does it too.
- Brass for money: a press on the balance opens the shop, the first press on an offer chooses it, the second one buys. No explaining text there: the user does not want it.
- **The server decides.** It keeps the brass as a list of single entries, takes the price and hands out the pack in one step, rolls, and writes the result down before anything moves on screen. A player who pulls the plug has the camo all the same.
- What comes out of packs cannot be earned by playing with the gun, and the other way round.
- **Brass for money** (Steam wallet) is built and closed: `open` in `shop.py`. How it works: [levels](../levels/README.md).

## Where things are

| What | Where |
|---|---|
| Chances, the roll | `docs/levels/server/levels.py`, tested by `test_levels.py` |
| The tasks of the day | `docs/levels/server/quests.py`; how a kill happened: `Source/Shooter/Levels/KillHow.h` |
| Which camos are in packs, and how rare | `docs/weapons/camos/looks.txt`, `docs/levels/make_unlocks.py` |
| The page and what happens when one is opened | `Source/Shooter/Loadout/PacksPage.*` |
| The case | `Source/Shooter/Loadout/PackCase.*`, `docs/weapons/make_pack_case.py` |
| The brass that flies and the heaps | `Source/Shooter/Loadout/PackBrass.*` |
| The guns in the row of the Custom Shop | `docs/weapons/make_gun_pictures.py`, `/Game/BluePrints/HUD/WeaponIcons/T_Gun_*` |
| Boxes, prices, brass | `crates` and `task_coins` in `docs/levels/server/levels.py`; for money: `shop.py` |
| The sounds | `/Game/Sound/Pack` from `docs/sound/make_pack.py`; `SourceAudio/Pro/pack.py` mixes them. The recordings are bought: they and the mixing script stay out of the repository |

## The tasks of the day

Every day has a theme (Headhunter, Payback, Demolition ...) with a warm-up, a real task and a hard one: 300, 600 and 1,000 XP, and brass. Every seventh finished day, not in a row, makes the next Standard pack an epic or better.

- The server makes a day the first time somebody asks for it and writes it down. Nobody has to do anything. A theme rests for 12 days and then comes with other tasks. `python quests.py 14` shows two weeks.
- They are the same for everybody and change at midnight UTC.
- The host sees how each kill happens (far, close, sliding, in mid-air, leaning, without aiming, almost dead, revenge, first of the match, the leader, through smoke, bomb ticking) and tells everybody with the kill. Every machine reports what it was told; the lower one of the two in the middle counts, never more than there were kills.
- A bot counts as a whole kill here. A day gives its brass only once, so there is nothing to farm.
- During a match the game counts along (`GainedFor` in `LevelSubsystem.cpp`, the same rules as `gained` in `quests.py`) and says at once when a task is done. The server has the last word at the end.
- A new task: a line in `THEMES`. A new way to kill: a bit and a name at the end of `KillHow.h`, `HowKilled` in `ShooterGameMode.cpp`, the name in `HOW`.

## Opening one

Hold for 1.35 s: a hum climbs, the two latches spring open. The light then climbs through the colours and stops at what it is: blue after 0.46 s, purple after 0.92, gold after 1.67, red after 2.77 (`RungAt`). Purple and gold hold the gun back for a while; red stays 6.1 s in all, in a dark red, while the shadows of knives go by behind the case (`WaitFor`, `Beats`, `PackShapes`). For 0.30 s it sinks back into the case, then the case bursts. The better it is, the more rings, sparks and music. The menu music steps back until it is over (`UShooterAudioSubsystem::DuckMusic`). The sounds are cut to these times, so change them together. A press skips the climb.

The gun that comes out can be turned (drag, right stick) and looked at a little closer (wheel, L2 R2, up to `Nearest`). While it is close its name steps back; the two buttons stay.

## Buying one

The price leaves the balance as single casings: they line up, fly over in a stream and land in the open box. Every casing that lands is heard (`Brass_1` to `Brass_10`, real fired casings, never the same one twice in a row), every sixth with a handful (`Handful_1` to `3`). Switching boxes has a sound for each of them (`Switch_0` to `2`, heavier the better the box), the row of guns a tick, not enough brass a dull knock. What lies in the box lies still.

## Trying it

A server on this PC and `-LevelsServer=http://127.0.0.1:<port> -LevelsTest`.
