<!-- DRAFT: finish the Bots section when the bot work lands; confirm version number with the user -->
Release Notes for Version 0.4.0
Overview
This update brings smoother character animation, a wave of fixes from our playtests, stronger grenades and shotguns, and a host that can hand over the match instead of ending it.

Gameplay
* New Character Animations: Running, walking and crouch-walking with a rifle now use new, smoother motion-captured animations.
* Respawn Button: The pause menu has a Respawn button for when you're stuck or out of position (not available more than once every 10 seconds).
* Stronger Grenades: Frag grenades now kill within about 2 meters and hurt up to 5.5 meters, so a well-placed grenade clears a room. Grenade launcher rounds got a smaller boost.
* Shotgun Rebalance: Tighter hip-fire spread, faster follow-up shots and a little more damage per pellet, so the shotgun wins close fights it used to lose.
* Assault Rifle Damage: Raised body and head damage.
* Shooting Past Cover: Your shots now come from where you're looking when you peek over or around cover, instead of hitting the edge right in front of you. A red marker shows when something is actually blocking your shot.
* Realistic Falling: Falls speed up the longer you drop.
* Hold to Crouch: C is hold-to-crouch; Ctrl stays a toggle.
* Mouse Wheel Weapon Switch: Scroll to swap weapons.
* Steadier Crouched Aim: Crouching tightens your spread.
* Join and Leave Messages: The feed tells you when players join or leave the match.

Networking
* Host Migration: If the host leaves, the remaining players reconnect to a new host instead of being sent back to the menu.
* Fair Respawning: The respawn button can no longer be used outside a live match or spammed to teleport.
* Smoother Falling Online: Faster falling is now predicted correctly, so there is no rubber-banding when dropping at high ping.

Bug Fixes
* Pistol Headshots: Pistol headshots on players off the host's screen now count.
* Stuck on Ladders: Fixed players getting stuck in ladder mode (flying up) after leaving a ladder, without breaking the watchtower ladders.
* Sniper Scope: The scope no longer flashes after dying, and no longer stays on screen if you swap weapons while scoped.
* Weapon Attachments: Scopes, silencers and muzzle brakes now hide, highlight and drop together with their weapon.
* Slide Effects: Other players now see your slide effects and hear your slide.
* No Aiming While Dead: You can no longer aim down sights after dying.
* Fall Damage Feedback: Fall damage no longer plays the hit reaction.
* Hit Markers: Assault rifle hits show hit markers again.
* Footsteps: Sprinting footsteps are quieter.

Miscellaneous
* Settings: Resolution is now a dropdown, and there's a new Field of View slider (80 to 120).
* Main Menu: Redesigned Settings and Exit buttons, now grouped with the play buttons.
* Pause Menu: Leave Match is on the left, Resume and Respawn on the right.
