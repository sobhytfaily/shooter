# Levels

XP, levels, and for each gun its own level, damage, kills, headshots, attachments and camos.
**State 2026-12-24:** it runs on the server since 2026-12-23, and the game knows its address from the next release on. Brass, the three boxes, the shop and the tighter limits are built and tested on one PC, not on the server yet. Attachments are put on at the [weapons page](../systems/weapons-page.md). The camos are at the same page, and some come out of [packs](../systems/packs.md).

**Knives (2026-12-25):** 88 knives are in `unlocks.json` and in the box rolls, tested here, **not on the live server yet**. Odds, set by the user: 0.4 % Standard, 1 % Match Grade, 2 % Custom Shop. Until the server has them everybody carries the plain field knife. See `docs/systems/knives.md`.

## How nobody cheats

Nothing is kept on the player's disk. The server keeps it, and the server believes nobody alone:

1. The game proves with a Steam ticket who is playing. No accounts, no passwords.
2. The host opens a match, everybody else joins it. The server uses its own clock.
3. Every game counts for itself (`CountKill`, from the message about each kill) and at the end reports the numbers of **everybody**: kills, assists, deaths, win, and kills, headshots and damage with each gun, each by whom: a player, or a bot from recruit to elite.
4. All reports about a player must be the same. If yes, they get XP. If not, they get none. If half of the people or more left before the end, nobody can confirm the match: those who stayed get what a match with bots gives, so faking it is worth nothing.

5. Every game says once a minute that it is still there. A match ends for the server when most of those who are still there have reported, so one early report ends nothing for the others.
6. The same minutes never count for two matches, and with three people or more, what a gun did needs two who saw it.

The damage comes from the host (`GunDamage` in the player state) and can reach somebody a moment late, so it is not compared: the lower one of the two in the middle counts, at most 2,000 a minute.

**What others wear.** A camo or an attachment comes from the player's own game, so nobody believes it. Every game asks `/v1/guns` what the players of its match have really opened, and shows nothing else. A changed game sees its own dreams on its own screen, the others see the bare gun.

**Being in a match.** The host names who is there (`who`); a number of a match alone lets nobody in. Two people or fewer get the smaller limits, they could invent it all.

Who missed a kill says nothing about the guns of that player. The rest still counts.
What it cannot see: a host with a changed game can make kills that every honest game then confirms. Only official servers solve that.
One player alone with bots is believed (nobody else is there), so that gives less and has its own daily limit.

`agree` in `rules.json`: `"all"` (now) or `"most"`. With `"all"`, one cheater who reports nonsense about everybody takes the XP from the whole match. With `"most"`, only the majority counts and they achieve nothing in a match of three or more.

## The numbers (`RULES` in `server/levels.py`, changed by a `rules.json` next to it)

| What | XP |
|---|---|
| Kill / headshot on top / assist | 100 / 50 / 50 |
| Win / draw / each minute | 500 / 250 / 50 |
| Killing a bot: recruit / regular / veteran / elite | 30 / 50 / 70 / 80 % of it, also for its damage and headshots and for what an attachment asks for. A player: 100 % |
| Assists, winning and time | by who else is in the match, between the bots' share and 100 % |

Player: level 2 at 3,000 XP, each next level needs 500 more, up to 50 (until 2026-12-24: 1,000 and 250). When these numbers change, `same_levels()` moves everybody's XP at the next start so that nobody loses a level. Every fifth player level gives one standard crate, no other level gives anything (`pack_every_levels`; `level_coins` and `gun_level_coins` could pay brass and are 0). Gun: only its own kills and headshots, 500 and then 100 more each, up to 30.
Limits: 600 XP a minute, 40,000 a day, no XP under two minutes. A full day stops only the player's XP: kills, damage, camos, gun levels and tasks go on.

What opens: `server/unlocks.json`, made by `make_unlocks.py` from the attachment table. **Each attachment has one goal with its gun** (`GOALS`): damage 2,500 to 15,000, kills 150 to 400 or headshots 30 to 150. Every kind of part has its own mix, with one easy part, the best by headshots. The sniper needs half as many headshots again, the shotgun fewer; the launchers have none and lower numbers (`BLASTS`). The gun's level opens nothing, it only shows how much it was used. Camos: kills (25, 75, 150, 300) and headshots (15, 50, 100), gold for having all the others. Only XP, damage, kills and headshots are stored, so the goals can change at any time.

## Brass and the shop

Brass is a list of entries (`coins`): what came in, what went out, why. The reason is the key, so no task pays twice. Prices, odds and offers are the server's; what the game says about them is only compared.

`shop.py` sells brass out of the Steam wallet. **Open for everybody since 2026-12-24.** Without a `rules.json` it is closed (`open: false`) and in Steam's test mode (`sandbox: true`), where only the Steam numbers in `testers` see it. The testers may only be own accounts. To open it: the publisher key needs the permission for microtransactions, `rules.json` gets `{"shop": {"open": true, "sandbox": false}}`, and the server is restarted. With `open: false` and `sandbox: false` only the testers see it, and they pay for real.

- An order is `new`, `open` (Steam asks the player), then `paid` or `failed`. The brass comes with `paid`, once, also when the game or the server went down in between.
- Money taken back: the brass goes, also below zero. As long as it is below zero, camos out of packs sleep and packs stay shut. `forgiven`, set by hand in `orders`, lets that player buy again.
- `not_in`: countries where it is not offered, because packs are a matter of chance.

## Where things are

| What | Where |
|---|---|
| The server, one file, plain Python and SQLite | `server/levels.py`, tests `server/test_levels.py` |
| In a container beside an nginx in a container (**how it runs now**) | `server/docker-compose.yml`, `nginx-container.conf.template` |
| On a machine without containers | `server/install.sh`, `urban-assault-levels.service`, `nginx-levels.conf` |
| Backup to a PC | `backup_levels.ps1` |
| The game's side | `Source/Shooter/Levels/`: `LevelSubsystem` (talks, counts), `LevelGuns` (names of the guns), `LevelWidget` (menu and end screen) |
| The address | `Config/DefaultGame.ini`, `[/Script/Shooter.LevelSubsystem]` `ServerUrl="https://..."` (with the quotes, or it is cut at the slashes); empty = off. Not in the repository |

**The Desert Eagle and the Dragunov (2026-12-28) are in these files but not on the live server yet.** The server goes first, then the game: a report that names a gun the server does not know is refused as a whole, and everybody in that match would lose it. An older game keeps working with the newer server, it is never given a camo for the two (`new_guns` in the request).

A new gun: add it at the end of `ELevelGun` and to both lists in `LevelGuns.cpp`, to `GUNS` in `levels.py` (before `grenade`) and to `make_unlocks.py`.

## Putting it on the server

Needs: a name that points to the machine (`levels.example.com`), and a Steam **publisher** Web API key (Steamworks, Users & Permissions, Manage Groups, a group with the game in it, Create WebAPI Key). The key goes only into the file on the server, never into the game, the repository or a chat.

### Beside a website in containers (how it runs now)

Everything is in `/opt/urban-assault-levels`: `app` (the program), `data` (levels and hourly backups), `levels.env` (the secrets, root only), `.env` (which Python image, which network). No port is open; only the website's nginx reaches it, by its name, over their shared network. At most 300 MB and 30 % of one core, own user, no rights outside `data`.

1. `levels.env`: `nano /opt/urban-assault-levels/levels.env`, the Steam key after `STEAM_KEY=`, then `cd /opt/urban-assault-levels && docker compose up -d`.
2. The web door: `nginx-container.conf.template` with the real name into the website's `nginx/templates/`. First only its part for port 80, then the certificate with the website's certbot container, then the rest. To take it over without a restart: `docker exec media-nginx /docker-entrypoint.d/20-envsubst-on-templates.sh`, `nginx -t`, `nginx -s reload`.
3. The website renews all certificates but reloads nginx only for its own: `/etc/cron.d/urban-assault-levels` reloads it once a week.

Update: copy `levels.py`, `quests.py`, `shop.py`, `unlocks.json` (and `rules.json`) to `app`, run the tests there (`docker run --rm --network none --read-only --tmpfs /tmp -e LEVELS_TEST=1 -v /opt/urban-assault-levels/app:/app:ro --entrypoint python3 urban-assault-python:1 -B /app/test_levels.py`), then `docker restart urban-assault-levels`.
Look at it: `docker logs --tail 50 urban-assault-levels`. Take it away: `docker compose down` there, and the template out of nginx.

### On a machine of its own

1. Copy the folder `server` to the machine, then `sudo bash install.sh`. It adds its own user, folder and service and changes nothing else. It may use 300 MB and 30 % of one core at most.
2. `sudo nano /etc/urban-assault-levels.env`: the Steam key after `STEAM_KEY=`. Then `sudo systemctl restart urban-assault-levels`.
3. The web door. With nginx on the machine: `nginx-levels.conf` with the real name into `/etc/nginx/sites-available`, link it into `sites-enabled`, `sudo nginx -t`, `sudo systemctl reload nginx`, then certbot. If the website runs in containers with a proxy of its own, add the name there instead. The firewall needs nothing: 80 and 443 are enough, 8377 stays closed.
4. From outside: `https://levels.example.com/v1/health` says `{"ok": true}`.
5. `ServerUrl` in the game, package, play one match.

Look at it: `journalctl -u urban-assault-levels -n 50`.

## Backups

- On the server: every hour, kept two days, and one a day for 60 days (`/var/lib/urban-assault-levels/backups`).
- **Away from it:** `backup_levels.ps1` on a PC fetches a fresh copy, checks that it is whole and keeps 60 and one a month. The key is `BACKUP_KEY` from the file on the server; save it as `%USERPROFILE%\UrbanAssaultLevels\backup.key`. Every day at noon, or as soon as the PC is on:

```powershell
Register-ScheduledTask -TaskName 'Urban Assault levels backup' -Trigger (New-ScheduledTaskTrigger -Daily -At 12:00) -Settings (New-ScheduledTaskSettingsSet -StartWhenAvailable -RunOnlyIfNetworkAvailable) -Action (New-ScheduledTaskAction -Execute powershell.exe -Argument '-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File "<project>\docs\levels\backup_levels.ps1" -Server https://levels.example.com')
```

**If the server is gone:** install on a new machine as above. In containers: `docker compose stop`, unpack the copy as `data/levels.db`, delete `data/levels.db-*`, `chown 10377:10377 data/levels.db`, `docker compose start`. Without containers:
`sudo systemctl stop urban-assault-levels`, `gunzip -c levels-....db.gz > levels.db`, `sudo rm -f /var/lib/urban-assault-levels/levels.db-*`, `sudo install -o levels -g levels -m 600 levels.db /var/lib/urban-assault-levels/`, `sudo systemctl start urban-assault-levels`, and point the name to the new machine. The game needs no update. At most one day is lost.

## When the server cannot be reached

The game plays as always, just without XP. It tries again by itself, slower each time (up to five minutes).

## Tests

`python server/test_levels.py`. With the game: start `levels.py --dev` on the PC and the game with `-nosteam -LevelsServer=http://127.0.0.1:8377 -LevelsTest`; `-LevelsLie` reports five kills too many. `kill 1 head gun` in a playtest script kills with the gun in hand. None of this is in a shipping build.
