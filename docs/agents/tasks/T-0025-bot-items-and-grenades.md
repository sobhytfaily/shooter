# T-0025: Pickups, weapon choice and grenades

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B3 |
| Machine | Code on Mac or PC. |

## Goal
Bots compete for the map like players: they grab better weapons, go for ammo and health, and use grenades well.

## Required changes
1. Item value scoring: weapon tier list, need-based value for ammo and health, distance and danger cost.
2. Bots path to map weapons and racks; they know rack respawn times (60 s) and time their return.
3. Equip logic uses the same server functions as players (equip, swap, drop).
4. Grenades: throw at a target behind cover, at 2+ grouped enemies, or at a camper; frag only when no teammate is
   near the target. Smoke grenades to cover a retreat or a flag run. Use the existing hold/release flow.
5. Bots don't waste grenades: cooldown per bot, and the chance comes from the difficulty asset.

## Acceptance criteria
- [ ] Bots upgrade from the starting weapon within about the first minute, and throw grenades at sensible targets.

## Worker report (T-0025)
Files: AI/BotBrainItems.cpp (new: item cache + scoring, Fetch state, weapon-for-range, grenade state machine), AI/BotBrainComponent.h/.cpp (Fetch state appended to EBotBrainState, hooks), AI/BotDifficulty.h/.cpp (ItemSeekRadius, RespawnAwareness, GrenadeChance, GrenadeCooldown, GrenadeAimErrorUU, SmokeChance; all 4 presets), ShooterCharacter.h/.cpp (BotEquipOverlappingWeapon, GetBotLoadout; bots only), PickUps/AmmoPickUp.h (getters GetAmmoWeaponType/GetAmmoAmount).
Behaviour: Roam scans every 2.5-4 s (shared 2 s cache of loose weapons / pickups / racks). Score = want x (1 - dist/ItemSeekRadius) x danger(0.35 if an enemy was seen within 1200 uu in the last 6 s); threshold 1.8. Pistol-only bot: want 8+tier; free slot: tier (>=4); full slots: replace active weapon only if tier >= current+2.5. Ammo pickups for the active weapon scale with need (9x), secondary 5x; BP buff pickups judged by class name (Health/Shield/Speed/Jump). Pickup goes through CombatComponent::EquipWeapon via BotEquipOverlappingWeapon. Racks: first scan records map-placed weapons; bots with RespawnAwareness>0 return near RespawnDelay (60 s) and wait up to 12 s. Weapon choice by range (table in WeaponRangeScore; swap if secondary scores >1.5 higher; checked every 0.75 s). Grenades: check ~1/s, cooldown per difficulty (25/16/11/8 s), chance 8/20/35/50 %. Frag only vs behind-cover (seen <4 s ago), 2+ grouped enemies (600 uu), camper (still 3 s), range 900-3200, ballistic arc solved + verified with PredictProjectilePath (low then high arc), landing >=650 uu from self, no ally within 700 of landing, aim error per difficulty. Smoke when health <40 % and an enemy is visible 700-2500 uu away; then 6 s of backing off. Throw = GrenadeButtonPressed, 0.6 s hold, GrenadeButtonReleased (normal hold/release path, aim via look override).
Radii: used 650 uu self-safe distance (> outer 550 of hand frag).
Deviations: AmmoPickUp.h getters added (not in a write-set list); smoke for a flag run not done (the game blocks throwing while holding the flag).
Build: succeeded (UBT ShooterEditor Win64 Development). Unverified in editor.

