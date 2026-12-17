# T-0012: Movement networking (custom CMC) + character polish

| Field | Value |
|---|---|
| Status | proposed |
| Assignee | ue-worker (sonnet) — design-heavy; orchestrator may take parts |
| Reviewer | ue-reviewer (**opus** — movement prediction) |
| Issues | **NET-012**, BUG-032, BUG-044, BUG-045, NET-007, NET-005, BUG-046, BUG-047, BUG-048, PERF-012, BUG-081 (stick DeltaTime scaling), DEBT-010 |
| Build | orchestrator |
| Wave | 3b — **after T-0011** (shares `ShooterCharacter.cpp` and `CombatComponent::SetAiming`) |

## Goal
Sprint, aim and ladder speed changes are predicted by the CharacterMovementComponent so clients at high ping don't
rubber-band; one source of truth for walk/aim/sprint speeds; assorted character correctness fixes.

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/character.md`, `docs/systems/combat.md` (aiming),
`docs/KNOWN_ISSUES.md` rows listed above. Unreal docs/patterns: custom `FSavedMove_Character` with compressed flags,
`UCharacterMovementComponent::GetMaxSpeed`, `UpdateFromCompressedFlags`.

## Files (write) — binding lock
- New `Source/Shooter/ShooterComponent/ShooterMovementComponent.h/.cpp` (`UShooterMovementComponent`)
- `Source/Shooter/ShooterCharacter.h/.cpp`
- `Source/Shooter/ShooterComponent/CombatComponent.cpp` (only `SetAiming`, `SeverSetAiming`, `BeginPlay` walk-speed lines)
- `Source/Shooter/ShooterAnimInstance.cpp`
- `docs/systems/character.md`, `docs/systems/combat.md`

## Required changes
1. **NET-012 / BUG-032:** add `UShooterMovementComponent` (set via `ObjectInitializer.SetDefaultSubobjectClass` in the
   character constructor). Sprint and aim become compressed move flags (`FLAG_Custom_0/1`); `GetMaxSpeed()` returns
   sprint / aim / walk speed from those flags (and crouch/ladder as today). Remove direct `MaxWalkSpeed` writes from
   sprint and aim code. Speeds live in one place (keep the BP-facing `WalkSpeed`/`SprintSpeed` on the character and
   `AimWalkSpeed` on Combat as the inputs — **don't rename or remove BP-visible properties**; note any BP value that
   becomes unused). Server-side sprint validation (T-0007) must still apply.
2. **BUG-044 / BUG-045:** sprint state transitions owned by one place; `bIsSprinting` replicated `COND_SkipOwner`
   (still used by the anim BP).
3. **NET-007:** ladder: make movement-mode changes consistent on server and owning client (verify how `BP_Ladder` calls
   `SetIsOnLadder`); **BUG-048** restore cached CMC values on exit.
4. **NET-005:** damage indicator → owner-only Client RPC (unreliable) instead of a reliable multicast.
5. **PERF-012:** health regen in fixed steps on a timer (e.g. 0.2 s) instead of every tick.
6. **BUG-046:** `bFinishedSwaping` defaults to true. **BUG-047:** guard `DeltaTime` in the lean calculation.
7. **BUG-081 (code part):** scale gamepad look-axis input by DeltaTime (mouse unchanged).
8. **DEBT-010:** remove the dead `AnimNotify_PlaySound` and dead `inFirst` check.

## Constraints
Do not edit `docs/KNOWN_ISSUES.md` or `docs/agents/BOARD.md` (orchestrator-only); list flips in your report.
BP-visible names unchanged. If the CMC change gets too large, finish items 2–8, implement 1 for sprint only, and
report what's left.

## Acceptance criteria
- [ ] With `p.NetShowCorrections 1` and `Net PktLag=150`, toggling sprint/aim produces no corrections.
- [ ] Report lists KNOWN_ISSUES rows to flip and any BP property that became unused.

## Playtest checklist (for the user)
1. Client at `Net PktLag=150`: sprint, stop, aim while sprinting, climb ladders → no rubber-banding.
2. Other players see sprint animation stop when you aim.
3. Health regen still smooth on the HUD; damage indicator only on the victim.

---
## Worker report

---
## Review
