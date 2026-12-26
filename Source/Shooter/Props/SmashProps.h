// Small things fall over, fragile things break into pieces.
// The maps stay as they are: when a match starts this finds every placed prop whose mesh is in DA_SmashProps.
// The server decides what fell or broke and tells everybody; the flying pieces are each machine's own.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Info.h"
#include "SmashProps.generated.h"

class AStaticMeshActor;
class UStaticMesh;
class UStaticMeshComponent;
class USoundBase;

/** One sort of prop */
USTRUCT(BlueprintType)
struct FSmashKind
{
	GENERATED_BODY()

	/** The mesh as it stands in the maps */
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Mesh;
	/** The same mesh with a simple shape, so physics can move it. Empty = it never falls over */
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Loose;
	/** What it breaks into. Empty = it only falls over */
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<UStaticMesh>> Pieces;
	/** Shots until it breaks */
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1")) int32 Hits = 1;
	/** How far a shot throws it: 1 is a cardboard box */
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0.1", ClampMax = "3")) float Light = 1.f;
	/** Walking into it knocks it over */
	UPROPERTY(EditAnywhere) bool bKick = true;
	/** Played when it breaks */
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> BreakSound;
	/** Played when it is knocked over */
	UPROPERTY(EditAnywhere) TObjectPtr<USoundBase> KnockSound;
};

/** The list, and how strong it all is: /Game/BluePrints/Props/DA_SmashProps */
UCLASS(BlueprintType)
class SHOOTER_API USmashSet : public UDataAsset
{
	GENERATED_BODY()
public:
	/** Everything flies harder or softer */
	UPROPERTY(EditAnywhere, meta = (ClampMin = "0", ClampMax = "4")) float Strength = 1.f;
	/** How long pieces lie around */
	UPROPERTY(EditAnywhere, meta = (ClampMin = "1")) float PieceSeconds = 14.f;
	/** The oldest go first when there are more */
	UPROPERTY(EditAnywhere, meta = (ClampMin = "10")) int32 MaxPieces = 160;
	UPROPERTY(EditAnywhere) bool bWalkingKnocksOver = true;
	UPROPERTY(EditAnywhere, meta = (TitleProperty = "Mesh")) TArray<FSmashKind> Kinds;
};

UENUM()
enum class ESmash : uint8 { Whole, Loose, Broken };

/** What happened to one prop, as the server tells it */
USTRUCT()
struct FSmashEntry
{
	GENERATED_BODY()
	/** Place in the sorted list of props, the same on every machine */
	UPROPERTY() uint16 Prop = 0;
	UPROPERTY() ESmash State = ESmash::Whole;
	UPROPERTY() uint8 Power10 = 10;
	UPROPERTY() FVector_NetQuantizeNormal Dir = FVector::ForwardVector;
	/** Where it was hit, from its middle */
	UPROPERTY() FVector_NetQuantize Off = FVector::ZeroVector;
};

UCLASS(NotPlaceable)
class SHOOTER_API ASmashProps : public AInfo
{
	GENERATED_BODY()
public:
	ASmashProps();
	static ASmashProps* Get(const UObject* Context);

	/** A bullet flew from From to To (where it stopped). Only the server's word counts; the shooter's own screen does not wait for it */
	static void Shot(const APawn* Shooter, const FVector& From, const FVector& To, float Power);
	/** An explosion. Call it on every machine. Nearest, Furthest: only those between, for a wave that takes its time */
	static void Blast(const UObject* Context, const FVector& Origin, float Radius, float Nearest = 0.f, float Furthest = UE_BIG_NUMBER);
	/** Server: everything stands again (a new round) */
	void PutBack();
	/** For the tests: how many whole, loose, broken, and pieces flying */
	FString Count() const;
	/** For the tests: where the Nth whole prop of this mesh stands */
	bool Find(const FString& Mesh, int32 Nth, FVector& Where) const;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	struct FProp
	{
		TWeakObjectPtr<AStaticMeshActor> Actor;
		int32 Kind = 0;
		FTransform Place;
		FBox Local;        // the mesh's own box
		FBox World;
		ESmash State = ESmash::Whole;
		int32 Hits = 0;
		int32 Entry = INDEX_NONE;
		float LastKick = -10.f;
		float Guessed = -10.f;   // the shooter's screen did it before the server said so
		bool bHeld = false;      // something that cannot fall stands on it
		TWeakObjectPtr<UStaticMeshComponent> Body;
		TArray<TWeakObjectPtr<AStaticMeshActor>> Riders;   // the plant in the vase, the papers on the box
	};
	struct FPiece
	{
		TWeakObjectPtr<UStaticMeshComponent> Body;
		float Age = 0.f;
		float Shrink = -1.f;
		FVector Middle = FVector::ZeroVector;
		FVector Scale = FVector::OneVector;
	};
	struct FJob { int32 Prop; ESmash State; FVector Dir; FVector Off; float Power; };

	void Build();
	const FSmashKind& KindOf(const FProp& Prop) const { return Set->Kinds[Prop.Kind]; }
	bool Crosses(const FProp& Prop, const FVector& From, const FVector& To, FVector& At) const;
	FVector MiddleOf(const FProp& Prop) const;
	/** A hit on the server or on the shooter's own screen: what becomes of it */
	void React(int32 Index, const FVector& Dir, const FVector& Off, float Power, bool bBreaks, bool bTell = true);
	void SetEntry(int32 Index, ESmash State, const FVector& Dir, const FVector& Off, float Power);
	/** What stood on it comes down too */
	void DropAbove(int32 Index);
	/** Shows it on this machine; a few each frame */
	void Show(int32 Index, ESmash State, const FVector& Dir, const FVector& Off, float Power, bool bQuiet = false);
	void Loosen(FProp& Prop, const FVector& Dir, const FVector& Off, float Power, int32 Seed, bool bQuiet);
	void Break(FProp& Prop, const FVector& Dir, const FVector& Off, float Power, int32 Seed);
	void Push(FProp& Prop, const FVector& Dir, const FVector& Off, float Power, float Wait);
	void StandUp(FProp& Prop);
	/** What stands in it or lies on it comes along */
	void DropRiders(FProp& Prop, const FVector& Speed, bool bQuiet);
	void Walk();
	void Match(bool bQuiet);
	UStaticMeshComponent* MakeBody(UStaticMesh* Mesh, const FTransform& At, const UStaticMeshComponent* Like);
	void AgePieces(float DeltaTime);

	UFUNCTION() void OnRep_Entries();
	UFUNCTION(NetMulticast, Unreliable) void MulticastPush(uint16 Index, FVector_NetQuantizeNormal Dir, FVector_NetQuantize Off, uint8 Power10);

	UPROPERTY(ReplicatedUsing = OnRep_Entries) TArray<FSmashEntry> Entries;
	UPROPERTY() TObjectPtr<USmashSet> Set;
	TArray<FProp> Props;
	TArray<FPiece> Flying;
	TArray<FJob> Waiting;
	bool bBuilt = false;
	int32 Budget = 0;
	float WalkWait = 0.f;
	float MatchWait = 0.f;
};
