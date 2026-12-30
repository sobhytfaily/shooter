#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shooter/Weapon/CharmSwing.h"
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
	/** For tests: how far the knife hand's wrist is bent, degrees */
	float GetKnifeWrist() const;
	/** The own knife met a body or a wall */
	void KnifeMet(bool bBody, bool bStab);
	/** True while the arms and gun are on screen */
	bool IsShowing() const { return bShowing; }
	/** How far the wrists are bent, left and right, degrees; and how far they would be if the forearm did not follow */
	float WristBend[2] = { 0.f, 0.f }, WristWas[2] = { 0.f, 0.f };
	/** Something was put on or taken off this gun */
	void GunChanged(AWeapon* Weapon) { if (GunFor.Get() == Weapon) RebuildGun(Weapon); }
	/** How much further away than its own distance every gun is aimed with, cm */
	static float GetAimingAway() { return GetDefault<UFirstPersonRigComponent>()->FurtherAwayAiming; }
	/** Writes the hold of the gun in hand to the log, for docs/weapons/make_holds.py */
	void LogHold() const;
#if !UE_BUILD_SHIPPING
	/** The gun as drawn and both arms on it, all in the gun's own axes, for docs/weapons/fit_fingers.js */
	bool WriteGrip(const FString& File) const;
#endif
	/** 0..1: the sights are up and the gun is held normally */
	float GetSightAlpha() const;
	/** Where the tube sight's glass is on the screen at this moment, from the gun itself: its middle off the screen's middle and half its opening
	 *  (shares of half the width; X right, Y down), and how far the gun is rolled. False: no such sight */
	bool GetOpticView(FVector2f& Middle, float& Half, float& Roll) const;
	FTransform GunViewNow;   // the gun in camera axes, as placed for this picture
	/** A knock through the gun, down for plus */
	void Jolt(float Strength);
	/** 0..1: how far the last shot still throws the gun */
	float GetKick() const { return FMath::Clamp(Recoil, 0.f, 1.f); }
	/** A shot was fired: kick the gun back */
	void AddRecoil(float Strength);
	/** A heavy pistol: it throws the hands up and back, and they have to bring it down again */
	void Slam(float Size);
	/** Where an effect at this point of the real gun has to spawn to line up with the gun on screen */
	FTransform ToScreenGun(const FTransform& RealGunPoint) const;
	/** First-person field of view, shrink and near plane */
	void ModifyView(FMinimalViewInfo& View) const;

	/** Moves arms and gun together away from the eye, cm: every gun, every hold and every reload at once, nothing else changes */
	UPROPERTY(EditAnywhere, Category = "First Person")
	float FurtherAway = 11.f;
	/** The same while aiming. Straight along the line of sight, so the sights stay on the point the shot goes to */
	UPROPERTY(EditAnywhere, Category = "First Person")
	float FurtherAwayAiming = 15.f;
	/** Guns with a real scope, from the hip */
	UPROPERTY(EditAnywhere, Category = "First Person")
	float FurtherAwayScoped = 7.f;
	/** Radius of the picture in a scope, as a share of the screen height */
	UPROPERTY(EditAnywhere, Category = "First Person")
	float ScopeSize = 0.42f;
	/** The flash at the barrel as the shooter sees it: 1 is the size everybody else sees. Each gun has its own share on top (FirstPersonFlash) */
	UPROPERTY(EditAnywhere, Category = "First Person")
	float FlashSize = 0.55f;
	UPROPERTY(EditAnywhere, Category = "First Person")
	float FlashSizeAiming = 0.28f;
	/** This machine's player looks through these eyes */
	bool IsOwnView() const;
	/** The gun comes up from below, as after the bomb: the end of the opening dive */
	void ComeUp() { SwapLower = 1.f; }
	void Flash(class UParticleSystem* Look);
	/** The same for a gun whose fire animation holds the flash: the animation lights it some frames after the shot */
	void FlashOf(const class UAnimationAsset* FireAnimation);
	/** The smoke behind a shot: the kick throws the view and the gun up, its start has to go with them */
	void AddTrail(class UParticleSystemComponent* Trail);

private:
	struct FCopy
	{
		TWeakObjectPtr<UMeshComponent> Source;
		TWeakObjectPtr<UMeshComponent> Copy;
	};

	void SetShowing(bool bShow);
	void CheckArms(AShooterCharacter* Character);
	/** Hands as animated; shoulders fixed under the camera and elbows solved, so the arms always come in from the bottom of the view */
	/** The sculpted hands (docs/characters/hands) have fingers of their own length; the bought gloves go by the body's */
	bool HasRealHands() const;
	void OwnFingers(TArray<FTransform>& Pose) const;
	void PoseArms(const FTransform& Camera);
	void FinishCopy(UMeshComponent* Copy, const UMeshComponent* Source);
	void RebuildGun(AWeapon* Weapon);
	void SetStrapSwing(AWeapon* Weapon, float Amount);
	/** Where the left wrist goes on the gun in first person (world) */
	FTransform GetLeftGrip(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton) const;
	FVector ReachForMag(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton, const FVector& Moved);
	void PoseMag(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton);
	// A reload led by the hand itself: grip, magazine, pouch, magazine, bolt (HandShapes.inl)
	TSharedPtr<class FHandShapes> Shapes;
	TSharedPtr<class FInspectHands> RackHands;   // the trigger hand at the handle of the machine gun, last thing in its reload
	TSharedPtr<class FInspectHands> LookHands;   // looking the gun over (InspectMoves.inl)
	FString GunName;            // its class, as the lists of holds and reloads know it
	float WorkTime = -1.f;      // seconds into it, -1 = not at it
	bool bWorkEmpty = false;
	FTransform WorkHand = FTransform::Identity;   // the hand now, in the gun's axes
	FVector WorkSeat = FVector::ZeroVector;       // the magazine's bone in them
	bool bWorkPosed = false;
	float LedLoad = -1.f, LedRate = 0.f;          // share of a reload with keys of its own, run on to its end after the clip fades out
	// 1 while a rifle is loaded: its sleeve is a little longer then, else its end shows in the corner
	float RifleSleeve = 0.f;
	FVector GrenadeAt = FVector::ZeroVector;      // world, before Shift
	bool bGrenadeHeld = false;
	FTransform MagWay = FTransform::Identity;     // the magazine, away from its place
	void TickWork(float DeltaTime);
	const struct FReferenceSkeleton* OwnSkeleton() const;
	float BodySize() const;
	/** The knob the right hand goes to, in the gun's axes, and how far it is there */
	float GetRack(FVector& Knob, double& Roll) const;
	void PoseWorkParts();
	bool PoseLookGun();
public:
#if !UE_BUILD_SHIPPING
	static float HeldWork;      // holds the reload at this second, for looking at it
	static bool bHeldEmpty;
#endif
private:
	// Reload: the magazine leaves with the left hand and comes back with it
	enum class EMagStep : uint8 { None, Waiting, Out, Fetched, Done };
	EMagStep MagStep = EMagStep::None;
	TWeakObjectPtr<class UPoseableMeshComponent> MagGun;
	TWeakObjectPtr<class UPoseableMeshComponent> LookGun;   // the gun with its slide pulled, while it is looked over
	TWeakObjectPtr<class UStaticMeshComponent> Shell;   // shotgun: one at a time
	FTransform ShellAt = FTransform::Identity;          // world, before Shift
	bool bShellInHand = false;
	FTransform RocketHeld = FTransform::Identity;       // gun space: how the hand had it before it went to the tip
	float ShellIn = 0.f;                                // 1 = in the hand, 0 = in the gun
	bool IsRocket() const;
	/** The launcher on end in front of the eyes, the tip of its tube in reach of the left hand (relative to the camera) */
	FTransform GetRocketWork() const;
	/** Loading the launcher: how far the left hand has to move (body space) to carry the rocket to the tip and push it in */
	FVector ReachWithRocket(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton, const FVector& Moved);
	void PoseShell(const TArray<FTransform>& Pose, const struct FReferenceSkeleton& Skeleton);
	int32 MagBone = INDEX_NONE;
	// Laying in a belt: the gun hangs on springs between the hands. Where it is off its hold, and how fast it moves (cm; pitch, yaw, roll in degrees)
	FVector BeltAt = FVector::ZeroVector, BeltSpeed = FVector::ZeroVector;
	FVector BeltTurn = FVector::ZeroVector, BeltTurnSpeed = FVector::ZeroVector;
	float InspectHeld = 0.f;   // 1 = the gun is being looked over
	bool bKeepGrip = false;   // a pistol being loaded stays in the trigger hand exactly as it was held
	FVector Head = FVector::ZeroVector;   // pitch, yaw, roll the eyes take from the work of the hands
	float HeadOn = 0.f;
	uint64 HeadFrame = 0;
	float BeltSway = 0.f;   // 1 while it lasts: steps and strafing go through gun and free hand more
	float MagInHand = 0.f;
	FVector MagMoved = FVector::ZeroVector;   // how far it is out, in the axes of the gun: a magazine that was put on goes with it
	float MagReach = 0.f;
	float MagDistance = 0.f;   // from the hand to the magazine, before corrections
	float MagDrop = 0.f;       // and how far above the magazine the hand is
	float MagDoneFor = 0.f;    // time since the hand came back to the gun with it
	float MagClosest = 100.f;  // and the nearest it has come to the gun since
	TWeakObjectPtr<AWeapon> StrapFor;
	float StrapSwing = 1.f;
	/** The hold measured once for every gun (FirstPersonHolds.inl): right from the first moment, also for a gun that is picked up on the run */
	bool LoadHold(const AWeapon* Weapon, const FString& Kind);
	static bool HasHold(const AWeapon* Weapon, const TCHAR* Kind = nullptr);
	/** The hold of a gun that was never held normally yet, worked out from the previous gun's fingers */
	void GuessHold(const AWeapon* Weapon);
	UMeshComponent* MakeCopy(UMeshComponent* Source);
	float GetFurtherAway() const;
	/** Where the eye goes on the gun in hand: the gun's own values, or on the way from the sight before to the one after it (AWeapon::AimViews) */
	struct FSightPose { FQuat Turn = FQuat::Identity; FVector Sight = FVector::ZeroVector; float Distance = 24.f, OwnFov = 72.f, Scope = 0.f; };
	FSightPose SightNow, SightFrom;
	float ViewBlend = 1.f;
	double SightAt = -100.;
	TWeakObjectPtr<const AWeapon> SightOf;
	void FollowSight(const AWeapon& Weapon, float DeltaTime);
	/** Gun pose relative to the camera */
	FTransform ComputeGunView(const AWeapon* Weapon, float DeltaTime);
	/** The fire animation lights the flash on the real gun, which its owner does not see: only the others get that one */
	void TakeFlash(const AWeapon* Weapon);
	TWeakObjectPtr<class UParticleSystemComponent> FlashNow;
	float FlashTime = -1.f;
	TArray<TWeakObjectPtr<class UParticleSystemComponent>> Trails;
	float TrailTime = -1.f;
	UPROPERTY() TObjectPtr<class UParticleSystem> RifleFlash;   // the same flash with far less light: see docs/props/make_flash.py
	AShooterCharacter* GetCharacter() const;

	/** The knife is in the hand: its own arms, nothing of the gun's. True: this picture is done */
	bool TickKnife(AShooterCharacter* Character, const class APlayerController* PC, float DeltaTime);
	TSharedPtr<class FKnifeHands> KnifeHands;
	bool bKnife = false;

	/** Keeps the runtime-made components alive */
	UPROPERTY(Transient) TArray<TObjectPtr<UMeshComponent>> Owned;

	FCopy Arms;
	TWeakObjectPtr<class USkeletalMesh> ArmsLook;
	/** Gloves the player chose, over the arms in place of the soldier's own; they take every pose from the arms (docs/systems/gloves.md) */
	void TickGloves(const AShooterCharacter* Character);
	UPROPERTY(Transient) TObjectPtr<class UPoseableMeshComponent> Gloves;
	FName GlovesFor;
	FCopy Grenade;
	TArray<FCopy> GunParts;
	FCharmSwing CharmOnScreen;
	TWeakObjectPtr<AWeapon> GunFor;

	bool bShowing = false;
	/** Real world -> on-screen set, rigid */
	FTransform Shift = FTransform::Identity;
	/** Chest pose relative to the camera while the gun is held normally; reloads and throws are played from here */
	FTransform ChestView = FTransform::Identity;
	bool bHasChestView = false;
	/** Both arms relative to the gun, taken from the normal hold. Sprint and slide clips grip the gun differently, so they use this. */
	TMap<int32, FTransform> HeldHands;
	bool bOwnHold = false;   // the trigger hand is measured for this gun: nothing is learned over it
	bool bOwnLeft = false;   // the left hand is fitted as well: never learned from a clip
	/** The left hand's grip on this gun is known: only then can it keep the gun while the other hand throws */
	bool bLeftHoldKnown = false;
	/** By class of gun and by what the left hand holds on it (AWeapon::HoldKind) */
	static TMap<TPair<TWeakObjectPtr<UClass>, FName>, TMap<int32, FTransform>>& TypeHolds();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	FName HoldFor;   // HeldHands is this hold of the gun
	TMap<TPair<TWeakObjectPtr<AWeapon>, FName>, TMap<int32, FTransform>> KnownHolds;   // per gun, so a gun coming up is already held right
	/** 1 = the gun is down out of view: the old one sinks, the new one comes up */
	float SwapLower = 0.f;
	bool bComesUp = false;
	// On a ladder, climbing over something, at the bomb: the own body as it really moves, with the sleeves and hands of the first person on it
	void TickOwnBody(AShooterCharacter* Character);
	/** The own shadow moves as the arms and the gun on the screen do (OwnShadow.h) */
	void TickOwnShadow(AShooterCharacter* Character);
	TSharedPtr<class FOwnShadow> OwnShadow;
	TWeakObjectPtr<class UPoseableMeshComponent> Trunk;
	bool bOwnBody = false;
	float HeldAlpha = 0.f;
	float ThrowView = 0.f;   // 1 = the grenade hand is brought into view
	float BoltHand = 0.f;    // 1 = the right hand is on the bolt
	float ThrowGun = 0.f;    // 1 = the left hand has the gun, lowered, while the right one throws
	FTransform GunOnScreen = FTransform::Identity;   // world, where the gun is drawn
	float HoldAlpha = 1.f;
	FTransform RocketLeft;   // the launcher against its normal hold as its reload ended
	bool bRocketLeft = false;
	float AimAlpha = 0.f;
	float SprintAlpha = 0.f;
	float AirAlpha = 0.f;
	float BobPhase = 0.f;
	float BobAmount = 0.f;
	float Recoil = 0.f;
	float RecoilTarget = 0.f;
	/** Each shot twists the gun its own way: roll and yaw, -1..1 */
	FVector2D RecoilTwist = FVector2D::ZeroVector;
	/** Degrees up, cm back and up, degrees rolled over: on springs */
	FVector Thrown = FVector::ZeroVector, ThrownSpeed = FVector::ZeroVector;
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
