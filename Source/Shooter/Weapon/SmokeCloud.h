#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SmokeCloud.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;
class UTexture2D;

/**
 * The cloud of a smoke grenade. A fixed amount of gas spreads cell by cell through the real geometry: it fills rooms, goes round corners
 * and out of doors, never through walls. Every machine works it out for itself from the replicated origin. Shots and blasts leave it alone.
 * What is drawn and what bots, aim assist and crosshair can see through come from the same cells.
 *
 * Drawn in two layers (docs/weapons/make_smoke.py): the soft smoke itself, a haze close to the eye and a wall further on, and a solid core
 * well inside it. Nobody sees the core; it is there for the depth: it covers flashes, tracers, beams and outlines, which are painted after
 * the smoke and would shine through it.
 */
UCLASS()
class SHOOTER_API ASmokeCloud : public AActor
{
	GENERATED_BODY()

public:
	ASmokeCloud();

	/** The server leaves a cloud where the grenade lies */
	static void Deploy(UWorld* World, const FVector& At, APawn* Thrower);
	/** Share of light that gets from one point to the other: 1 = nothing in the way */
	static float ClearView(const UWorld* World, const FVector& From, const FVector& To);
	/** Too thick to make out a person behind it */
	static bool Hides(const UWorld* World, const FVector& From, const FVector& To) { return ClearView(World, From, To) < 0.07f; }
	/** Bots need a good deal more than a shadow in the smoke, or it looks as if they shot through it */
	static constexpr float BotsNeed = 0.25f;
	static bool IsAnyIn(const UWorld* World);

	virtual void Tick(float DeltaTime) override;

	static constexpr float Cell = 40.f;
	static constexpr int32 SizeXY = 34;
	static constexpr int32 SizeZ = 28;            // as in make_smoke.py
	static constexpr int32 Below = 14;            // of them under the place it pops: from a roof or a crate it pours down to the ground
	static constexpr float GrowSeconds = 1.1f;
	static constexpr float StandSeconds = 12.f;   // from the pop until it starts to thin out
	static constexpr float FadeSeconds = 3.5f;    // see-through after about half of it

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	static int32 Index(int32 X, int32 Y, int32 Z) { return X + SizeXY * (Y + SizeXY * Z); }
	FVector CellAt(int32 I) const;
	float LampsAt(const FVector& Where, int32& Traces) const;
	float Age() const;
	void Spread(int32 TraceBudget);
	void FindNooks();
	void UpdateField();
	float FieldAt(const FVector& Where) const;
	/** How much of the full thickness is left: it thins out evenly at the end */
	float Left() const;
	void FitBox();
	void BuildCore();
	void FindLight();
	void Paint();
	void Show();
	void SortFrom(const FVector& Eye, float InFront);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Box;
	/** One solid block for each cell deep inside */
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Core;
	/** The look before 2026-12-22, only if the new ones are missing */
	UPROPERTY() TObjectPtr<UMaterialInterface> Look;
	UPROPERTY() TObjectPtr<UMaterialInterface> WallLook;
	UPROPERTY() TObjectPtr<UMaterialInterface> CoreLook;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Copy;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CoreCopy;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> Cells;

	/** Server clock at the pop, so late joiners see it at the right age */
	UPROPERTY(Replicated) float Popped = 0.f;
	double PoppedHere = UE_BIG_NUMBER;   // the same by this machine's own clock
	/** Where it popped. Not the actor's place: that one moves to the middle of the drawn box */
	UPROPERTY(Replicated) FVector_NetQuantize Origin = FVector::ZeroVector;

	FVector Corner = FVector::ZeroVector;
	TArray<float> Way;        // length of the shortest way the gas took to a cell, < 0 = not reached
	TArray<float> Steep;      // how much faster the way grows there than the distance
	TArray<int32> From;       // the cell it came from (a corner further back when that one sees it)
	TArray<uint8> Done;
	TArray<uint8> Wall;       // 1 = solid next to the gas, 2 = in a corner (see FNook)
	TArray<uint8> Rough;      // how far the lumps may push the edge out here: not through walls
	TArray<int32> Nearest;    // the reached cell a cell outside gets its light from
	TArray<uint8> Shut;       // which of the six ways out of a cell are walled up
	/** Between a cell and its neighbour stands a wall, this share of the way along */
	struct FWallHit { int32 Cell, Beside, Side; float Share; };
	TArray<FWallHit> Walls;
	/** A solid cell in the corner between two or three walls */
	struct FNook { int32 Cell, Walls[3]; };
	TArray<FNook> Nooks;
	/** How deep in the gas each cell lies: 1 = a full rim or more, 0 = the edge, below 0 = outside. Solid cells carry it on past the wall, so the smoke touches it */
	TArray<float> Field;
	TArray<uint8> Sun, Sky;
	TArray<float> Lit;        // light of the lamps around
	int32 LowZ = 0, HighZ = 0;   // layers with gas in them
	TArray<int32> Order;
	TArray<TPair<float, int32>> Front;
	float Edge = 0.f;         // how far the gas has got
	FVector ToSun = FVector::UpVector;
	FLinearColor SunColor = FLinearColor::White;
	struct FLamp { FVector At, Way; FLinearColor Color; float Power, Reach, Exponent, Inner, Outer; bool bSquare; };
	TArray<FLamp> Lamps;
	FLinearColor LampColor = FLinearColor::White;
	float LampTop = 1.f;
	FLinearColor Mean = FLinearColor::Black;   // sun, sky and lamps in it on average, for the core
	float PaintedAt = -1.f;
	float PaintedEdge = 0.f;
	FVector SortedFrom = FVector::ZeroVector;   // eye and edge at the last SortFrom
	float SortedEdge = -1000.f;
	bool bSpread = false;
	bool bPacked = false;     // shut in: more gas than room, so it presses into every corner
	bool bAtRim = false;      // it got to the end of the grid
	bool bStale = true;       // new cells since the last UpdateField
	bool bUnpainted = true;
};
