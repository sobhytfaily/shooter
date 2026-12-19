#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SmokeCloud.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;
class UTexture2D;

/**
 * The cloud of a smoke grenade. A fixed amount of gas spreads cell by cell through the real geometry: it fills rooms, goes round corners
 * and out of doors, never through walls. Every machine works it out for itself from the replicated origin; shots and blasts open it for a moment.
 * What is drawn and what bots, aim assist and crosshair can see through come from the same cells.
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
	/** A shot leaves a tunnel that closes again */
	static void Pierce(const UWorld* World, const FVector& From, const FVector& To, float Radius = 24.f);
	/** An explosion blows it open for longer, and lights it up */
	static void Blast(const UWorld* World, const FVector& At, float Radius);

	virtual void Tick(float DeltaTime) override;

	static constexpr float Cell = 40.f;
	static constexpr int32 SizeXY = 34;
	static constexpr int32 SizeZ = 18;
	static constexpr float GrowSeconds = 1.6f;
	static constexpr float StandSeconds = 12.f;   // from the pop until it starts to thin out
	static constexpr float FadeSeconds = 3.5f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FGap { FVector A = FVector::ZeroVector, B = FVector::ZeroVector; float Radius = 0.f, Born = -100.f, Life = 1.f; };
	static constexpr int32 MaxGaps = 10;

	static int32 Index(int32 X, int32 Y, int32 Z) { return X + SizeXY * (Y + SizeXY * Z); }
	FVector CellAt(int32 I) const;
	float LampsAt(const FVector& Where, int32& Traces) const;
	float Age() const;
	void Spread(int32 TraceBudget);
	float FillAt(int32 I) const;
	float ThicknessAt(const FVector& Where) const;
	float GapLeft(const FGap& Gap) const;
	void AddGap(const FVector& A, const FVector& B, float Radius, float Life);
	void FindLight();
	void Paint();
	void Show();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Box;
	UPROPERTY() TObjectPtr<UMaterialInterface> Look;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Copy;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> Cells;

	/** Server clock at the pop, so late joiners see it at the right age */
	UPROPERTY(Replicated) float Popped = 0.f;
	/** Where it popped. Not the actor's place: that one moves to the middle of the drawn box */
	UPROPERTY(Replicated) FVector_NetQuantize Origin = FVector::ZeroVector;

	FVector Corner = FVector::ZeroVector;
	TArray<float> Way;        // length of the shortest way the gas took to a cell, < 0 = not reached
	TArray<int32> From;       // the cell it came from (a corner further back when that one sees it)
	TArray<uint8> Done;
	TArray<uint8> Wall;       // solid next to the gas: drawn half full, so no gap shows along walls
	TArray<uint8> Sun, Sky;
	TArray<float> Lit;        // light of the lamps around
	TArray<int32> Order;
	TArray<TPair<float, int32>> Front;
	float Edge = 0.f;         // how far the gas has got
	FGap Gaps[MaxGaps];
	float GlowUntil = -1.f;
	FVector GlowAt = FVector::ZeroVector;
	FVector ToSun = FVector::UpVector;
	FLinearColor SunColor = FLinearColor::White;
	struct FLamp { FVector At, Way; FLinearColor Color; float Power, Reach, Exponent, Inner, Outer; bool bSquare; };
	TArray<FLamp> Lamps;
	FLinearColor LampColor = FLinearColor::White;
	float LampTop = 1.f;
	float PaintedAt = -1.f;
	bool bSpread = false;
};
