# Release notes format (from the user's v0.1.0 notes)

The user wants release notes written **when a round of work is finished**, in this shape. Player-facing wording, one
bold-ish title per bullet followed by a colon and one or two plain sentences. No issue IDs or code identifiers.

```
Release Notes for Version X.Y.Z
Overview
<one or two sentences: what this update improves>

Gameplay
* <Title>: <what changed for the player>

Performance
* <Title>: <what got cheaper / smoother>

Networking
* <Title>: <server authority / anti-cheat / sync improvements>

Bug Fixes
* <Title>: <what was broken, now fixed>

Miscellaneous
* <map / config / build / input items>
```

Previous version: 0.1.0 (first-person camera, mesh visibility, grenade speed-up, server-authoritative swaps/grenades,
map collision and boundaries, spawn balancing).

Source material for the next notes: the Done table in `docs/agents/BOARD.md`, the "fixed" rows in
`docs/KNOWN_ISSUES.md`, and the user-requested changes (grenade hold/release, instant head/legs on FPS→TPS, weapon
despawn + map-weapon respawn after 60 s). Mention that changes are not yet playtested only if the user asks.
