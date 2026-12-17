# T-0017: Config & build hygiene

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) — small |
| Reviewer | ue-reviewer (sonnet) |
| Issues | BUG-079, BUG-080, BUG-081 (bindings/deadzones), BUG-026, BUG-082, BUG-083 (verify) |
| Build | orchestrator (full rebuild — Build.cs/Target.cs change) |
| Wave | 3a (parallel) |

## Goal
Config values actually take effect, mouse/gamepad input feels right, gamepad players can reach every action, and the
game module declares the engine modules it uses.

## Read first
`CLAUDE.md`, `docs/systems/online-and-config.md` (Input table, Build), `docs/KNOWN_ISSUES.md` rows listed above.

## Files (write) — binding lock
- `Config/DefaultGame.ini`, `Config/DefaultInput.ini`
- `Source/Shooter/Shooter.Build.cs`, `Source/ShooterEditor.Target.cs`
- `docs/systems/online-and-config.md`

## Required changes
1. **BUG-079:** fix the `[/Script/Engine.GameSession]` section name (or remove it if `MaxPlayers` isn't wanted —
   report which).
2. **BUG-080:** `bEnableMouseSmoothing=False`.
3. **BUG-081 / BUG-026:** equal right-stick deadzones; gamepad gets a `SwapToSecondary` binding; Equip and Reload no
   longer share `Gamepad_FaceButton_Left`. Propose the layout in the report and update the input table in the doc.
4. **BUG-082:** add `UMG`, `Slate`, `SlateCore` to the game module dependencies.
5. **BUG-083 (verify):** remove `bOverrideBuildEnvironment` from the editor target unless a setting there requires it;
   report what it was protecting.

## Constraints
Do not edit `docs/KNOWN_ISSUES.md` or `docs/agents/BOARD.md` (orchestrator-only); list flips in your report.
Don't add/remove action or axis names used by code. No engine version changes.

## Acceptance criteria
- [ ] Items done; report lists KNOWN_ISSUES rows to flip and the new gamepad layout.

## Playtest checklist (for the user)
1. Mouse look feels direct (no smoothing).
2. Gamepad: equip, reload and swap to secondary each on their own button.

---
## Worker report
Build: not run (orchestrator; Build.cs/Target.cs changed, full rebuild).
- BUG-079: section was `[Script/Engine.GameSession]` (missing leading slash); fixed to `[/Script/Engine.GameSession]`, MaxPlayers=100 kept.
- BUG-080: `bEnableMouseSmoothing=False`.
- BUG-081: Gamepad_RightX deadzone 0.40 -> 0.25 (equal to RightY).
- BUG-026 layout: Equip = Face Top (was Face Left); Reload = Face Left (unchanged); SwapToPrimary = D-pad Left (was Face Top); SwapToSecondary = D-pad Right (new). ChangeFOV stays D-pad Down.
- BUG-082: added UMG, Slate, SlateCore to PublicDependencyModuleNames in Shooter.Build.cs.
- BUG-083: removed `bOverrideBuildEnvironment = true` from ShooterEditor.Target.cs. It forces a unique build environment (no shared engine binaries); nothing in the target needs it. Expect one full rebuild.
- Doc: online-and-config.md updated (deps, DefaultGame, input table, open issues).
Rows to flip (fixed, unverified in editor (T-0017)): BUG-026, 079, 080, 081, 082, 083.
Unverified: everything (no build/PIE).

---
## Review
