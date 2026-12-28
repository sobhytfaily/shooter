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
	bool bWantsKnife = false;   // the knife is in the hand (FLAG_Custom_2): a little faster, and no gun to carry

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual float GetMaxSpeed() const override;
	// Falling gets heavier the faster you drop. Uses only the simulated velocity, so client prediction and the
	// server's replay of the same move get the same gravity (a per-Tick GravityScale ramp caused corrections).
	virtual float GetGravityZ() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual class FNetworkPredictionData_Client* GetPredictionData_Client() const override;

	// ---------------- Sliding (custom movement mode, predicted)
	// Crouch while moving at sprint speed on the ground starts a slide: a speed burst, then friction slows it down;
	// slopes speed it up. Crouch again or jump to cancel. Driven only by the crouch flag + velocity, which are
	// already part of every saved move, so client and server simulate it identically.
	enum ECustomMode : uint8 { CMOVE_None = 0, CMOVE_Slide = 1 };

	UFUNCTION(BlueprintPure, Category = "Movement|Slide")
	bool IsSliding() const { return MovementMode == MOVE_Custom && CustomMovementMode == CMOVE_Slide; }

	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideEnterSpeedRatio = 0.85f;   // of the character's sprint speed (BP: walk 450 / sprint 650)
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideEnterImpulse = 380.f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideExitSpeed = 320.f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideFriction = 1.1f; 
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideGravity = 3200.f;      // pull along slopes
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideMaxSpeed = 1500.f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideSteering = 0.25f;     // 0 = no steering
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideCooldown = 0.7f;
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideStepHeight = 30.f;    // a slide goes over a lip or a step this high
	UPROPERTY(EditDefaultsOnly, Category = "Movement|Slide") float SlideInputGrace = 0.2f;    // crouch this soon after slowing down still slides

	/** The gun in the hands is part of a jump and of a slide, as of running: known alike on the player's machine and the server */
	virtual bool DoJump(bool bReplayingMoves, float DeltaTime) override;
	float GetSlidePush() const;

	virtual bool IsMovingOnGround() const override;
	/** A jump up stairs takes the next step as walking does, instead of stopping dead against it */
	virtual void HandleImpact(const FHitResult& Hit, float TimeSlice = 0.f, const FVector& MoveDelta = FVector::ZeroVector) override;
	virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;
	virtual bool CanCrouchInCurrentState() const override;
	/** Crouched players walk off edges like standing ones. Bots keep to their roof: they crouch behind cover and sidestep there */
	virtual bool CanWalkOffLedges() const override;
	/** Put onto a step while still rising: the rest of the jump goes on from there */
	float PendingRise = 0.f;
	static constexpr float StepReach = 195.f;   // as high over the floor a jump may still take a step
	virtual float GetMaxBrakingDeceleration() const override;
	/** On a ladder: drawn to its middle, unless the player steps aside */
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;

protected:
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

private:
	void PhysSlide(float DeltaTime, int32 Iterations);
	bool CanStartSlide() const;
	float GetSlideEnterSpeed() const;
	void ExitSlide();
	float LastSlideEndTime = -100.f;
	float LastFastTime = -100.f;        // last time we were at slide speed on the ground (input forgiveness)
	bool bCrouchWanted = false;         // crouch was wanted last update (a fresh press in the air queues a slide)
	bool bSlideOnLand = false;          // crouch pressed mid-jump: slide as the feet touch down
	float SlideOnLandSpeed = 0.f;       // the run's speed when it was pressed, held until landing
	bool bSlideGoesOn = false;          // a slide went over an edge: it goes on below, without a second push
	/** How much the ground rises (above 0) or falls over the next steps, as a share of the way. Stairs are level under the feet and a slope all the same */
	float GetSlopeAhead(const FVector& Way) const;
	bool bJustLanded = false;
	FVector LandVelocity = FVector::ZeroVector;
	float LastFastSpeed = 0.f;
	FVector LastFastDir = FVector::ZeroVector;

public:

	class FSavedMove_Shooter : public FSavedMove_Character
	{
	public:
		typedef FSavedMove_Character Super;

		uint8 bSavedWantsToSprint : 1;
		uint8 bSavedWantsToAim : 1;
		uint8 bSavedWantsKnife : 1;

		FSavedMove_Shooter()
			: bSavedWantsToSprint(false)
			, bSavedWantsToAim(false)
			, bSavedWantsKnife(false)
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
