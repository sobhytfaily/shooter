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

	void ShowPickUpWidget(bool BShowWidget);
	virtual void Fire(const FVector& HitTarget);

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
	UPROPERTY(EditAnywhere, Category = "Combat")
		bool bAutomatic = true;
	UPROPERTY(EditAnywhere, Category = "Combat")
	class USoundCue* EquipeSound;

	UPROPERTY(EditAnywhere, Category = "Combat")
		class USoundBase* HitMarker;

	bool bDestroyWeapon = false;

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
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomMaxDeg = -1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomRecoveryDegPerSec = -1.f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float BloomRecoveryDelay = -1.f;
	// Bloom and movement penalties are scaled by this while aiming down sights
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float AimedPenaltyScale = 0.4f;
	// Extra cone at full move speed / in the air (hip fire; scaled by AimedPenaltyScale when aiming)
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float MoveSpreadDeg = 2.5f;
	UPROPERTY(EditAnywhere, Category = "Weapon Scatter|Bloom") float AirSpreadDeg = 6.f;

	float GetBaseSpreadDeg(bool bIsAiming) const;
	float GetBloomDeg(float Now) const;
	void AddShotBloom(float Now);
	void ResetBloom() { Bloom = 0.f; }
	// Trace end inside a cone of HalfAngleDeg around the aim (center-weighted, like the old sphere scatter)
	FVector TraceEndWithSpread(const FVector& HitTarget, float HalfAngleDeg) const;
	static FVector RandomDirInCone(const FVector& Dir, float HalfAngleDeg);
	FVector GetMuzzleLocation() const;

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
	FORCEINLINE EWeaponType GetWeaponType() { return WeaponType; }
	FORCEINLINE int32 GetAmmo() { return Ammo; }
	FORCEINLINE int32 GetMagCapacity() { return MagCapacity; }
	FORCEINLINE float GetDamage() { return Damage; }
	FORCEINLINE float GetHeadShotDamage() { return HeadShotDamage; }
	FORCEINLINE ETeam GetTeam() { return Team; }
	FORCEINLINE bool UsesServerSideRewind() const { return bUseServerSideRewind; }


};
