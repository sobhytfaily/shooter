#include "ShooterMovementComponent.h"
#include "GameFramework/Character.h"
#include "Shooter/ShooterCharacter.h"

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
		return ShooterOwner->GetGroundMoveSpeed(bAim, bSprint);
	}
	default:
		return Super::GetMaxSpeed(); // flying (ladder) / swimming
	}
}

void UShooterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);

	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToAim = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;

	// Server: the client's sprint request is validated (T-0007 / NET-003) and mirrored into bIsSprinting
	if (AShooterCharacter* ShooterOwner = Cast<AShooterCharacter>(CharacterOwner))
	{
		if (ShooterOwner->HasAuthority())
		{
			bWantsToSprint = ShooterOwner->ServerValidateSprintMove(bWantsToSprint, bWantsToAim);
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
	return Result;
}

bool UShooterMovementComponent::FSavedMove_Shooter::CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const
{
	const FSavedMove_Shooter* Other = static_cast<const FSavedMove_Shooter*>(NewMove.Get());
	if (Other == nullptr
		|| bSavedWantsToSprint != Other->bSavedWantsToSprint
		|| bSavedWantsToAim != Other->bSavedWantsToAim)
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
	}
}

void UShooterMovementComponent::FSavedMove_Shooter::PrepMoveFor(ACharacter* C)
{
	Super::PrepMoveFor(C);

	if (UShooterMovementComponent* Movement = Cast<UShooterMovementComponent>(C ? C->GetCharacterMovement() : nullptr))
	{
		Movement->bWantsToSprint = bSavedWantsToSprint;
		Movement->bWantsToAim = bSavedWantsToAim;
	}
}

FSavedMovePtr UShooterMovementComponent::FNetworkPredictionData_Client_Shooter::AllocateNewMove()
{
	return MakeShared<FSavedMove_Shooter>();
}
