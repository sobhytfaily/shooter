// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TurningInPlace.h"

#include "ShooterAnimInstance.generated.h"

/** One climber, in the mesh's space: left hand, right hand, left foot, right foot */
struct FClimb
{
	const class UAnimSequence* Clip = nullptr;
	float Alpha = 0.f;
	float Time = 0.f;                          // into the clip, 0 to 1
	FQuat Turn = FQuat::Identity;              // from the way the clip faces to the ladder
	FVector Pelvis = FVector::ZeroVector;
	FVector Out = FVector::YAxisVector;        // from the ladder to the body
	FVector Limb[4] = {};
};

/** Both hands on the bomb, in the mesh's space: left, right */
struct FBombWork
{
	float Alpha = 0.f;
	FVector Hand[2] = { FVector::ZeroVector, FVector::ZeroVector };   // wrists
	FVector Ahead = FVector::YAxisVector;
	float Tap = 0.f;                                                  // fingers of the right hand down, 0 to 1
};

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

	/** Loading the launcher: the left fist goes with the rocket to the tip of the tube */
	void CarryRocket(FPoseContext& Output) const;

	/** The left fingers lie on the gun instead of hanging open under it */
	void CloseFingers(FPoseContext& Output) const;
	FVector4 FingerCurl = FVector4(0., 0., 0., 0.);   // degrees, see AWeapon::LeftFingerCurl
	FVector LoadingFist = FVector::ZeroVector;
	float LoadingShare = 0.f;

	/** Longer or shorter steps, so the feet cover the ground at the speed the body really moves */
	void ScaleStride(FPoseContext& Output) const;

	/** Bends the back sideways, with everything above it: leaning round a corner */
	void LeanSideways(FPoseContext& Output, const FVector& Axis, float Angle) const;

	/** Bent over the bomb, open hands on it */
	void WorkOnBomb(FPoseContext& Output) const;
	FBombWork Work;

	/** On a ladder: the climbing clip turned to it, hands and feet on the rungs */
	void Climb(FPoseContext& Output);
	FClimb Rungs;

	/** In the mesh's space */
	FVector HandsPush = FVector::ZeroVector;
	FVector StrideDirection = FVector::ForwardVector;
	float StrideScale = 1.f;
	FVector LeanAxis = FVector::YAxisVector;
	float LeanAngle = 0.f;   // radians, to the right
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
	const FVector4& GetFingerCurl() const { return FingerCurl; }
	/** Where the left fist goes while loading the launcher, in the mesh's space. Returns how far it follows, 0 to 1 */
	float GetLoadingFist(FVector& Fist) const { Fist = LoadingFist; return LoadingShare; }

	/** Ground speed the clips are made for, at the rate the blend spaces play them. Faster or slower than that, the stride changes instead of the step rate. */
	UPROPERTY(EditAnywhere, Category = "Stride")
	float JogClipSpeed = 320.f;
	UPROPERTY(EditAnywhere, Category = "Stride")
	float AimWalkClipSpeed = 250.f;
	UPROPERTY(EditAnywhere, Category = "Stride")
	float CrouchClipSpeed = 230.f;
	UPROPERTY(EditAnywhere, Category = "Stride")
	float CrouchAimClipSpeed = 195.f;
	float GetStrideScale() const { return StrideScale; }
	const FClimb& GetClimb() const { return Rungs; }
	const FBombWork& GetBombWork() const { return Work; }
	UShooterAnimInstance();
	FVector GetStrideDirection() const { return StrideDirection; }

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
	void UpdateStride(float DeltaTime, const FVector& Velocity);
	void UpdateClimb(float DeltaTime);
	void UpdateBombWork(float DeltaTime);
	FVector TypeAt = FVector::ZeroVector;
	FBombWork Work;
	FClimb Rungs;
	float ClimbRest = 0.f;       // 1 = standing still on the rungs: whatever was in the air has landed
	int32 ClimbStep = 0;
	UPROPERTY()
	TObjectPtr<class UAnimSequence> ClimbClip;
	float StrideScale = 1.f;
	FVector StrideDirection = FVector::ForwardVector;
	FVector PistolOffset = FVector::ZeroVector;
	float PistolAlpha = 0.f;
	FVector HandsPush = FVector::ZeroVector;
	FVector LoadingFist = FVector::ZeroVector;
	float LoadingShare = 0.f;
	FVector4 FingerCurl = FVector4(0., 0., 0., 0.);
	float FingerAlpha = 0.f;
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
