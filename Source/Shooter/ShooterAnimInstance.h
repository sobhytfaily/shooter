// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TurningInPlace.h"

#include "ShooterAnimInstance.generated.h"

/**
 * Runs the animation graph, then sets the toes itself. The clips come from characters with other toe bones: played as they are,
 * they turn the right toe backwards into the boot and push both toes into the ground.
 */
USTRUCT()
struct FShooterAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FShooterAnimInstanceProxy() = default;
	explicit FShooterAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;

private:
	/** Moves both hands together by the same amount, so the grip on the gun stays as it is */
	void PushHands(FPoseContext& Output) const;

	/** In the mesh's space */
	FVector HandsPush = FVector::ZeroVector;
};

UCLASS()
class SHOOTER_API UShooterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaTime) override;
	/** Steps and reload sounds placed in the clips: the player's own ones are centred, everybody else's keep their direction. */
	virtual bool HandleNotify(const FAnimNotifyEvent& AnimNotifyEvent) override;
	/** Makes up for the distance to the camera that a centred sound no longer has. */
	UPROPERTY(EditAnywhere, Category = "Sound")
	float OwnSoundVolume = 0.8f;

	/** The clips all hold a rifle, which folds the arms up under the chin with a pistol. From there, both hands go this far
	 *  forward / right / up along the view (third person only). */
	UPROPERTY(EditAnywhere, Category = "Pistol")
	FVector PistolHoldOffset = FVector(20.f, -9.f, -2.f);
	UPROPERTY(EditAnywhere, Category = "Pistol")
	FVector PistolAimOffset = FVector(17.f, -9.f, 7.f);
	FVector GetHandsPush() const { return HandsPush; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FShooterAnimInstanceProxy(this); }


private:
	UPROPERTY(BlueprintReadOnly, Category = "Charater", meta = (AllowPrivateAccess = "true"))
		class AShooterCharacter* ShooterCharacter;

	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		float speed;

	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		bool IsInAir;

	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		bool isAccerlating;
	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		bool bWeaponEquipped;

	class AWeapon* EquippedWeapon;

	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		bool bIsCrouched;
	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		bool bAiming;
	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		float YawOffset;
	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		float Lean;

	FRotator CharacterRotationLastFrame;
	FRotator CharacterRotation;
	FRotator DeltaRotation;
	void UpdateHandsPush(float DeltaTime);
	FVector PistolOffset = FVector::ZeroVector;
	float PistolAlpha = 0.f;
	FVector HandsPush = FVector::ZeroVector;
	/** Where the gun points, relative to the view */
	FVector AimInView = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		float AO_Yaw;
	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		float AO_Pitch;
	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		FTransform LeftHandTransform;
	UPROPERTY(BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
		ETurningInPlace TurningInPlace;

	UPROPERTY(BlueprintReadOnly, Category = Movement, meta = (AllowPrivateAccess = "true"))
		FRotator RightHandRotation;

	UPROPERTY(BlueprintReadOnly, Category = Movement, meta = (AllowPrivateAccess = "true")) bool bLocallyControlled;
	UPROPERTY(BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))	bool bRotateRootBone;
	UPROPERTY(BlueprintReadOnly, meta = (AllowPrivateAccess = "true")) bool bElimed = false;
	UPROPERTY(BlueprintReadOnly, meta = (AllowPrivateAccess = "true")) bool bUseFabrick;
	UPROPERTY(BlueprintReadOnly, meta = (AllowPrivateAccess = "true")) bool bUseAimOffsets;
	UPROPERTY(BlueprintReadOnly, meta = (AllowPrivateAccess = "true")) bool bTransformRightHand;

	UPROPERTY(BlueprintReadOnly, meta = (AllowPrivateAccess = "true")) bool bHoldingTheFlag;

	// Sprint
	UPROPERTY(BlueprintReadOnly, Category = "Movement|Sprint", meta = (AllowPrivateAccess = "true"))
	bool bIsSprinting = false;

	UPROPERTY(BlueprintReadOnly, Category = "Movement|Sprint", meta = (AllowPrivateAccess = "true"))
	float SprintAnimPlayRate = 1.0f;

	// Directional sprint: the legs turn toward the movement direction (Rotate Root Bone) while the spine turns back
	// so the upper body and camera-facing stay forward. 0 when not sprinting.
	UPROPERTY(BlueprintReadOnly, Category = "Sprint", meta = (AllowPrivateAccess = "true"))
	float SprintWarpYaw = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Sprint", meta = (AllowPrivateAccess = "true"))
	float SprintSpineYaw = 0.f;   // per spine bone (3 bones share the counter-rotation)

};
