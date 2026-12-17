Release Notes for Version 0.2.0
Overview
This update is a large stability and fairness pass. It makes movement and shooting feel smoother online, closes many
ways the game could be exploited, fixes crashes and stuck states, and adds quality-of-life changes to grenades,
weapons on the map, and Capture the Flag.

Gameplay

* Hold-to-Aim Grenades: Holding the grenade button now freezes the throw early in the wind-up so you can aim, and releasing throws immediately with a faster follow-through.
* Instant Body Visibility: When switching from first-person to third-person, your head and legs now appear instantly instead of popping in after a moment.
* Weapon Respawns: Weapons placed on the map (including racks) respawn at their original spot one minute after being picked up, so the map never runs dry during long matches.
* Dropped Weapon Cleanup: Weapons dropped on the ground now disappear after a while instead of piling up.
* Capture the Flag Flag Returns: A dropped flag returns to its base after 20 seconds, or instantly when a teammate touches it. The flag is dropped when its carrier dies or leaves, so it can never be lost for the rest of the match.
* Fairer Flag Captures: Only a living player carrying the enemy flag can score a capture.
* Smarter Ammo Pickups: Ammo pickups are only used up when they actually give you ammo, so a full player no longer wastes them.
* Damage Direction Indicator: The hit-direction indicator now only shows for the player who was hit and points at the attacker reliably.
* Gamepad Improvements: Turning with the right stick is now consistent at any frame rate, stick dead zones are balanced, mouse smoothing is off for more direct aiming, and the controller layout gained a dedicated button for each weapon slot.

Performance

* Lighter Characters: Characters and their combat logic do far less work every frame, especially for other players on screen.
* Stepped Health Regeneration: Health regeneration now updates in small steps instead of every frame, reducing network traffic and HUD updates.
* Leaner Lag Compensation: The server's hit-history bookkeeping no longer copies data every frame.
* Less Log Spam: Removed noisy warnings that were printed on every shot.
* Faster Builds: Cleaned up the project's build configuration.

Networking

* Smooth Sprinting and Aiming Online: Sprint and aim speed changes are now predicted, so players with higher ping no longer rubber-band when starting or stopping a sprint, aiming, or reloading while running.
* Server-Checked Actions: The server now validates shots, fire rate, ammo, reloads, weapon swaps, sprinting and grenade throws, so modified clients can't fire faster, shoot without ammo, sprint while they shouldn't, or spawn unlimited grenades.
* Hardened Hit Registration: Lag-compensated hits are now checked against the shots the server actually saw, the shooter's real ping, and walls between the shooter and the target, which closes shoot-through-wall and fake-hit exploits while keeping honest hits.
* Kill Credit After Death: Grenades, rockets and bullets still in the air now credit the kill to the shooter even if they died before impact.
* No More Double Bullets: You no longer see a duplicate copy of your own bullets.
* Server-Measured Ping: High-ping detection is now measured by the server instead of reported by the client.
* Correct Scores for Late Joiners: Players joining mid-match now see the right team scores and match timers.

Bug Fixes

* Server Crashes: Fixed a server crash in lag compensation, and a crash in team modes when a player took fall damage.
* Pulled Back While Shooting: Fixed players being slowed or pulled backwards by their own bullets when running or jumping forward while firing.
* Stuck Combat States: Fixed players getting stuck unable to fire after reloading and quickly throwing a grenade or swapping weapons, and fixed fire or aim staying "held" after releasing the button.
* Grenades After Death: Grenades can no longer be thrown, or keep being held, while dead or disabled.
* Shotgun Damage: Fixed shotgun hits using the wrong weapon's damage, and capped damage at the shotgun's real pellet count.
* Rockets and Projectiles: Rocket explosion effects now show for everyone, and bullet damage drops off over distance as intended.
* Scoring Fixes: Kills and respawns no longer count after the match has ended, and self-kills no longer give your team a point.
* Lobby Start: Fixed the lobby sometimes starting the match too early or never travelling to the selected mode.
* HUD Fixes: Fixed the wrong weapon's ammo showing on the HUD, the pickup prompt disappearing while standing near another weapon, the kill marker appearing on suicides, and the scoreboard refreshing twice.
* Leaving a Match: "Return to Main Menu" now always gets you back to the menu, even while dead or if the session fails to close.
* Joining Again: Fixed being unable to join new games after a host left, until the game was restarted.
* Pickup Spawners: Fixed pickups not being collected when you are already standing on them, and spawners stopping after a failed spawn.
* Animation Fixes: Fixed the left hand position during reloads and an animation glitch that could occur on very short frames.

Miscellaneous

* Max Players Setting: The server's maximum player count setting now actually applies.
* Settings Menu: Resolution changes are limited to what your monitor supports and keep your window mode; mouse sensitivity is saved reliably without writing to disk on every slider move.
* Online Robustness: Hosting and joining handle Steam not being ready, and in-progress matches are no longer advertised as joinable.
* Ladder Fixes: Climbing on and off ladders restores normal movement correctly.
