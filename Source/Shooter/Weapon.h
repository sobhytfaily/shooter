// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon/WeaponTypes.h"
#include "Shooter/Team.h"
#include "Weapon.generated.h"
UENUM(BlueprintType)
enum class EWeaponState : uint8
{
	EWS_intial UMETA(DisplayName = "Intial State"),
	EWS_Equipped UMETA(DisplayName = "Equipped"),
	EWS_Dropped UMETA(DisplayName = "Dropped"),
	EWS_EquippedSecondary UMETA(DisplayName = "EquippedSecondary"),
	//EWS_Reloading UMETA(DisplayName = "Reloading"),
	EWS_MAX UMETA(DisplayName = "DefualtMAX")
};
UENUM(BlueprintType)
enum class EFireType : uint8
{
	EFT_HitScan UMETA(DisplayName = "Hit Scan Weapon"),
	EFT_Projectile UMETA(DisplayName = "Projectile Weapon"),
	EFT_Shotgun UMETA(DisplayName = "Shotgun"),
	EFT_MAX UMETA(DisplayName = "DefualtMAX")
};
UCLASS()
class SHOOTER_API AWeapon : public AActor
{
	GENERATED_BODY()
	
public:	
	AWeapon();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_Owner() override;
	void SetHudAmmo();

	// The prompt itself is drawn by UMatchHudWidget
	void ShowPickUpWidget(bool BShowWidget);
	virtual void Fire(const FVector& HitTarget);
	/** The player's own shots play centred, everyone else's from where they stand */
	void PlayShotSound(class USoundBase* Sound, float Volume = 1.f, float Pitch = 1.f);

	virtual void Dropped();
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsCenter;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsLeft;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsRight;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsTop;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")

		class UTexture2D* CrosshairsBottom;


	//Automatic fire
	UPROPERTY(EditAnywhere, Category = "Combat")
		float FireDelay = 0.5f;

	/** Share of the usual walking, running and aiming speed while this is in the hands: a heavy gun is slower to carry */
	UPROPERTY(EditAnywhere, Category = "Combat")
		float CarrySpeed = 1.f;
	/** How fast the reload is played: below 1 takes longer */
	UPROPERTY(EditAnywhere, Category = "Combat")
		float ReloadSpeed = 1.f;

	// ---------------- A gun loaded with a belt: its own parts, hand and sounds, all led by how far the reload is (0..1)
	/** Cover, box, belt and handle over the whole reload */
	UPROPERTY(EditAnywhere, Category = "Reload") TObjectPtr<class UAnimSequence> ReloadMotion;
	UPROPERTY(EditAnywhere, Category = "Reload") TArray<FReloadKey> ReloadHand;
	UPROPERTY(EditAnywhere, Category = "Reload") TArray<FReloadCue> ReloadCues;
	bool LoadsBelt() const { return ReloadMotion != nullptr && ReloadHand.Num() > 1; }
	/** Shows the parts at this share of the reload and plays what is due; below 0: not reloading. Returns the jolt of this moment */
	float ShowReload(float Load);
	FReloadKey GetReloadHand(float Load) const;
	float ReloadShown = -1.f;
	/** Rings out after the last shot of a burst */
	UPROPERTY(EditAnywhere, Category = "Combat") TObjectPtr<class USoundBase> BurstTail;
	FTimerHandle TailTimer;
	void PlayTail();
	/** The trigger on an empty magazine. Only the player hears it */
	void PlayDryClick();
	UPROPERTY(EditAnywhere, Category = "Combat") TObjectPtr<class USoundBase> DryClick;
	double DryClickedAt = -10.0;
	/** Field of view when aiming over the shoulder, for a gun whose own zoom belongs to its scope; 0 = ZoomedFov there as well */
	UPROPERTY(EditAnywhere, Category = "Zoom") float ShoulderZoomFov = 0.f;
	/** Tube sight with its own reticle: half its opening and how far its back end is ahead of the grip, cm. 0 = none */
	UPROPERTY(EditAnywhere, Category = "First Person") float OpticOpening = 0.f;
	UPROPERTY(EditAnywhere, Category = "First Person") float OpticBack = 0.f;
	UPROPERTY(EditAnywhere, Category = "First Person") FString OpticLabel;

	/** Worked by hand after every shot. The bolt itself moves in the fire animation, see docs/props/make_bolt.py */
	bool HasBolt() const { return WeaponType == EWeaponType::EWT_SniperRifle; }
	/** Seconds since the shot while the bolt is being worked, else -1 */
	float GetBoltAge() const;
	/** Where the knob of the bolt is now (world) */
	FVector GetBoltKnob() const;
	void EjectShell();
	/** The bolt starts back: its sound, and the case right after */
	void PullBolt();
	/** One clip for back and home again, as long as the hand takes for it */
	UPROPERTY(EditAnywhere, Category = "Combat")
	class USoundBase* BoltSound = nullptr;
	UPROPERTY(EditAnywhere, Category = "Combat")
	float BoltVolume = 0.7f;
	float FiredAt = -100.f;
	FTimerHandle ShellTimer;

	// How this gun sits in the right hand with the Lyra poses: offset in the gun's own axes (X left, Y barrel, Z up), in cm
	UPROPERTY(EditAnywhere, Category = "Grip")
		FTransform GripOffset = FTransform::Identity;
	// Moves the left hand from the mesh's LeftHandSocket, in the gun's own axes, in cm
	UPROPERTY(EditAnywhere, Category = "Grip")
		FVector LeftHandOffset = FVector::ZeroVector;
	// Left wrist angle relative to the gun, so the palm stays wrapped whatever the body animation does
	UPROPERTY(EditAnywhere, Category = "Grip")
		FRotator LeftHandRotation = FRotator(-25.f, 132.f, 128.f);
	// Closes the left fingers round the gun (third person): extra bend in degrees at the knuckle (X), the middle joint (Y) and
	// the last one (Z); W comes on top at the knuckle of the index finger. The thumb stays as it is
	UPROPERTY(EditAnywhere, Category = "Grip")
		FVector4 LeftFingerCurl = FVector4(0.f, 0.f, 0.f, 0.f);

	// First-person view, camera axes (X forward, Y right, Z up), cm. Where the grip sits when firing from the hip
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonHipOffset = FVector(30.f, 11.f, -15.f);
	UPROPERTY(EditAnywhere, Category = "First Person")
		FRotator FirstPersonHipRotation = FRotator::ZeroRotator;
	// The point on the gun that goes on the crosshair when aiming, in gun axes (X left, Y barrel, Z up), cm
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonSight = FVector(0.f, 0.f, 14.f);
	UPROPERTY(EditAnywhere, Category = "First Person")
		FRotator FirstPersonAimRotation = FRotator::ZeroRotator;
	// How far in front of the eye that point is
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonAimDistance = 24.f;
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonRecoil = 1.f;
	// How much of the muzzle flash the shooter sees on this gun, on top of the sizes in the first-person rig; fast guns need less
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (ClampMin = "0"))
		float FirstPersonFlash = 1.f;
	// The same while aiming: a bulky gun hides more of it
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (ClampMin = "0"))
		float FirstPersonFlashAiming = 1.f;
	// A variant of a weapon type (the AK is an assault rifle): its own name and picture on the HUD. Empty: the type's
	UPROPERTY(EditAnywhere, Category = "HUD")
		FString HudName;
	UPROPERTY(EditAnywhere, Category = "HUD")
		TObjectPtr<class UTexture2D> HudIcon;
	// The gun carries an optic: show a glowing reticle in it when aiming in first person
	UPROPERTY(EditAnywhere, Category = "First Person")
		bool bOpticReticle = false;
	// Rifles: the shape of the magazine on the HUD, drawn on a picture of its body (scratch tool: mags.py). Lean of its top and how
	// much it bends on the way down (degrees, negative = to the left like the rest of the HUD), from where on it bends, width and length
	UPROPERTY(EditAnywhere, Category = "HUD")
		TObjectPtr<class UTexture2D> HudMagPicture;
	UPROPERTY(EditAnywhere, Category = "HUD")
		float HudMagLean = -9.f;
	UPROPERTY(EditAnywhere, Category = "HUD")
		float HudMagBend = -13.f;
	UPROPERTY(EditAnywhere, Category = "HUD")
		float HudMagStraight = 0.38f;
	UPROPERTY(EditAnywhere, Category = "HUD")
		FVector2D HudMagSize = FVector2D(36., 90.);
	// Aimed through a scope: the gun goes out of sight and the HUD draws the picture in the scope
	UPROPERTY(EditAnywhere, Category = "First Person")
		bool bThroughScope = false;
	// Field of view the gun itself is drawn with while aiming
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonAimFov = 55.f;
	UPROPERTY(EditAnywhere, Category = "First Person")
		TObjectPtr<class USoundBase> ScopeInSound;
	UPROPERTY(EditAnywhere, Category = "First Person")
		TObjectPtr<class USoundBase> ScopeOutSound;
	// Extra bend per joint of the left fingers, degrees
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonFingerCurl = 24.f;
	// And on top of that, joint by joint: knuckle (X), middle joint (Y), last one (Z), and W once more at the knuckle of the index finger
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector4 FirstPersonFingerFit = FVector4(0.f, 0.f, 0.f, 0.f);
	// Where the left thumb points, in gun space (X left, Y barrel, Z up)
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonThumbDirection = FVector(0.15f, 1.f, -0.25f);
	// How far the right thumb sits out to the left, in cm, so it rests on the gun's side instead of inside it
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonThumbOut = 1.f;
	// Size of both thumbs on this gun
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonThumbSize = 0.75f;
	// Moves both hands on the gun, in gun space (X left, Y barrel, Z up), cm
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonHandsOffset = FVector::ZeroVector;
	// First person: turns the left hand further round under the barrel, so the wrist comes in from below in line with the arm
	UPROPERTY(EditAnywhere, Category = "First Person")
		float FirstPersonLeftHandRoll = 40.f;
	// First person: and moves it, in the gun's axes
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonLeftHandOffset = FVector::ZeroVector;
	// First person: the round held in the left hand while loading one by one
	UPROPERTY(EditAnywhere, Category = "First Person")
		TObjectPtr<class UStaticMesh> FirstPersonShell;
	// First person, guns held at the grip with both hands: the left hand's own hold, in the gun's axes (X left, Y barrel, Z up)
	UPROPERTY(EditAnywhere, Category = "First Person")
		bool bFirstPersonTwoHandGrip = false;
	// First person, long guns: the left hand lies under the handguard, fingers up round the far side, thumb along the near one.
	// Uses the three values below; the arm still comes in from the side
	UPROPERTY(EditAnywhere, Category = "First Person")
		bool bFirstPersonHandguardGrip = false;
	// The thumb of that hand; seen from behind it is the part that shows the hold
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (EditCondition = "bFirstPersonHandguardGrip"))
		float FirstPersonLeftThumbSize = 0.85f;
	// Where the left arm comes from, camera axes (X forward, Y right, Z up), cm: the shoulder, and what the elbow points at
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonLeftShoulder = FVector(-2.f, -36.f, -29.f);
	UPROPERTY(EditAnywhere, Category = "First Person")
		FVector FirstPersonLeftElbow = FVector(-10.f, -110.f, -80.f);
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (EditCondition = "bFirstPersonTwoHandGrip"))
		FVector FirstPersonGripWrist = FVector(6.f, -4.f, 3.5f);
	// Where the knuckles point, and which way the thumb side faces
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (EditCondition = "bFirstPersonTwoHandGrip"))
		FVector FirstPersonGripFingers = FVector(-0.3f, 0.95f, -0.25f);
	UPROPERTY(EditAnywhere, Category = "First Person", meta = (EditCondition = "bFirstPersonTwoHandGrip"))
		FVector FirstPersonGripThumbSide = FVector(0.f, 0.25f, 0.95f);
	UPROPERTY(EditAnywhere, Category = "Combat")
		bool bAutomatic = true;
	/** Rifles have a switch: auto, bursts of three, single shots. Whoever holds the gun sets it; the server only checks the pace */
	bool HasFireModes() const { return bAutomatic && WeaponType == EWeaponType::EWT_AssualtRifle; }
	EFireMode FireMode = EFireMode::Auto;
	double FireModeChanged = -100.0;   // for the HUD
	UPROPERTY(EditAnywhere, Category = "Combat")
	class USoundCue* EquipeSound;

	UPROPERTY(EditAnywhere, Category = "Combat")
		class USoundBase* HitMarker;

	bool bDestroyWeapon = false;
	/** Dropped by somebody, not waiting at its place in the map */
	bool IsLeftBehind() const { return WeaponState == EWeaponState::EWS_Dropped && GetOwner() == nullptr; }

	// Map-placed weapons: the server spawns a fresh copy at the original spot this long after it is first picked up
	UPROPERTY(EditAnywhere, Category = "Respawn")
	bool bRespawnAfterPickup = true;
	UPROPERTY(EditAnywhere, Category = "Respawn", meta = (EditCondition = "bRespawnAfterPickup", ClampMin = "0.1"))
	float RespawnDelay = 60.f;

	UPROPERTY(EditAnywhere)
	EFireType FireType;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter")
	bool bUseScatter = false;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Hip Fire")
	bool bHipFireScatter = true;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Hip Fire", meta = (EditCondition = "bHipFireScatter", EditConditionHides))
	float HipFireDistanceToSphere = 80.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Hip Fire", meta = (EditCondition = "bHipFireScatter", EditConditionHides))
	float HipFireSphereRadius = 80.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Aiming")
	bool bAimingScatter = false;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Aiming", meta = (EditCondition = "bAimingScatter", EditConditionHides))
	float AimingDistanceToSphere = 40.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Aiming", meta = (EditCondition = "bAimingScatter", EditConditionHides))
	float AimingSphereRadius = 40.f;

	FVector TraceEndWithScatter(const FVector& HitTarget, bool bIsAiming);

	// ---------------- Spray bloom: one spread cone (degrees) drives both the bullets and the crosshair.
	// Base cone comes from the scatter sphere above (atan(Radius / Distance)); each shot adds bloom that recovers after
	// you stop firing. Negative bloom values = use the default for this weapon type (see GetBloomTuning).
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomPerShotDeg = -1.f;
	// Extra cone on bots' aimed shots, so exact sights for players don't make bots deadlier
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BotAimedSpreadDeg = 0.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomMaxDeg = -1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomRecoveryDegPerSec = -1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomRecoveryDelay = -1.f;
	// Bloom and movement penalties are scaled by this while aiming down sights
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float AimedPenaltyScale = 0.4f;
	// Extra cone at full move speed / in the air (hip fire; scaled by AimedPenaltyScale when aiming)
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float MoveSpreadDeg = 2.5f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float AirSpreadDeg = 6.f;

	// ---------------- Recoil: every shot pushes the player's own view up and to the side; holding the trigger climbs, then
	// sways. Degrees per shot from the hip; negative = the default for this weapon type (see GetRecoilTuning).
	UPROPERTY(EditAnywhere, Category = "Recoil") float RecoilUpDeg = -1.f;
	UPROPERTY(EditAnywhere, Category = "Recoil") float RecoilSideDeg = -1.f;
	// The share of the kick that comes back by itself after the last shot
	UPROPERTY(EditAnywhere, Category = "Recoil") float RecoilReturn = -1.f;
	// Automatic fire climbs for this many shots; after that it mostly sways
	UPROPERTY(EditAnywhere, Category = "Recoil") int32 RecoilClimbShots = 9;
	/** The kick of the shot being fired now (X to the right, Y up, degrees), and the share that comes back */
	FVector2D TakeRecoil(float Now, float& OutReturn);

	float GetBaseSpreadDeg(bool bIsAiming) const;
	float GetBloomDeg(float Now) const;
	void AddShotBloom(float Now);
	void ResetBloom() { Bloom = 0.f; }
	// Trace end inside a cone of HalfAngleDeg around the aim (center-weighted, like the old sphere scatter)
	FVector TraceEndWithSpread(const FVector& HitTarget, float HalfAngleDeg) const;
	static FVector RandomDirInCone(const FVector& Dir, float HalfAngleDeg);
	FVector GetMuzzleLocation() const;
	/** Where the left wrist belongs on the gun (world, no scale) */
	FTransform GetLeftHandGrip(float OffsetAlpha = 1.f) const;
	/** Where a muzzle or ejection effect should spawn: on the first-person gun when that is what the player sees */
	FTransform GetEffectTransform(const FTransform& GunPoint) const;

	// Where shots start. For the local player this is the muzzle pulled up to MaxShotOriginShift toward the
	// camera's aim line (if nothing is in the way), so bullets follow the crosshair instead of clipping cover
	// the crosshair can see past. Everyone else (server copies, other players) uses the muzzle.
	FVector GetShotOrigin() const;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter")
	float MaxShotOriginShift = 45.f;

private:
	struct FBloomTuning { float PerShot; float Max; float Recovery; float Delay; };
	FBloomTuning GetBloomTuning() const;
	float Bloom = 0.f;
	float LastBloomShotTime = -100.f;
	int32 ShotsInRow = 0;
	float LastRecoilShot = -100.f;
	float RecoilPhase = 0.f;
public:

	float CalculateDamageWithFalloff(float Distance, float BaseDamage) const;

protected:

	virtual void BeginPlay() override;
	virtual void OnWeaponStateSet();
	virtual void OnWeaponEquipped();
	virtual void OnWeaponDropped();
	virtual void OnEquippedSecondary();

	UFUNCTION()
	virtual void OnSphereOverlap(
			UPrimitiveComponent* OverlappedComponent,
			AActor* OtherActor,
			UPrimitiveComponent* OtherComp,
			int32 OtherBodyIndex,
			bool bFromSweep,
			const FHitResult& SweepResult
	);
	UFUNCTION()
		void OnSphereEndOverlap(UPrimitiveComponent* OverlappedComponent,
			AActor* OtherActor,
			UPrimitiveComponent* OtherComp,
			int32 OtherBodyIndex);

	UPROPERTY(EditAnywhere, Category = "Weapon Damage")
		float Damage = 20.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage")
		float HeadShotDamage = 40.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage|Falloff")
		bool bUseDamageFalloff = false;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage|Falloff", meta = (EditCondition = "bUseDamageFalloff", EditConditionHides))
		float MinDamageDistance = 500.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage|Falloff", meta = (EditCondition = "bUseDamageFalloff", EditConditionHides))
		float MaxDamageDistance = 5000.f;

	UPROPERTY(EditAnywhere, Category = "Weapon Damage|Falloff", meta = (EditCondition = "bUseDamageFalloff", EditConditionHides, ClampMin = "0.0", ClampMax = "1.0"))
		float MinDamageMultiplier = 0.5f;

	UPROPERTY(Replicated ,EditAnywhere)
		bool bUseServerSideRewind = false;

	UPROPERTY()
		class AShooterCharacter* PlayerCharacter;
	UPROPERTY()
		class AShooterPlayerController* PlayerController;

	UFUNCTION()
	void OnPingTooHigh(bool bPingTooHigh);
private:
	UPROPERTY(EditAnywhere)
		float DestroyWeaponTime = 50.f;
	FTimerHandle DestroyWeaponTimer;

	void DestroyWeapon();

	// BP-configured value of bUseServerSideRewind; high ping can only turn SSR off within this
	bool bWantsServerSideRewind = false;

	// Respawn-at-origin (server only)
	FTransform SpawnTransform;
	bool bPlacedInWorld = false;
	bool bRespawnScheduled = false;
	void ScheduleRespawn();


	UPROPERTY(VisibleAnywhere, Category = "Weapon Properties")
	class USkeletalMeshComponent* WeaponMesh;

	UPROPERTY(VisibleAnywhere, Category = "Weapon Properties")
	class USphereComponent* AreaSphere;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponState,VisibleAnywhere, Category = "Weapon Properties")
	EWeaponState WeaponState;
 	
	UFUNCTION()
	void OnRep_WeaponState();


	UPROPERTY(VisibleAnywhere, Category = "Weapon Properties")
	class UWidgetComponent* PickupWidget;
	UPROPERTY(EditAnywhere, Category = "Weapon Properties")

	class UAnimationAsset* FireAnimation;
	/** One is picked per shot. Empty: the shot sound comes from the fire animation or the weapon's own FireSound. */
	UPROPERTY(EditAnywhere, Category = "Weapon Properties|Sound")
	TArray<TObjectPtr<class USoundBase>> ShotSounds;
	UPROPERTY(EditAnywhere, Category = "Weapon Properties|Sound")
	float ShotVolume = 1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Properties|Sound")
	float ShotPitch = 1.f;
	int32 LastShotSound = INDEX_NONE;
	UPROPERTY(EditAnywhere)
	TSubclassOf<class ABulletShell> BulletShellClass;

	//WeaponCrossHairs
	

	// Zoom FOV while Aiming
	UPROPERTY(EditAnywhere, Category = "Crosshairs")
	float ZoomedFov = 30.f;
	UPROPERTY(EditAnywhere, Category = "Crosshairs")
	float ZoomInterpSpeed = 20.f;

	UPROPERTY(ReplicatedUsing = OnRep_Ammo, EditAnywhere, Category = "Ammo")
	int32 Ammo;
	UFUNCTION()
	void OnRep_Ammo();
	UFUNCTION(Client, Reliable)
	void ClientUpdateAmmo(int32 ServerAmmo);
	UFUNCTION(Client, Reliable)
	void ClientAddAmmo(int32 AmmoToAdd);
	UPROPERTY(EditAnywhere, Category = "Ammo")
	int32 MagCapacity;

	//number of unprocessed server requests
	//incremented in spend round and decremented in Client Update Ammo
	int32 Sequence = 0.f;
	
	void SpendRound();


	UPROPERTY(EditAnywhere)
		EWeaponType WeaponType;

	UPROPERTY(EditAnywhere)
		ETeam Team;

public:
	/*
	Enable or disable Custom Depth
	*/
	void EnableCustomDepth(bool bEnable);
	// Owner-no-see for the gun and every attachment mesh (scope, silencer...) added in the Blueprint
	void SetWeaponOwnerNoSee(bool bNoSee);
	// Attachment meshes added in the Blueprint (everything rendered besides WeaponMesh)
	void GetAttachmentMeshes(TArray<UMeshComponent*>& Out) const;
	void SetWeaponState(EWeaponState State);
	void AddAmmo(int32 AmmoToAdd);
	// Server: send the owning client the authoritative ammo (reconciles a rejected predicted shot)
	void ResyncOwnerAmmo() { ClientUpdateAmmo(Ammo); }
	FORCEINLINE USphereComponent* GetAreaSphere() const { return AreaSphere; }
	FORCEINLINE USkeletalMeshComponent* GetWeaponMesh() const { return WeaponMesh; }
	FORCEINLINE UWidgetComponent* GetPickUpWidget() const { return PickupWidget; }
	FORCEINLINE float GetZoomedFov() { return ZoomedFov; }
	FORCEINLINE float GetZoomInterpSpeed() { return ZoomInterpSpeed; }
	FORCEINLINE bool IsEmpty() { return Ammo <= 0; }
	FORCEINLINE bool IsFull() { return Ammo == MagCapacity; }
	FORCEINLINE EWeaponType GetWeaponType() const { return WeaponType; }
	FORCEINLINE EWeaponType GetWeaponTypeConst() const { return WeaponType; }
	FORCEINLINE int32 GetAmmo() { return Ammo; }
	FORCEINLINE int32 GetMagCapacity() { return MagCapacity; }
	FORCEINLINE float GetDamage() { return Damage; }
	/** Distance at which a hit has lost all it can lose; 0 = never loses anything */
	FORCEINLINE float GetFalloffEnd() const { return bUseDamageFalloff ? MaxDamageDistance : 0.f; }
	FORCEINLINE float GetHeadShotDamage() { return HeadShotDamage; }
	FORCEINLINE ETeam GetTeam() { return Team; }
	FORCEINLINE bool UsesServerSideRewind() const { return bUseServerSideRewind; }


};
