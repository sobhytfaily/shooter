#include "ShooterMovementComponent.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "Engine/ScopedMovementUpdate.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Knife/KnifeComponent.h"

void UShooterMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Everybody has moved, and the bodies are not posed yet
	if (AShooterCharacter* Shooter = Cast<AShooterCharacter>(CharacterOwner)) 
	{
		Shooter->KeepBackOffWall(DeltaTime);
		Shooter->SmoothStairs(DeltaTime);
	}
}

float UShooterMovementComponent::GetMaxSpeed() const
{
	const AShooterCharacter* ShooterOwner = Cast<AShooterCharacter>(CharacterOwner);
	if (ShooterOwner == nullptr)
	{
		return Super::GetMaxSpeed();
	}

	switch (MovementMode)
	{
	case MOVE_Walking:
	case MOVE_NavWalking:
		if (IsCrouching())
		{
			return Super::GetMaxSpeed(); // crouch speed
		}
		[[fallthrough]];
	case MOVE_Falling:
	{
		// Simulated proxies don't run saved moves: use the replicated state instead of the move flags.
		const bool bSimProxy = CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy;
		const bool bAim = bSimProxy ? ShooterOwner->IsAimingConst() : bWantsToAim;
		const bool bSprint = bSimProxy ? ShooterOwner->IsSprinting() : bWantsToSprint;
		// A slide waiting for the ground keeps the run's speed: crouching in the air braked it to a walk
		if (MovementMode == MOVE_Falling && bSlideOnLand && !bSimProxy) return FMath::Max(ShooterOwner->GetGroundMoveSpeed(bAim, bSprint), SlideOnLandSpeed);
		return ShooterOwner->GetGroundMoveSpeed(bAim, bSprint);
	}
	case MOVE_Custom:
		if (IsSliding()) return SlideMaxSpeed;
		return Super::GetMaxSpeed();
	default:
		return Super::GetMaxSpeed(); // flying (ladder) / swimming
	}
}

void UShooterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);

	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToAim = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
	bWantsKnife = (Flags & FSavedMove_Character::FLAG_Custom_2) != 0;

	// Server: the client's sprint request is validated (T-0007 / NET-003) and mirrored into bIsSprinting
	if (AShooterCharacter* ShooterOwner = Cast<AShooterCharacter>(CharacterOwner))
	{
		if (ShooterOwner->HasAuthority())
		{
			bWantsToSprint = ShooterOwner->ServerValidateSprintMove(bWantsToSprint, bWantsToAim);
			if (ShooterOwner->GetKnife()) bWantsKnife = ShooterOwner->GetKnife()->AllowsPace(bWantsKnife);
		}
	}
}

FNetworkPredictionData_Client* UShooterMovementComponent::GetPredictionData_Client() const
{
	if (ClientPredictionData == nullptr)
	{
		UShooterMovementComponent* MutableThis = const_cast<UShooterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FNetworkPredictionData_Client_Shooter(*this);
		MutableThis->ClientPredictionData->MaxSmoothNetUpdateDist = NetworkMaxSmoothUpdateDistance;
		MutableThis->ClientPredictionData->NoSmoothNetUpdateDist = NetworkNoSmoothUpdateDistance;
	}
	return ClientPredictionData;
}

void UShooterMovementComponent::FSavedMove_Shooter::Clear()
{
	Super::Clear();
	bSavedWantsToSprint = false;
	bSavedWantsToAim = false;
	bSavedWantsKnife = false;
}

uint8 UShooterMovementComponent::FSavedMove_Shooter::GetCompressedFlags() const
{
	uint8 Result = Super::GetCompressedFlags();
	if (bSavedWantsToSprint)
	{
		Result |= FLAG_Custom_0;
	}
	if (bSavedWantsToAim)
	{
		Result |= FLAG_Custom_1;
	}
	if (bSavedWantsKnife)
	{
		Result |= FLAG_Custom_2;
	}
	return Result;
}

bool UShooterMovementComponent::FSavedMove_Shooter::CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const
{
	const FSavedMove_Shooter* Other = static_cast<const FSavedMove_Shooter*>(NewMove.Get());
	if (Other == nullptr
		|| bSavedWantsToSprint != Other->bSavedWantsToSprint
		|| bSavedWantsToAim != Other->bSavedWantsToAim
		|| bSavedWantsKnife != Other->bSavedWantsKnife)
	{
		return false;
	}
	return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
}

void UShooterMovementComponent::FSavedMove_Shooter::SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData)
{
	Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);

	if (const UShooterMovementComponent* Movement = Cast<UShooterMovementComponent>(C ? C->GetCharacterMovement() : nullptr))
	{
		bSavedWantsToSprint = Movement->bWantsToSprint;
		bSavedWantsToAim = Movement->bWantsToAim;
		bSavedWantsKnife = Movement->bWantsKnife;
	}
}

void UShooterMovementComponent::FSavedMove_Shooter::PrepMoveFor(ACharacter* C)
{
	Super::PrepMoveFor(C);

	if (UShooterMovementComponent* Movement = Cast<UShooterMovementComponent>(C ? C->GetCharacterMovement() : nullptr))
	{
		Movement->bWantsToSprint = bSavedWantsToSprint;
		Movement->bWantsToAim = bSavedWantsToAim;
		Movement->bWantsKnife = bSavedWantsKnife;
	}
}

FSavedMovePtr UShooterMovementComponent::FNetworkPredictionData_Client_Shooter::AllocateNewMove()
{
	return MakeShared<FSavedMove_Shooter>();
}

namespace
{
	const AWeapon* InHands(const ACharacter* Owner)
	{
		const AShooterCharacter* Shooter = Cast<AShooterCharacter>(Owner);
		if (Shooter && Shooter->RunsWithKnife()) return nullptr;   // light hands: the gun on the back does not hold one down
		return Shooter && Shooter->GetCombat() ? Shooter->GetCombat()->GetHudEquippedWeapon() : nullptr;
	}
}

bool UShooterMovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
	const AWeapon* Held = InHands(CharacterOwner);
	const TGuardValue<float> Keep(JumpZVelocity, JumpZVelocity * (Held ? FMath::Sqrt(Held->GetJumpHeight()) : 1.f));   // twice the speed, four times the height
	return Super::DoJump(bReplayingMoves, DeltaTime);
}

float UShooterMovementComponent::GetSlidePush() const
{
	const AWeapon* Held = InHands(CharacterOwner);
	return SlideEnterImpulse * (Held ? Held->GetSlidePush() : 1.f);
}

// ============================================================ Sliding

bool UShooterMovementComponent::IsMovingOnGround() const
{
	// Sliding counts as grounded: crouch stays valid, jumping out of a slide works, anims see "on ground"
	return Super::IsMovingOnGround() || IsSliding();
}

float UShooterMovementComponent::GetMaxBrakingDeceleration() const
{
	if (IsSliding()) return 0.f;   // slide slows by friction only
	const AShooterCharacter* Shooter = Cast<AShooterCharacter>(CharacterOwner);
	return Shooter && Shooter->IsUsingBomb() ? 6000.f : Super::GetMaxBrakingDeceleration();   // down on the knee out of a run
}

float UShooterMovementComponent::GetSlideEnterSpeed() const
{
	const AShooterCharacter* ShooterOwner = Cast<AShooterCharacter>(CharacterOwner);
	return ShooterOwner ? ShooterOwner->GetGroundMoveSpeed(false, true) * SlideEnterSpeedRatio : 550.f;
}

bool UShooterMovementComponent::CanStartSlide() const
{
	if (!CharacterOwner || !UpdatedComponent) return false;
	if (const AShooterCharacter* Shooter = Cast<AShooterCharacter>(CharacterOwner); Shooter && Shooter->IsUsingBomb()) return false;   // kneeling down to the bomb is no slide
	if (MovementMode != MOVE_Walking && MovementMode != MOVE_NavWalking) return false;
	const UWorld* World = GetWorld();
	const bool bFastNow = Velocity.SizeSquared2D() >= FMath::Square(GetSlideEnterSpeed());
	const bool bFastRecently = World && World->GetTimeSeconds() - LastFastTime <= SlideInputGrace;
	if (!bFastNow && !bFastRecently) return false;
	if (World && World->GetTimeSeconds() - LastSlideEndTime < SlideCooldown) return false;
	// Only slide forward-ish (not when backpedalling at speed)
	const FVector Facing = UpdatedComponent->GetForwardVector().GetSafeNormal2D();
	const FVector Dir = bFastNow ? Velocity.GetSafeNormal2D() : LastFastDir;
	return FVector::DotProduct(Dir, Facing) > 0.2f;
}

void UShooterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	if (AShooterCharacter* Climber = Cast<AShooterCharacter>(CharacterOwner); Climber && Climber->IsOnLadderState()) Climber->BeforeClimbMove(Acceleration.Z, DeltaSeconds);
	// A fresh crouch request while running fast becomes a slide (checked before Super crouches us)
	if ((MovementMode == MOVE_Walking || MovementMode == MOVE_NavWalking) && !IsCrouching() && Velocity.SizeSquared2D() >= FMath::Square(GetSlideEnterSpeed()))
	{
		if (const UWorld* World = GetWorld()) { LastFastTime = World->GetTimeSeconds(); LastFastSpeed = Velocity.Size2D(); LastFastDir = Velocity.GetSafeNormal2D(); }
	}
	// Crouch pressed mid-jump: the slide waits for the ground (crouching in the air used to land plain crouched)
	if (IsFalling() && bWantsToCrouch && !bCrouchWanted) { bSlideOnLand = true; SlideOnLandSpeed = Velocity.Size2D(); }
	if (!bWantsToCrouch) bSlideOnLand = bSlideGoesOn = false;
	bCrouchWanted = bWantsToCrouch;
	if (bJustLanded)
	{
		bJustLanded = false;
		const UWorld* World = GetWorld();
		const bool bReady = World == nullptr || World->GetTimeSeconds() - LastSlideEndTime >= SlideCooldown;
		const FVector Dir = LandVelocity.GetSafeNormal2D();
		const bool bForward = UpdatedComponent && FVector::DotProduct(Dir, UpdatedComponent->GetForwardVector().GetSafeNormal2D()) > 0.2f;
		if (bSlideGoesOn && bWantsToCrouch && (MovementMode == MOVE_Walking || MovementMode == MOVE_NavWalking) && LandVelocity.SizeSquared2D() > FMath::Square(SlideExitSpeed))
		{
			Velocity = FVector(LandVelocity.X, LandVelocity.Y, 0.f);
			SetMovementMode(MOVE_Custom, CMOVE_Slide);
		}
		else if (bSlideOnLand && bWantsToCrouch && (MovementMode == MOVE_Walking || MovementMode == MOVE_NavWalking) && bReady && bForward
			&& LandVelocity.SizeSquared2D() >= FMath::Square(GetSlideEnterSpeed() * 0.9f))
		{
			Velocity = Dir * (LandVelocity.Size2D() + GetSlidePush());
			SetMovementMode(MOVE_Custom, CMOVE_Slide);
		}
		bSlideOnLand = bSlideGoesOn = false;
	}
	const bool bFreshCrouch = bWantsToCrouch && !IsCrouching();
	if (bFreshCrouch && CanStartSlide())
	{
		const float EntrySpeed = FMath::Max(Velocity.Size2D(), LastFastSpeed);
		const FVector Dir = Velocity.SizeSquared2D() >= FMath::Square(GetSlideEnterSpeed()) ? Velocity.GetSafeNormal2D() : LastFastDir;
		Velocity = Dir * (EntrySpeed + GetSlidePush()) + FVector(0.f, 0.f, Velocity.Z);
		SetMovementMode(MOVE_Custom, CMOVE_Slide);
		UE_LOG(LogTemp, Verbose, TEXT("[Slide] start speed=%.0f role=%d"), Velocity.Size2D(), (int32)CharacterOwner->GetLocalRole());
	}
	else if (bFreshCrouch)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Slide] no slide: speed=%.0f mode=%d sinceFast=%.2f"), Velocity.Size2D(), (int32)MovementMode, GetWorld() ? GetWorld()->GetTimeSeconds() - LastFastTime : -1.f);
	}
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
}

void UShooterMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	if (CustomMovementMode == CMOVE_Slide)
	{
		PhysSlide(DeltaTime, Iterations);
		return;
	}
	Super::PhysCustom(DeltaTime, Iterations);
}

void UShooterMovementComponent::ExitSlide()
{
	SetMovementMode(MOVE_Walking);   // stays crouched (bWantsToCrouch) unless the player cancelled
}

float UShooterMovementComponent::GetGravityZ() const
{
	const float Base = Super::GetGravityZ();
	const AShooterCharacter* Shooter = Cast<AShooterCharacter>(CharacterOwner);
	if (Shooter == nullptr || !IsFalling() || Velocity.Z >= 0.f || Shooter->IsOnLadderState()) return Base;
	const float FullSpeed = FMath::Max(1.f, Shooter->GetFallGravityFullSpeed());
	const float Alpha = FMath::Clamp(-Velocity.Z / FullSpeed, 0.f, 1.f);
	return Base * FMath::Lerp(1.f, Shooter->GetFallGravityMultiplier(), Alpha);
}

void UShooterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	// Landed: the speed of the fall's run, before the crouched walk brakes it (a queued slide starts from it next update)
	if (PreviousMovementMode == MOVE_Falling && (MovementMode == MOVE_Walking || MovementMode == MOVE_NavWalking)) { bJustLanded = true; LandVelocity = Velocity; }
	if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == CMOVE_Slide)
	{
		if (const UWorld* World = GetWorld()) LastSlideEndTime = World->GetTimeSeconds();
		UE_LOG(LogTemp, Verbose, TEXT("[Slide] end speed=%.0f newmode=%d"), Velocity.Size2D(), (int32)MovementMode);
	}
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
}

float UShooterMovementComponent::GetSlopeAhead(const FVector& Way) const
{
	const FVector Feet = UpdatedComponent->GetComponentLocation() - FVector(0.f, 0.f, CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SlideSlope), false, CharacterOwner);
	FCollisionResponseParams Response;
	InitCollisionParams(Params, Response);
	auto Height = [&](float Ahead, double& Z)
	{
		const FVector At = Feet + Way * Ahead;
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, MaxStepHeight), At - FVector(0.f, 0.f, 110.f), UpdatedComponent->GetCollisionObjectType(), Params, Response) || Hit.bStartPenetrating || !IsWalkable(Hit)) return false;
		Z = Hit.ImpactPoint.Z;
		return true;
	};
	// Over two or three steps, so that it is even whichever part of a step the feet are on
	double Near[2], Far[2];
	if (!Height(-10.f, Near[0]) || !Height(5.f, Near[1]) || !Height(75.f, Far[0]) || !Height(90.f, Far[1])) return 0.f;
	const float Slope = float(Far[0] + Far[1] - Near[0] - Near[1]) * 0.5f / 85.f;
	return FMath::Abs(Slope) < 0.12f ? 0.f : FMath::Clamp(Slope, -1.f, 1.f);
}

void UShooterMovementComponent::PhysSlide(float DeltaTime, int32 Iterations)
{
	if (DeltaTime < MIN_TICK_TIME) return;
	if (!CharacterOwner || !UpdatedComponent) return;

	// Cancelled (uncrouch / jump) or lost the floor
	FFindFloorResult Floor;
	FindFloor(UpdatedComponent->GetComponentLocation(), Floor, false);
	// Seen on other machines, a slide starts and ends when the server says so
	const bool bWatched = CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy;
	const AShooterCharacter* Shooter = Cast<AShooterCharacter>(CharacterOwner);
	const bool bCut = Shooter && Shooter->IsUsingBomb();   // down on the knee, not past it
	if (((!bWantsToCrouch || bCut) && !bWatched) || !Floor.IsWalkableFloor())
	{
		if (Floor.IsWalkableFloor()) ExitSlide();
		else
		{
			bSlideOnLand = bSlideGoesOn = bWantsToCrouch;
			SlideOnLandSpeed = Velocity.Size2D();
			SetMovementMode(MOVE_Falling);
		}
		StartNewPhysics(DeltaTime, Iterations);
		return;
	}
	CurrentFloor = Floor;
	const FVector FloorNormal = Floor.HitResult.ImpactNormal;

	RestorePreAdditiveRootMotionVelocity();

	// Keep the velocity in the floor plane, then gravity along the slope (nothing on flat ground). Going down the speed over the ground stays:
	// bent into the plane it lost some of it at every edge, and on rough ground a slide died within a few steps
	const FVector Bent = FVector::VectorPlaneProject(Velocity, FloorNormal);
	const FVector Level(Velocity.X, Velocity.Y, 0.f);
	const double Fall = -(Level | FloorNormal) / FMath::Max(FloorNormal.Z, 0.1);
	Velocity = Fall <= 0. ? FVector(Level.X, Level.Y, Fall) : Bent;
	Velocity += FVector::VectorPlaneProject(FVector(0.f, 0.f, -SlideGravity), FloorNormal) * DeltaTime;
	// Each step of a flight of stairs is level: on the floor alone a slide slowed down on it as on a plain and stopped halfway.
	// The flight as a whole pulls like a ramp of its steepness, and brakes on the way up
	if (FloorNormal.Z > 0.995f)
	{
		const FVector Way = Velocity.GetSafeNormal2D();
		if (const float Slope = Way.IsZero() ? 0.f : GetSlopeAhead(Way); Slope != 0.f)
		{
			const float Pull = SlideGravity * -Slope / (1.f + Slope * Slope) * DeltaTime;
			Velocity = Way * FMath::Max(Velocity.Size2D() + Pull, 1.f);
		}
	}

	// Light steering: turn the slide toward the sideways part of the input without adding speed
	if (!HasAnimRootMotion() && !CurrentRootMotion.HasOverrideVelocity())
	{
		const float Speed = Velocity.Size();
		const FVector Right = FVector::CrossProduct(FloorNormal, Velocity.GetSafeNormal()).GetSafeNormal();
		const float SideInput = FVector::DotProduct(Acceleration.GetSafeNormal(), Right);
		if (Speed > KINDA_SMALL_NUMBER && FMath::Abs(SideInput) > 0.1f)
		{
			Velocity = (Velocity + Right * SideInput * Speed * SlideSteering * DeltaTime * 4.f).GetSafeNormal() * Speed;
		}
		// Friction: exponential slow-down
		Velocity *= FMath::Max(0.f, 1.f - SlideFriction * DeltaTime);
	}
	ApplyRootMotionToVelocity(DeltaTime);
	Velocity = Velocity.GetClampedToMaxSize(SlideMaxSpeed);

	Iterations++;
	bJustTeleported = false;
	const FVector OldLocation = UpdatedComponent->GetComponentLocation();
	const FQuat OldRotation = UpdatedComponent->GetComponentQuat();   // keep facing: the player aims while sliding

	FHitResult Hit(1.f);
	const FVector Delta = Velocity * DeltaTime;
	SafeMoveUpdatedComponent(Delta, OldRotation, true, Hit);
	bool bStepped = false;
	if (Hit.IsValidBlockingHit())
	{
		// A lip in the floor or a low step: over it, as walking does. It used to stop a slide dead
		if (!IsWalkable(Hit) && CanStepUp(Hit))
		{
			const TGuardValue<float> Low(MaxStepHeight, FMath::Min(MaxStepHeight, SlideStepHeight));
			bStepped = StepUp(GetGravityDirection(), Delta * (1.f - Hit.Time), Hit);
		}
		if (!bStepped)
		{
			HandleImpact(Hit, DeltaTime, Delta);
			SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
		}
	}
	else if (Hit.bStartPenetrating) SlideAlongSurface(Delta, 1.f, Hit.Normal, Hit, true);

	if (!bJustTeleported && !HasAnimRootMotion() && !CurrentRootMotion.HasOverrideVelocity())
	{
		Velocity = (UpdatedComponent->GetComponentLocation() - OldLocation) / DeltaTime;
		if (bStepped) Velocity.Z = 0.f;   // lifted, not thrown
	}

	// Stick to the ground when going over small bumps, then decide whether to keep sliding
	FFindFloorResult NewFloor;
	FindFloor(UpdatedComponent->GetComponentLocation(), NewFloor, false);
	if (NewFloor.IsWalkableFloor())
	{
		CurrentFloor = NewFloor;
		AdjustFloorHeight();
		if (!bWatched && Velocity.SizeSquared2D() < FMath::Square(SlideExitSpeed)) ExitSlide();
	}
	else
	{
		// Over an edge: it goes on where it comes down
		bSlideOnLand = bSlideGoesOn = bWantsToCrouch;
		SlideOnLandSpeed = Velocity.Size2D();
		SetMovementMode(MOVE_Falling);
	}
}

void UShooterMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
	const AShooterCharacter* Shooter = Cast<AShooterCharacter>(CharacterOwner);
	if (Shooter && MovementMode == MOVE_Flying && Shooter->GetClimbOverVelocity(DeltaTime, Velocity)) return;
	if (Shooter && MovementMode == MOVE_Flying && Shooter->IsLadderHeldBack()) Velocity.Z = FMath::Min(Velocity.Z, 0.);
	if (Shooter == nullptr || MovementMode != MOVE_Flying || !Shooter->IsOnLadderState() || !Shooter->GetLadder().bValid || Shooter->bLinkOver || Acceleration.SizeSquared2D() > 1.f) return;
	const FVector Way = (Shooter->GetLadder().Stand() - UpdatedComponent->GetComponentLocation()) * FVector(1., 1., 0.);
	const FVector Pull = (Way * 9.f).GetClampedToMaxSize(260.f);
	Velocity.X = Pull.X;
	Velocity.Y = Pull.Y;
}

void UShooterMovementComponent::HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta)
{
	Super::HandleImpact(Hit, TimeSlice, MoveDelta);
	// Jumping up stairs the feet met the front of the next step and the jump stopped dead until the player dropped back down.
	// Walking takes a step that high: so does a jump. The run keeps its speed, and a jump still going up goes on from the step
	if (!HasValidData() || !IsFalling() || CharacterOwner == nullptr || Hit.bStartPenetrating) return;
	const float Rising = Velocity.Z;
	const FVector Along(MoveDelta.X, MoveDelta.Y, 0.f);
	if (Along.SizeSquared() < 0.01f || FMath::Abs(Hit.ImpactNormal.Z) > 0.7f || (Along | Hit.ImpactNormal) >= 0.f) return;
	const FVector Here = UpdatedComponent->GetComponentLocation();
	const float Half = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Feet = Here.Z - Half;
	if (Hit.ImpactPoint.Z - Feet > MaxStepHeight || Hit.ImpactPoint.Z < Feet) return;   // a wall, or below the feet

	// The top of the step, just past its edge
	const FVector Over = FVector(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, 0.f) + Along.GetSafeNormal() * 6.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(JumpStep), false, CharacterOwner);
	FHitResult Top;
	if (!GetWorld()->LineTraceSingleByChannel(Top, FVector(Over.X, Over.Y, Feet + MaxStepHeight + 2.f), FVector(Over.X, Over.Y, Feet - 2.f), UpdatedComponent->GetCollisionObjectType(), Params)
		|| Top.bStartPenetrating || !IsWalkable(Top)) return;
	const float Lift = Top.ImpactPoint.Z - Feet + 1.f;
	if (Lift <= 0.f || Lift > MaxStepHeight + 1.f) return;
	// Stairs, and crates from the ground, but no pulling up onto balconies and roofs: the floor below has to be within a plain jump and a step
	FHitResult Under;
	if (!GetWorld()->LineTraceSingleByChannel(Under, FVector(Here.X, Here.Y, Feet + 2.f), FVector(Here.X, Here.Y, Top.ImpactPoint.Z - StepReach), UpdatedComponent->GetCollisionObjectType(), Params)) return;

	FScopedMovementUpdate Step(UpdatedComponent, EScopedUpdate::DeferredUpdates);
	FHitResult Up;
	SafeMoveUpdatedComponent(FVector(0.f, 0.f, Lift), UpdatedComponent->GetComponentQuat(), true, Up);
	if (Up.bBlockingHit || Up.bStartPenetrating) { Step.RevertMove(); return; }   // no room for the head
	Top.Location = UpdatedComponent->GetComponentLocation();
	ProcessLanded(Top, 0.f, 1);
	// What is left of the jump once the step's height is taken off it
	const float Left = FMath::Square(FMath::Max(Rising, 0.f)) + 2.f * GetGravityZ() * Lift;
	if (Rising > 150.f && Left > FMath::Square(150.f) && IsMovingOnGround()) PendingRise = FMath::Sqrt(Left);
}

void UShooterMovementComponent::OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity)
{
	Super::OnMovementUpdated(DeltaSeconds, OldLocation, OldVelocity);
	if (AShooterCharacter* Climber = Cast<AShooterCharacter>(CharacterOwner); Climber && Climber->IsClimbingOver()) Climber->AfterClimbMove();
	if (PendingRise <= 0.f) return;
	if (IsMovingOnGround())
	{
		Velocity.Z = PendingRise;
		SetMovementMode(MOVE_Falling);
	}
	PendingRise = 0.f;
}

bool UShooterMovementComponent::CanWalkOffLedges() const
{
	if (bCanWalkOffLedges && IsCrouching() && CharacterOwner && CharacterOwner->IsPlayerControlled()) return true;
	return Super::CanWalkOffLedges();
}

bool UShooterMovementComponent::CanCrouchInCurrentState() const
{
	// A slide waiting for the ground keeps the body up through the jump; it goes down into the slide on landing
	if (IsFalling() && bSlideOnLand && !bSlideGoesOn && SlideOnLandSpeed >= GetSlideEnterSpeed() * 0.9f) return false;
	return Super::CanCrouchInCurrentState();
}
