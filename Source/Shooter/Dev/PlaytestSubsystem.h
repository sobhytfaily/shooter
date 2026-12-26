// Scripted playtests: presses real keys and takes pictures, so a fix can be checked on a host and on a client. Never in Shipping.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PlaytestSubsystem.generated.h"

/**
 * Runs the steps of a text file given with -Playtest=<file> in the first local player's world. One step per line:
 *   <seconds> <command> [arguments]     (# starts a comment; the clock starts with the player's first pawn)
 * Commands: press K, release K, tap K, look pitch yaw, turn degrees, tp x y z, face (nearest other player), shot name,
 *   cam forward right up | cam off (look at the player from outside), give BP_Name, con <console command>, log text,
 *   track seconds (one state line per frame), quit
 *   Replays: replay prefix (or con demorec name) while playing, evlive (logs the match on the replay clock); then demoplay name and goto seconds,
 *   where "me" is whoever is not a bot
 */
UCLASS()
class SHOOTER_API UPlaytestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	FVector LastSmash = FVector::ZeroVector;
	struct FStep { float Time = 0.f; FString Command; FString Args; };
	void Run(const FStep& Step, class APlayerController* PC, class AShooterCharacter* Me);
	void LogState(const TCHAR* Label, APlayerController* PC, AShooterCharacter* Me) const;

	TArray<FStep> Steps;
	int32 Next = 0;
	float Clock = -1.f;
	TMap<FKey, float> Sticks;              // stick KEY value: held until set to 0
	TWeakObjectPtr<class AShooterCharacter> Dummy;   // dummy x y z [walk]: one bot without a mind
	float DummyWalk = 0.f;
	// squad: a team stands in rows and runs straight ahead together, for trailers
	struct FSquadMan { TWeakObjectPtr<class AShooterCharacter> Who; FVector Slot = FVector::ZeroVector; float Wait = 0.f; };
	TArray<FSquadMan> Squad;
	FVector SquadWay = FVector::ForwardVector;
	float SquadFrom = -1.f;
	void RunSquad();
	void SetSquad(const TArray<FString>& A);
	bool bWatchGuns = false;   // gunwatch: is a rifle ever turned through the body of the one who holds it
	struct FGunWatch { int32 Frames = 0, Through = 0; float Worst = 0.f, Since = -1.f, Longest = 0.f; };
	TMap<TWeakObjectPtr<class AShooterCharacter>, FGunWatch> GunsWatched;
	FString RackOf;                        // rackpick
	FVector RackAt = FVector::ZeroVector;
	bool bWaitOther = false;               // waitother: the clock stands until somebody has joined and holds a gun
	struct FBodyWatch { float Since = -1.f, Fastest = 0.f, Longest = 0.f; FVector From = FVector::ZeroVector; bool bTold = false; };
	TMap<TWeakObjectPtr<class AShooterCharacter>, FBodyWatch> Watched;
	bool bWatchBodies = false;
	int32 BodiesDead = 0, BodiesLying = 0;
	float AimUntil = -1.f;
	float FaceUntil = -1.f;
	float Thumb = 0.f;                     // thumb gain: a late and unsteady player follows the dummy with the right stick
	TArray<FVector2D> Seen;
	FName LockBone = TEXT("spine_03");
	float LockUntil = -1.f;                // lock secs: the aim stays on the dummy's chest
	float TrackUntil = -1.f, StepsUntil = -1.f;
	float WallUntil = -1.f;                // wall secs: how far the eye and the body are from the wall of gowall
	FVector WallOut = FVector::ZeroVector;
	float LegsUntil = -1.f;                // legs secs: how every player moves, as this machine sees it
	bool bSync = false;                    // sync: the script waits until the host puts this player somewhere else (tpother)
	FVector SyncFrom = FVector::ZeroVector;
	FString Tag;
	FVector CamOffset = FVector::ZeroVector;
	FVector CamLook = FVector::ZeroVector;     // cam x y z [lx ly lz]: what it looks at, also from the player
	TWeakObjectPtr<AActor> Cam;

	// For trailers: pictures of every frame, flying cameras and a player who fights by itself
	void Film(APlayerController* PC, class AShooterCharacter* Me);
	float DeltaHunt(APlayerController* PC, AShooterCharacter* Me);
	FString RecName;
	int32 RecFrame = 0;
	int32 RecLeft = 0;
	bool bRecUI = false;
	bool bHideTags = false;
	bool bGod = false;
	TArray<FVector> FlyAt;
	TArray<FRotator> FlyLook;
	FVector2D FlyFov = FVector2D(70.f, 70.f);
	float FlySecs = 0.f;
	float FlyAge = 0.f;
	TWeakObjectPtr<AActor> FlyCam;
	TWeakObjectPtr<AShooterCharacter> Chased;
	FVector ChaseOffset = FVector::ZeroVector;
	FVector ChaseLook = FVector::ZeroVector;
	float ChaseYaw = 0.f;
	float HuntLeft = 0.f;
	float HuntSpeed = 9.f;
	float HuntReach = 4500.f;
	FVector HuntGoal = FVector::ZeroVector;
	TArray<FVector> HuntPath;
	float HuntPathAge = 9.f;
	TWeakObjectPtr<AShooterCharacter> Prey;
	float PreyAge = 0.f;
	float HuntStuck = 0.f;
	TWeakObjectPtr<AActor> FillLight;
	int32 SwarmCount = 0;
	float SwarmReach = 2200.f;
	float SwarmAge = 0.f;
	bool bTrigger = false;
	FVector2D HuntTurn = FVector2D::ZeroVector;
	// Where it walks, eased so it never jerks round
	FVector HuntWalk = FVector::ZeroVector;
	float LostAge = 0.f;
	// orbit: circles whoever it follows; watch: stands still and turns after them
	bool bOrbit = false;
	bool bWatch = false;
	float OrbitRadius = 300.f;
	float OrbitHeight = 80.f;
	float OrbitYaw = 0.f;
	float OrbitSpeed = 20.f;
	float OrbitLookZ = 40.f;
	FVector OrbitCenter = FVector::ZeroVector;
	bool bOrbitFresh = true;
	float OrbitReach = 1.f;
	FVector WatchAt = FVector::ZeroVector;
	FRotator WatchRot = FRotator::ZeroRotator;
	// ev on: while recording, logs shots, hits, kills, throws and blasts with their distance, for the trailer's sound
	bool bRecEvents = false;
	TMap<TWeakObjectPtr<class AShooterCharacter>, TPair<TWeakObjectPtr<class AWeapon>, int32>> EvAmmo;
	TMap<TWeakObjectPtr<class AShooterCharacter>, float> EvHealth;
	TSet<TWeakObjectPtr<class AShooterCharacter>> EvDead;
	/** airscan: how long each one has been high above the floor, and when it was last written */
	TMap<TWeakObjectPtr<class AShooterCharacter>, FVector2f> AirTime;
	bool bAirScan = false;
	TMap<TWeakObjectPtr<AActor>, FVector> EvShells;
	bool bEvReload = false;
	int32 EvBomb = -1;
	void LogEvents(APlayerController* PC, AShooterCharacter* Me);

	// Replays: a match is recorded as it is played and filmed again later from any camera
	class AShooterCharacter* ReplayHero() const;
	bool bEvLive = false;
	bool bChaseMe = false;
	float EvScore = -1.f;
};
