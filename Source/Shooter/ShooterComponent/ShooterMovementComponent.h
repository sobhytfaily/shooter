// Predicted sprint / aim speed changes for the shooter character (NET-012 / BUG-032).

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ShooterMovementComponent.generated.h"

/**
 * Sprint and aim are compressed move flags (FLAG_Custom_0 / FLAG_Custom_1) so the server simulates each client move at
 * the same speed the client used. Speeds are not stored here: they are read from AShooterCharacter
 * (WalkSpeed / SprintSpeed) and UCombatComponent (AimWalkSpeed).
 */
UCLASS()
class SHOOTER_API UShooterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	// Set by the locally controlled character each frame (UpdateSprint / SetAiming). On the server these are
	// overwritten from the move flags for remote clients.
	bool bWantsToSprint = false;
	bool bWantsToAim = false;

	virtual float GetMaxSpeed() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual class FNetworkPredictionData_Client* GetPredictionData_Client() const override;

	class FSavedMove_Shooter : public FSavedMove_Character
	{
	public:
		typedef FSavedMove_Character Super;

		uint8 bSavedWantsToSprint : 1;
		uint8 bSavedWantsToAim : 1;

		FSavedMove_Shooter()
			: bSavedWantsToSprint(false)
			, bSavedWantsToAim(false)
		{
		}

		virtual void Clear() override;
		virtual uint8 GetCompressedFlags() const override;
		virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override;
		virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override;
		virtual void PrepMoveFor(ACharacter* C) override;
	};

	class FNetworkPredictionData_Client_Shooter : public FNetworkPredictionData_Client_Character
	{
	public:
		typedef FNetworkPredictionData_Client_Character Super;

		FNetworkPredictionData_Client_Shooter(const UCharacterMovementComponent& ClientMovement)
			: Super(ClientMovement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override;
	};
};
