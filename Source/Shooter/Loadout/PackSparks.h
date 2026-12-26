// The light in the air when a pack is opened: dust that is only seen where it catches the light, sparks, light through the gap of the case, comets
// that wind round the gun, a band of glitter that circles it. The rarer, the more of it and the longer. Every bit is moved here and drawn as one
// card, sharp where the picture is in focus and a soft disc nearer or further away. Material: docs/weapons/make_pack_sparks.py

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PackSparks.generated.h"

UCLASS(NotBlueprintable, Transient)
class SHOOTER_API APackSparks : public AActor
{
	GENERATED_BODY()
public:
	APackSparks();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** The case the light comes out of */
	void SetCase(const AActor* What) { Case = What; }
	/** The light there is now; what floats about in the room is lit by it */
	void Light(const FLinearColor& Tone, float Power) { LitTone = Tone; LitPower = Power; }
	/** The case is there and can be opened: light leaks out of it. Charge 0..1: how much it draws in from around */
	void Wait(bool bCan, float Charge, int32 Hue = -1) { WantLeak = bCan ? 0.10f + 1.1f * Charge * Charge : 0.f; Draws = Charge; DrawHue = Hue; }
	/** A latch gives way. -1 left, 1 right */
	void Latch(float Side);
	/** The light has climbed to this rarity */
	void Rung(int32 Rarity);
	/** It beats once while it keeps the gun back. Much: 0 to 1, the last beat is the hardest */
	void Beat(int32 Rarity, float Much);
	/** All that is in the air goes back into the case */
	void Breathe(bool bNow) { if (bNow && !bBreath) WantLeak = 0.f; bBreath = bNow; }
	void Burst(int32 Rarity);
	/** The gun hangs there: what goes on around it */
	void Rest(int32 Rarity);
	/** What is still in the air fades away */
	void Clear();

private:
	enum class EKind : uint8 { Grain, Streak, Shaft, Haze, Flare };   // in the order of the shapes in the material
	struct FBit
	{
		FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector;
		EKind Kind = EKind::Grain;
		int8 Hue = 0;                      // a rarity, -1 = the warm light of the case
		bool bIn = false;                  // on its way into the case
		float Peak = 1.f, Size = 0.1f;     // how bright, radius in cm
		float Life = 1.f, Age = 0.f;       // below zero: not yet there
		float Drag = 1.f, Fall = 0.f;      // fall in cm a second squared
		float Wild = 0.f;                  // how far the air carries it, cm a second
		float Glitter = 0.f;               // 0 glows, 1 only seen when it catches the light
		float Spin = 0.f, Seed = 0.f, Grow = 0.f;
	};
	struct FComet { float Age, Life, Phase, Turns, From, To, Wide, High, Owed; int32 Hue; FVector Was; };
	struct FRound { float Angle, Far, Off, Peak, Seed, Pace; };   // one grain of the band round the gun
	struct FMote { FVector At; float Peak, Seed, Spin; };
	struct FCard { FTransform At; float Numbers[5]; };
	struct FView { FVector Eye, Front, Up; float Focus, Pixel, Near; };

	FBit& Add(EKind Kind, const FVector& At, const FVector& Speed, int32 Hue, float Peak, float Size, float Life);
	FBit& Dust(const FVector& At, const FVector& Speed, int32 Hue, float Life, float Wild);
	void Move(FBit& Bit, float Dt) const;
	void Fly(FComet& Comet, float Dt);
	/** Somewhere on the gap between the case and its lid, and the way out from there */
	FVector Seam(FVector& Way) const;
	FVector Flow(const FVector& At) const;
	FCard Card(const FBit& Bit, const FView& View) const;
	/** A point of light: sharp in focus, a disc out of it, never smaller than the screen can show */
	static FCard Point(const FVector& At, const FLinearColor& Tone, float Size, const FView& View);
	void Show();

	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Cards;
	TWeakObjectPtr<const AActor> Case;
	TArray<FBit> Bits;
	TArray<FComet> Comets;
	TArray<FRound> Band;
	TArray<FMote> Motes;
	TArray<FCard> Drawn;
	int32 Shown = 0, Resting = INDEX_NONE;
	bool bBreath = false, bOpen = false;
	float Leak = 0.f, WantLeak = 0.f, Draws = 0.f, Clock = 0.f, SinceBurst = 100.f, BandLit = 0.f, OwedIn = 0.f, OwedAir = 0.f, OwedFog = 0.f;
	int32 DrawHue = -1;
	FLinearColor LitTone = FLinearColor::White;
	float LitPower = 0.f, Lit = 0.f;
};
