// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LagCompensationComponent.generated.h"

USTRUCT(BlueprintType)
struct FBoxInformation
{
	GENERATED_BODY()

	UPROPERTY()
		FVector Location = FVector::ZeroVector;

	UPROPERTY()
		FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY()
		FVector BoxExtent = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct FFramePackage
{
	GENERATED_BODY()

	UPROPERTY()
		float Time = 0.f;

	UPROPERTY()
		TMap<FName, FBoxInformation> HitBoxInfo;

	UPROPERTY()
		AShooterCharacter* Character = nullptr;

	// The round hull, which stops bullets: its middle, how thick it is and half its height
	UPROPERTY()
		FVector Middle = FVector::ZeroVector;

	// The same height, but where the body is seen: that is what a knife is aimed at
	UPROPERTY()
		FVector Seen = FVector::ZeroVector;

	UPROPERTY()
		FVector2D Hull = FVector2D::ZeroVector;
};

// One credit per accepted SSR projectile ServerFire; remembers what the server actually fired (NET-009)
struct FProjectileCredit
{
	double Time = 0.0;
	FVector TraceStart = FVector::ZeroVector;
	FVector InitialVelocity = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;   // the point the shooter sent with the shot
	TWeakObjectPtr<class AWeapon> Weapon;
};


USTRUCT(BlueprintType)
struct FServerSideRewindResult
{
	GENERATED_BODY()

	UPROPERTY()
		bool bHitConfirmed = false;

	UPROPERTY()
		bool bHeadShot = false;

	UPROPERTY()
		float HitDistance = 0.f;
};

USTRUCT(BlueprintType)
struct FShotgunServerSideRewindResult
{
	GENERATED_BODY()

	UPROPERTY()
		TMap<AShooterCharacter*, uint32> HeadShots;
	UPROPERTY()
		TMap<AShooterCharacter*, uint32> BodyShots;
	// Sum of confirmed impact distances (TraceStart to ImpactPoint) of all pellets that hit each character
	UPROPERTY()
		TMap<AShooterCharacter*, float> HitDistanceSums;

};





UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SHOOTER_API ULagCompensationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULagCompensationComponent();
	friend class AShooterCharacter;
	friend class UKnifeComponent;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void SaveFramePackage();
	void ShowFramePackage(const FFramePackage& Package, const FColor& Color);

	//HitScan
	FServerSideRewindResult ServerSideRewind(
		class AShooterCharacter* HitCharacter,
		const FVector_NetQuantize& TraceStart,
		const FVector_NetQuantize& HitLocation,
		float HitTime,
		bool bHeadShotClaim = false
	);
	UFUNCTION(Server, Reliable)

	void ServerScoreRequest(
		AShooterCharacter* HitCharacter,
		const FVector_NetQuantize& TraceStart,
		const FVector_NetQuantize& HitLocation,
		float HitTime,
		bool bHeadShotClaim
	);

	//Projectiles
	

		FServerSideRewindResult ProjectileServerSideRewind(
			AShooterCharacter* HitCharacter,
			const FVector_NetQuantize& TraceStart,
			const FVector_NetQuantize100& InitialVelocity,
			float HitTime,
			bool bHeadShotClaim
			);

	// bHeadShotClaim: the shooter saw it hit the head. The head's box is a good deal wider than a head: alone it made heads of shoulders and chests
	UFUNCTION(Server, Reliable)
	void ProjectileServerScoreRequest(
		AShooterCharacter* HitCharacter,
		const FVector_NetQuantize& TraceStart,
		const FVector_NetQuantize100& IntialVelocity,
		float HitTime,
		bool bHeadShotClaim
	);

	//Shotgun

	// HeadPellets: a bit for each pellet the shooter saw hit a head
	UFUNCTION(Server, Reliable)
		void ShotgunServerScoreRequest(
		const TArray<AShooterCharacter*>& HitCharacters,
		const FVector_NetQuantize& TraceStart,
		const TArray<FVector_NetQuantize>& HitLocations,
		float HitTime,
		uint32 HeadPellets
		);

	// Server-side values of the shot that granted the credit (TraceStart / InitialVelocity / weapon / aim point)
	void GrantProjectileCredit(const FVector& InTraceStart, const FVector& InInitialVelocity, class AWeapon* InWeapon, const FVector& InTarget);
	// Called for every accepted ServerFire/ServerShotgunFire: pairs real shots with hitscan/shotgun score requests
	void NoteServerShot();
	/** A knife's hit as the attacker saw it: could they reach that body from there at that moment, with nothing in between? EyeSpare: how far their
	 *  eye may be from where the server has it */
	static FVector SeenMiddle(const AShooterCharacter& Who);
	bool ConfirmKnife(AShooterCharacter* HitCharacter, const FVector& Eye, float Reach, float HitTime, float EyeSpare);
	FShotgunServerSideRewindResult ShotgunServerSideRewind(
		const TArray<AShooterCharacter*>& HitCharacters,
		const FVector_NetQuantize& TraceStart,
		const TArray<FVector_NetQuantize>& HitLocations,
		float HitTime,
		uint32 HeadPellets
	);
protected:
	virtual void BeginPlay() override;
	void SaveFramePackage(FFramePackage& Package);
	FFramePackage InterpBetweenFrames(const FFramePackage& OlderFrame, const FFramePackage& YoungerFrame, float HitTime);
	void MoveBoxes(AShooterCharacter* HitCharacter, const FFramePackage& Package);
	void ResetHitBoxes(AShooterCharacter* HitCharacter, const FFramePackage& Package);
	void EnableCharacterMeshCollision(AShooterCharacter* HitCharacter, ECollisionEnabled::Type CollisionEnabled);
	void CacheBoxPosition(AShooterCharacter* HitCharacter, FFramePackage& OutFramePackage);

	FFramePackage GetFrameToCheck(
		AShooterCharacter* HitCharacter,
		float HitTime
		);
	//HitScan

	FServerSideRewindResult ConfirmHit(
		const FFramePackage& Package,
		AShooterCharacter* HitCharacter,
		const FVector_NetQuantize& TraceStart,
		const FVector_NetQuantize& HitLocation,
		bool bHeadShotClaim = false);

	// A body hit the shooter saw as a headshot still counts as one if it landed this close to the head box
	// (rewound pose). Covers small pose differences between the shooter's screen and the server.
	UPROPERTY(EditAnywhere, Category = "Lag Compensation")
		float HeadShotClaimTolerance = 14.f;

	//Projectle
	
	FServerSideRewindResult ProjectileConfirmHit(
		const FFramePackage& Package,
		AShooterCharacter* HitCharacter,
		const FVector_NetQuantize& TraceStart,
		const FVector_NetQuantize100& IntialVelocity,
		float HitTime,
		bool bHeadShotClaim
	);

	//Shogun Rewinding

	FShotgunServerSideRewindResult ShotgunConfirmHit(
		const TArray<FFramePackage>& FramePackages,
		const FVector_NetQuantize& TraceStart,
		const TArray<FVector_NetQuantize>& HitLocations,
		uint32 HeadPellets
	);
private:

	UPROPERTY()
		AShooterCharacter* Character;

	UPROPERTY()
		class AShooterPlayerController* Controller;

	TDoubleLinkedList<FFramePackage> FrameHistory;

	UPROPERTY(EditAnywhere)
	float MaxRecordTime = 4.f;

	// --- Server-side score request validation (NET-002) ---
	// Max seconds a claimed HitTime may be ahead of server time
	UPROPERTY(EditAnywhere, Category = "Validation")
	float MaxHitTimeFuture = 0.2f;
	// Max distance (uu) between claimed TraceStart and the shooter's current location (hitscan / shotgun)
	UPROPERTY(EditAnywhere, Category = "Validation")
	float MaxTraceStartDistance = 400.f;
	// Same for projectiles; larger because the shooter keeps moving while the projectile flies
	UPROPERTY(EditAnywhere, Category = "Validation")
	float MaxProjectileTraceStartDistance = 2500.f;
	// Each accepted request costs weapon FireDelay * this scale of rate "debt" (debt drains in real time)
	UPROPERTY(EditAnywhere, Category = "Validation")
	float MinRequestIntervalScale = 0.9f;
	// Extra debt (seconds) allowed so requests bunched by jitter are not rejected
	UPROPERTY(EditAnywhere, Category = "Validation")
	float RequestJitterTolerance = 0.5f;
	// Max entries accepted in shotgun HitCharacters / HitLocations
	UPROPERTY(EditAnywhere, Category = "Validation")
	int32 MaxShotgunScoreEntries = 32;

	bool IsValidHitCharacter(const AShooterCharacter* HitCharacter) const;
	// Validates HitTime / TraceStart / rate and records the request if accepted
	bool ValidateScoreRequest(const FVector& TraceStart, float HitTime, float MaxStartDistance, bool bProjectile, bool bShotgun);
	/** The last accepted shot of a gun that goes through bodies: its further victims come with the same start, time and line, and cost no second shot */
	struct FThroughShot { FVector Start = FVector::ZeroVector, Way = FVector::ZeroVector; float Time = -1.f; TArray<TWeakObjectPtr<const AShooterCharacter>> Hit; };
	FThroughShot LastThrough;
	bool IsSameShot(const AShooterCharacter* HitCharacter, const FVector& Start, const FVector& At, float HitTime) const;
	// Finds and spends the credit matching the claimed TraceStart / velocity; false if none matches
	bool ConsumeProjectileCredit(const FVector& ClaimedTraceStart, const FVector& ClaimedVelocity, FProjectileCredit& OutCredit);
	// True if world geometry (not pawns) blocks the straight line from Start to ImpactPoint
	bool IsOccludedByWorld(const FVector& Start, const FVector& ImpactPoint, AShooterCharacter* HitCharacter) const;
	// True if a straight shot goes through the round hull (capsule) of the rewound body; OutAt is where
	bool PassesThroughHull(const FFramePackage& Package, const AShooterCharacter* HitCharacter, const FVector& Start, const FVector& Way, FVector& OutAt) const;
	// One credit per accepted projectile-weapon ServerFire; spent by ProjectileServerScoreRequest
	TArray<FProjectileCredit> ProjectileCredits;
	// Hitscan/shotgun request timestamps not yet matched by a real ServerFire (oldest first)
	TArray<double> UnmatchedRequestTimes;
	// Unmatched requests older than this (seconds) expire (BUG-034)
	UPROPERTY(EditAnywhere, Category = "Validation")
	float UnmatchedRequestLifetime = 1.f;
	// Seconds added to the shooter's measured RTT when bounding how old a HitTime may be (NET-009)
	UPROPERTY(EditAnywhere, Category = "Validation")
	float HitTimePingMargin = 0.35f;
	// Max distance (uu) between a projectile score request's TraceStart and the stored server-side shot
	UPROPERTY(EditAnywhere, Category = "Validation")
	float ProjectileCreditStartTolerance = 450.f;
	// Max |claimed speed - stored speed| as a fraction of the stored speed
	UPROPERTY(EditAnywhere, Category = "Validation")
	float ProjectileCreditVelocityTolerance = 0.1f;
	// The claimed line has to go through the aim point sent with the shot: this many uu off it, and this much more per uu of range
	UPROPERTY(EditAnywhere, Category = "Validation")
	float ProjectileCreditAimTolerance = 10.f;
	UPROPERTY(EditAnywhere, Category = "Validation")
	float ProjectileCreditAimSlope = 0.003f;
	// A shot this close (uu) beside the rewound body still counts: its pose is never quite the one on the shooter's screen
	UPROPERTY(EditAnywhere, Category = "Lag Compensation")
	float NearHitTolerance = 16.f;
	// A runner who turns round is drawn a little too far for the shooter, who hears of the turn a trip later: this many seconds of their pace on top
	UPROPERTY(EditAnywhere, Category = "Lag Compensation")
	float NearHitSeconds = 0.05f;
	float NearHitSlack(const AShooterCharacter* Who, float Time) const;

	// Extra distance (on top of the weapon's MaxShotOriginShift) a client's bullet start may differ from the
	// server's muzzle and still be rewound along the client's own path (animation / net quantization differences)
	UPROPERTY(EditAnywhere, Category = "Lag Compensation")
	float ClaimedOriginSlack = 150.f;
	// Occlusion trace stops this many uu short of the impact point so the hit box surface is not counted
	UPROPERTY(EditAnywhere, Category = "Validation")
	float OcclusionEndTolerance = 15.f;
	// Extra requests (in shots) allowed in a burst before the rate limit rejects
	UPROPERTY(EditAnywhere, Category = "Validation")
	float BurstShots = 2.f;
	UPROPERTY(EditAnywhere, Category = "Validation")
	int32 MaxProjectileCredits = 16;

public:


};