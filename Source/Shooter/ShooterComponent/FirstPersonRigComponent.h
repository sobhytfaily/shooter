#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FirstPersonRigComponent.generated.h"

class AShooterCharacter;
class AWeapon;
class UMeshComponent;
class USkeletalMeshComponent;
struct FMinimalViewInfo;

/**
 * First-person arms and gun, only for the local human player. They copy the third-person pose (so the hands sit on the gun
 * exactly as other players see them) but the whole set is moved rigidly so the gun stays at a chosen place in front of the camera.
 * Drawn as first-person geometry: own field of view, and shrunk toward the camera so it never enters walls.
 * Purely visual: shots, hitboxes and other players use the real body and gun.
 */
UCLASS()
class SHOOTER_API UFirstPersonRigComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFirstPersonRigComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** True when the character has an arms mesh, so the third-person body can stay hidden in first person */
	bool IsAvailable() const;
	/** True while the arms and gun are on screen */
	bool IsShowing() const { return bShowing; }
	/** 0..1: the sights are up and the gun is held normally */
	float GetSightAlpha() const;
	/** Radius of the scope's opening on screen, as a share of the screen height */
	float GetScopeRadius() const;
	/** A shot was fired: kick the gun back */
	void AddRecoil(float Strength);
	/** Where an effect at this point of the real gun has to spawn to line up with the gun on screen */
	FTransform ToScreenGun(const FTransform& RealGunPoint) const;
	/** First-person field of view, shrink and near plane */
	void ModifyView(FMinimalViewInfo& View) const;

private:
	struct FCopy
	{
		TWeakObjectPtr<UMeshComponent> Source;
		TWeakObjectPtr<UMeshComponent> Copy;
	};

	void SetShowing(bool bShow);
	void CheckArms(AShooterCharacter* Character);
	/** Hands as animated; shoulders fixed under the camera and elbows solved, so the arms always come in from the bottom of the view */
	void PoseArms(const FTransform& Camera);
	void FinishCopy(UMeshComponent* Copy, const UMeshComponent* Source);
	void RebuildGun(AWeapon* Weapon);
	void SetStrapSwing(AWeapon* Weapon, float Amount);
	/** Where the left wrist goes on the gun in first person (world) */
	FTransform GetLeftGrip(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton) const;
	FVector ReachForMag(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton, const FVector& Moved);
	void PoseMag(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton);
	// Reload: the magazine leaves with the left hand and comes back with it
	enum class EMagStep : uint8 { None, Waiting, Out, Fetched, Done };
	EMagStep MagStep = EMagStep::None;
	TWeakObjectPtr<class UPoseableMeshComponent> MagGun;
	TWeakObjectPtr<class UStaticMeshComponent> Shell;   // shotgun: one at a time
	FTransform ShellAt = FTransform::Identity;          // world, before Shift
	bool bShellInHand = false;
	float ShellIn = 0.f;                                // 1 = in the hand, 0 = in the gun
	bool IsRocket() const;
	void PoseShell(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton);
	int32 MagBone = INDEX_NONE;
	float MagInHand = 0.f;
	float MagReach = 0.f;
	float MagDistance = 0.f;   // from the hand to the magazine, before corrections
	float MagDrop = 0.f;       // and how far above the magazine the hand is
	TWeakObjectPtr<AWeapon> StrapFor;
	float StrapSwing = 1.f;
	/** The hold of a gun that was never held normally yet, worked out from the previous gun's fingers */
	void GuessHold(const AWeapon* Weapon);
	UMeshComponent* MakeCopy(UMeshComponent* Source);
	/** Gun pose relative to the camera */
	FTransform ComputeGunView(const AWeapon* Weapon, float DeltaTime);
	AShooterCharacter* GetCharacter() const;

	/** Keeps the runtime-made components alive */
	UPROPERTY(Transient) TArray<TObjectPtr<UMeshComponent>> Owned;

	FCopy Arms;
	TWeakObjectPtr<class USkeletalMesh> ArmsLook;
	FCopy Grenade;
	TArray<FCopy> GunParts;
	TWeakObjectPtr<AWeapon> GunFor;

	bool bShowing = false;
	/** Real world -> on-screen set, rigid */
	FTransform Shift = FTransform::Identity;
	/** Chest pose relative to the camera while the gun is held normally; reloads and throws are played from here */
	FTransform ChestView = FTransform::Identity;
	bool bHasChestView = false;
	/** Both arms relative to the gun, taken from the normal hold. Sprint and slide clips grip the gun differently, so they use this. */
	TMap<int32, FTransform> HeldHands;
	TMap<TWeakObjectPtr<AWeapon>, TMap<int32, FTransform>> KnownHolds;   // per gun, so a gun coming up is already held right
	/** 1 = the gun is down out of view: the old one sinks, the new one comes up */
	float SwapLower = 0.f;
	float HeldAlpha = 0.f;
	float ThrowView = 0.f;   // 1 = the grenade hand is brought into view
	float HoldAlpha = 1.f;
	float AimAlpha = 0.f;
	float SprintAlpha = 0.f;
	float AirAlpha = 0.f;
	float BobPhase = 0.f;
	float BobAmount = 0.f;
	float Recoil = 0.f;
	float RecoilTarget = 0.f;
	/** Each shot twists the gun its own way: roll and yaw, -1..1 */
	FVector2D RecoilTwist = FVector2D::ZeroVector;
	/** Speed along the view, as a share of walking speed: the gun lags behind starts and stops and leans into strafes */
	FVector2D MoveLag = FVector2D::ZeroVector;
	float LowAlpha = 0.f;   // crouched or sliding: the gun is tucked in and canted
	float FallSpeed = 0.f;
	/** Landing dip, a spring in cm */
	float Dip = 0.f;
	float DipSpeed = 0.f;
	FVector2D Sway = FVector2D::ZeroVector;
	FRotator LastView = FRotator::ZeroRotator;
};
