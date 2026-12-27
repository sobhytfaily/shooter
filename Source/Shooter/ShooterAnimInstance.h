// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "TurningInPlace.h"

#include "Shooter/Knife/KnifeHands.h"
#include "Shooter/Movement/MoveLayer.h"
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

/** The right hand on the sniper's bolt while the left one holds the gun */
struct FBoltWork
{
	float Alpha = 0.f;                         // 1 = the hand is on the knob
	float Pulled = 0.f;                        // 1 = the bolt is all the way back
	FTransform GunOnHand = FTransform::Identity;   // the gun in the space of the hand that carries it
	FVector Knob = FVector::ZeroVector;        // in the space of the gun
};

/** The gun being looked over: it is taken along with both hands on it */
struct FInspectWork
{
	float Alpha = 0.f;
	FVector Move = FVector::ZeroVector;        // cm forward, right, up
	FVector Turn = FVector::ZeroVector;        // pitch, yaw, roll
	FTransform GunOnHand = FTransform::Identity;
};

/** Something solid in front of the barrel: the gun comes in with both hands on it, in the mesh's space */
struct FGunRoom
{
	bool bOn = false;
	FQuat Turn = FQuat::Identity;
	FVector Move = FVector::ZeroVector;
	FTransform GunOnHand = FTransform::Identity;
};

/** The knife in the hand of the whole body: the same moves as in first person (KnifeMoves.inl), seen from the neck instead of the eyes */
struct FKnifeWork
{
	float Alpha = 0.f;
	FQuat View = FQuat::Identity;              // the look, in the mesh's space: X ahead, Y right, Z up
	FVector At[2] = {};                        // the middle of each fist, in the look, from the neck: right, left
	FVector Fingers[2] = {}, Thumb[2] = {};
	float Twist = 0.f, Bend = 0.f;             // the back turns with the arm and goes into the stab, radians
	float Pump = 0.f;                          // how much the arms go with the legs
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

	/** The hand as it would carry the gun, in the space of the real right hand. Not the same while that one works the bolt */
	FTransform Carrying = FTransform::Identity;

	/** What the wall in front did to the gun, in the mesh's space */
	FTransform RoomShift = FTransform::Identity;

	/** The right fist with the knife, in the mesh's space: X along the fingers, Y to the thumb side, the wrist at 0 */
	FTransform KnifeFist = FTransform::Identity;

	/** Starts, stops, turns and strides of the whole body. It hangs in the graph where its own movement was */
	FMoveLayer Moves;

protected:
	virtual void Initialize(UAnimInstance* InAnimInstance) override;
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
	FVector ThumbWay = FVector::ZeroVector;   // where the thumb goes, in the space of the hand; how long it is says how far

	/** The feet stay while somebody looks around: turned far, the left arm is too short for a hold far out. The gun comes in by what is missing */
	void BringGunIn(FPoseContext& Output) const;
	FVector LeftHold = FVector::ZeroVector;   // the left wrist, in the space of the right hand
	float ReachShare = 0.f;
	FVector LoadingFist = FVector::ZeroVector;
	float LoadingShare = 0.f;

	/** Longer or shorter steps, so the feet cover the ground at the speed the body really moves */
	void ScaleStride(FPoseContext& Output) const;

	/** Bends the back sideways, with everything above it: leaning round a corner */
	void LeanSideways(FPoseContext& Output, const FVector& Axis, float Angle) const;

	/** Right arm with the knife, left arm up as a guard */
	void HoldKnife(FPoseContext& Output);
	FKnifeWork Knife;
	// Round a knife the hands hang on the neck, but not on every bob of it: where they take it to be, and how far the arms are in their swing
	FVector KnifeNeck = FVector::ZeroVector;
	double KnifeSwing = 0.;
	float KnifeWaited = 0.f;
	bool bKnifeKnown = false;

	/** Bent over the bomb, open hands on it */
	void WorkOnBomb(FPoseContext& Output) const;
	FBombWork Work;

	/** The right hand leaves the grip, works the bolt and comes back. The gun hangs on that hand: Carrying keeps it in place */
	void WorkBolt(FPoseContext& Output);
	FBoltWork Bolt;
	void LookOver(FPoseContext& Output) const;
	FInspectWork Look;

	/** Turns and moves the gun with both hands on it. Gives what it did, in the mesh's space */
	FTransform MoveGun(FPoseContext& Output, const FTransform& GunOnHand, const FQuat& Turn, const FVector& Move, bool bAboutHand = false) const;
	FGunRoom Room;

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
	virtual void NativePostEvaluateAnimation() override;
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
	FVector GetThumbWay() const { return ThumbWay; }
	float GetReach(FVector& OutHold) const { OutHold = LeftHandTransform.GetLocation(); return ReachShare; }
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
	void SetMovesHooked(bool bHooked) { bMovesHooked = bHooked; }
	float GetStrideScale() const { return StrideScale; }
	const FClimb& GetClimb() const { return Rungs; }
	const FMoveInput& GetMoveInput() const { return MoveInput; }
	FString TellMoves();   // for the tests
	const FBombWork& GetBombWork() const { return Work; }
	const FKnifeWork& GetKnifeWork() const { return KnifeWork; }
	/** The body falls: no knife floats where the hand was */
	void DropKnife();
	const FBoltWork& GetBoltWork() const { return Bolt; }
	const FInspectWork& GetInspectWork() const { return Look; }
	const FGunRoom& GetGunRoom() const { return Room; }
	/** A point of the gun, where it would be without the wall in front of it: shots don't care that the barrel was taken aside */
	FVector WithoutWall(const FVector& Point) const;
	/** The hand that carries the gun, in the space of the real right hand (see FShooterAnimInstanceProxy) */
	const FTransform& GetCarrying() const { return Carrying; }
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
	void UpdateMoves(const FVector& Velocity);
	FMoveInput MoveInput;
	bool bMovesHooked = false;
	int32 StepsHeard = 0;
	/** The clips of MoveClips.inl, in that order */
	UPROPERTY()
	TArray<TObjectPtr<class UAnimSequence>> MoveClips;
	void UpdateClimb(float DeltaTime);
	void UpdateBombWork(float DeltaTime);
	void UpdateKnife(float DeltaTime);
	void UpdateBolt(float DeltaTime);
	FBoltWork Bolt;
	void UpdateInspect(float DeltaTime);
	FInspectWork Look;
	void UpdateGunRoom(float DeltaTime);
	FGunRoom Room;
	FTransform RoomShift = FTransform::Identity;
	float RoomTilt = 0.f;   // degrees, up is plus
	float RoomPull = 0.f;   // cm
	bool bRoomDown = false;
	float BoltAllowed = 0.f;
	FTransform Carrying = FTransform::Identity;
	FVector TypeAt = FVector::ZeroVector;
	FKnifeWork KnifeWork;
	FKnifeMoment KnifeNow;
	FKnifeParts KnifeParts;
	EKnifeMove KnifeShown = EKnifeMove::None;
	float KnifeTime = 0.f;
	FBombWork Work;
	FClimb Rungs;
	FVector StuckAt = FVector::ZeroVector;
	float StuckFor = 0.f;        // seconds of going backwards against a wall without getting anywhere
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
	FVector ThumbWay = FVector::ZeroVector;
	float ReachShare = 0.f;
	/** Where the gun points, relative to the view */
	FVector AimInView = FVector::ForwardVector;
	/** What somebody else aims at, bots included: along the line they aim, as far as the first thing in the way */
	FVector GetSeenTarget(float DeltaTime);
	float SeenRange = 5000.f;
	float SeenRangeWait = 0.f;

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
