# Wave 0.5.0 (requested 2026-12-19)

Status: [ ] open, [~] built, not tested, [x] tested, [?] needs the user

## Bugs
- [x] B1 Player sometimes spawns in a broken state: pistol pickup text shows on the pistol already in hand, no crosshair / sight dot; dying fixes it
- [x] B2 Client: holding a grenade and releasing does not throw it (short throw works)
- [x] B3 Holding a grenade while moving: left hand snaps to the right hand
- [x] B4 Jumping lands in a weird pose
- [x] B5 Walk animation plays too fast
- [x] B6 Bots do not shoot inside the house
## Weapons
- [x] W1 Shotgun buff
- [x] W2 Pistol nerf
- [x] W3 Blast radius of grenades and rockets
- [x] W4 Rocket launcher reload
- [x] W5 Grenade cooking: the fuse burns while the grenade is held (added by the user mid-work)
## First person
- [x] F1 Shotgun and AR lower in first person
- [x] F2 Stronger ADS zoom for pistol and SMG
- [x] F3 Lean with Q and E
- [x] F4 Sniper uses its real scope instead of an overlay
## Audio
- [x] A1 Audio settings
- [x] A2 Headshot sound
- [x] A3 Footstep attenuation rework
## HUD
- [x] H1 Minimap (moved to the top right by the user)
- [x] H2 Kill feed shows headshots
- [x] H3 Better winner announcement
- [x] H4 Better team score
- [x] H5 Scoreboard redesign with ping
## Controls
- [x] C1 Key mapping
- [x] C2 Controller mapping
## World and online
- [x] M1 Grenade spawns
- [x] M2 Bots in online matches by a toggle; joining players replace bots
- [x] M3 Server list

- [x] F5 (asked mid-work) The best sight for each weapon type: pistol and SMG get real optics, check the others

**Server list, from the user (M3):** a list of servers to choose from, each with ping and number of players in that session. From the same page you can create one: that opens the hosting page we already have. Join a specific server by picking it. Sessions can be private or public.

## Added while working
- [x] R1 Opening from above, and the same dive after each death (host, online client, all three modes)
- [x] R2 Kill feed in blue and red in team modes
- [x] R3 Controller aim assist (slowdown, follow, soft pull when aiming), off / light / standard. Code: Source/Shooter/Input/AimAssist
- [x] R4 SMG spray opens more: hip 2.6 -> 3.0 deg, per shot .2 -> .28, limit 3 -> 4, kept while aiming .4 -> .5
- [x] R6 Mixed bot difficulty (offline and online): levels dealt out evenly per team
- [x] R5 Controller look was upside down (stick up looked down)

- [x] R7 Team looks: green = soldiers, grey = local fighters; team bases (airfield / town)
- [x] R8 Smaller sights and less zoom on pistol and SMG; no hit marker on teammates
- [x] R9 Grenade boxes as blueprints: BP_PickUpSpawnFrag / BP_PickUpSpawnSmoke. The scattered ones are gone; the user places these (PLACE BEFORE RELEASE, the notes mention them)
- [x] R10 AK (BP_AK), the user places it in the mosque area. Defenders (locals) in Search and Destroy get it without that, attackers (soldiers) the assault rifle
- [x] R11 Search and Destroy. Code: Source/Shooter/Search, HUD/MatchHudSearch, BotBrainTeam (EvaluateSearch); rules and times in BP_SearchGameMode. Own sites: drop two BombSite actors in the Teams map (Index 0 = A, 1 = B), otherwise jet wreck and north hangar

Search and Destroy, what was tested: full bot matches (about 100 rounds), host + client on one PC (plant, defuse, switching sides, joining late, an empty side), match end and rematch, start from both menus. Balance with bots after the role swap (soldiers attack): attackers won 5 of 16 with an idle player on their side and 15 of 17 with one on the other side, about 60 % together.
Bots now aim worse with a rifle that kicks harder (FirstPersonRecoil above 1): with the AK the attackers had won nearly every round.

- [x] R12 Recoil on every gun, sights centred and sharp, left hand on the long guns
- [x] R13 Fire modes on B (AK, AR), shown as cartridges in the weapon box; curved magazines for AK and AR
- [x] R14 Choose a side (also when joining late), soldiers attack and locals defend, new team score bar
- [x] R15 Planting and defusing: hands busy, gun away, bomb on the ground at once; watching through a helmet camera
- [x] R17 Search and Destroy is first person only (IsFirstPersonOnly); dying in first person drops the view to the ground
- [x] R18 Spawn drone: a quiet drone with a soft light brings every soldier in and fetches the dead (Spawn/SpawnDrone)
- [x] R19 Flashbang, either that or smoke (X, pad D-pad down in S&D): Weapon/ProjectileFlash, BP_FlashGrenade; bots throw it and are blinded by it
- [x] R20 Ladders: ShooterComponent/Ladder finds the rungs, ShooterAnimInstance::Climb puts hands and feet on them; nav links in all three maps repaired, navigation rebuilt; bots use the tops as lookouts
- [x] R21 Pistol and SMG on the right thigh, with the holster from MilitaryPolygon (CombatComponent: HolsterPistol, HolsterSmg, HolsterCase, HolsterTilt)
- [x] R22 Planting and defusing: the gun goes on the back, body bends over the bomb, open hands work on it (ShooterAnimInstance::WorkOnBomb)
- [x] R23 Bots as a team in S&D: AI/BotBrainSearch.cpp, what they agreed on is FSearchTactics in the game mode. Recruits still play for themselves. -SearchSimple=1/2/3 switches it off for attackers/defenders/both
- [x] R24 Opening and loading screens: HUD/LoadingScreens, pictures in /Game/HUD/Loading (sources in docs/wave_0.5.0/loading), start window Content/Splash/Splash.bmp
- [x] R16 OilTown, the Search and Destroy map (docs/search_map/HANDOVER.md): copied in, opens for the mode from both menus (LobbyGameMode, BotMatchSubsystem), with minimap (MI_Minimap_OilTown), opening view and loading picture; in the list of maps to cook

- [x] R25 Smoke as a real volume: Weapon/SmokeCloud (cells spread through WorldStatic collision, every machine works them out itself), material /Game/FX/Granades/M_SmokeCloud (built by docs/wave_0.5.0/make_smoke_material.py). Bots, aim assist and the red crosshair use the same cells (ASmokeCloud::Hides). 12 s full, 3.5 s fading; about 0.2 ms on the graphics card at 1440p with DLSS
- [x] R26 Cases with throwables at the weapon racks: PickUps/ThrowablesBox, BP_ThrowablesBox (two frags, smoke, flash, each back after 25 s), six of them in ShooterMap and Teams
- [x] R27 Capture the Flag is out of the menus for now: MultiplayerPanel (the mode line is commented out), ServerListPanel (filter), BotMatchSubsystem::IsModeOffered. Code and map stay. Bring back: those three places
- [x] R28 Aiming down a sight, the own tracer stays dark for the first 12 m: the barrel is right behind the sight, so it looked as if the sight fired
- [x] R29 Defending bots take the bomb back and defuse. Before, a planted bomb won 40 of 40 rounds: they chased shooters instead, ran into the guarded site, and forgot the bomb when the last attacker had fallen

Latest balance on OilTown, bots only, with R25 and R29: attackers won 19 of 44 rounds (43 %); of 30 planted bombs 17 won, 13 were defused. Repeat after importing the finished map. Older numbers below.

Search and Destroy with the team play, bots only: on OilTown the attackers won 30 of 51 rounds (59 %). Before, they won 80 %: bots aimed 1.5 times worse with the AK, which only defenders carry; now 1.12 times. On the town map it was 27 of 40, measured before that change. -SearchRifles=1/2/3 gives both sides the attackers' rifle, the defenders' or swaps them.

Ladder nav links: both ends must lie on walkable floor, and the navigation must be rebuilt after moving one (it is baked into the maps). The billboard ladder (link 2) has no walkable ledge, players only.

## Found while testing
- [x] Only one plugin can own the swap chain (NVIDIA's on cards that can generate frames, else AMD's), so one of the two frame generation switches never worked. The settings now show only the one that can run; the log says which: [Upscaling]. Test AMD's on an NVIDIA card with -slnoswapchainprovider in a Development package
- [x] Crash in the live 0.4.0 too (first seen 2026-12-18 23:59): Plugins/FSR took NVIDIA's custom present for its own after DLSS frame generation had been on. Plugins/FSR is not in git, so the fix is kept as docs/wave_0.5.0/fsr_present_fix.patch; apply it again after updating the plugin
- [x] In the live 0.5.0 (found 2026-12-20): which of the two got the window changed from start to start, so NVIDIA's frame generation was missing in about 1 start of 5 on NVIDIA cards. And the saved choice was applied before NVIDIA's part was ready, so it stayed off until a graphics setting was touched. Fixed in Plugins/FSR (docs/wave_0.5.0/fsr_window_fix.patch, apply after fsr_present_fix.patch; also needed in the release copy) and UpscalingSettings.cpp
- [x] Steps on grass and metal and the slide were silent: their cues pointed at /Game/Sounds, renamed to /Game/Sound. Redirects in Config/DefaultEngine.ini, /Game/Sound/Footsteps in the folders to cook
- Teams became 5 v 7 when a player joined a match with bots: the team is now given before a bot makes room
- A fresh joiner was shown as HOST on the leaderboard
- Three of the fifteen grenade points lay under the floor
- Late joiners saw an empty corner of the map before the opening

## Released
- 2026-12-20: 0.5.0 live on Steam, build 27537859 (before: 0.4.0, build 27514244; set that one live again to roll back). Announcement 485989418668130979, pictures in docs/release_0.5.0.
- Uploading: "Failed to download manifest (HTTP 400)" comes up often on the first tries; the same command works after a few.

## Not tested yet
- Over real Steam with two accounts: the list, invites, private codes, real ping (all tested on one PC over LAN)
- A real controller in the hand (aim assist was measured with a simulated stick)
- Sound levels by ear: steps, rise and dive, headshot, bomb beeps, round sounds
- OilTown with people on it: glitches, balance, frame rate on a weaker PC
