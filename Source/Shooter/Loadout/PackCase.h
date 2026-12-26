// The case a pack comes in, on the PACKS page: two latches, a lid, and light that wants to get out. Moves by itself, the page only says how
// far things are. Model and materials: docs/weapons/make_pack_case.py

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PackCase.generated.h"

UCLASS(NotBlueprintable, Transient)
class SHOOTER_API APackCase : public AActor
{
	GENERATED_BODY()
public:
	APackCase();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Shut, and back up in its place */
	void Close();
	/** 0..1: how near it is to going off. The latches give way on the way */
	void Press(float Much) { Charge = Much; }
	void Glow(const FLinearColor& Colour, float Strong) { WantTone = Colour; WantPower = Strong; }
	/** Another colour, with a kick */
	void Kick() { Kicked = 1.f; }
	/** What is in it wants out, 0 to 1: the lid jumps, everything trembles */
	void Strain(float Much) { Strained = Much; }
	void Burst() { bBurst = true; Kicked = 1.f; }
	/** Out of the picture, downwards */
	void Drop() { bDrop = true; }
	/** Which kind of pack: 0 the dark one, 1 brushed bronze, 2 black folded steel; both with polished brass. It turns round once, to the left or right, and is the other one; without a way at once */
	void SetGrade(int32 New, float Way);
	/** Opens to be paid: it tips towards us, the lid is up, warm light in it. And shut again, with a clack */
	void Feed(bool bNow) { bFeed = bNow; if (bNow) bShut = false; }
	bool IsOpen() const { return bFeed && Lift.At > 70.f; }
	/** The lid has just come down */
	bool TakeShut() { const bool bNow = bShut; bShut = false; return bNow; }
	/** Something has fallen into it */
	void Nudge() { Hop.Speed = FMath::Max(Hop.Speed - 5.f, -16.f); }
	/** Makes room for something else, downwards, and comes back */
	void StepAside(bool bNow) { bAside = bNow; }
	/** A new one has just been paid for */
	void Land() { Hop.Speed = 62.f; Kicked = FMath::Max(Kicked, 0.8f); }
	class UMaterialInstanceDynamic* GetWall() const { return Wall; }
	/** Goes up by one each time a latch opens */
	int32 GetLoose() const { return Loose; }

private:
	struct FSpring
	{
		float At = 0.f, Speed = 0.f;
		void Go(float To, float Stiff, float Soft, float Dt) { Speed += ((To - At) * Stiff - Speed * Soft) * Dt; At += Speed * Dt; }
	};
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Body;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Lid;
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Latches;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Lining;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Inside;
	UPROPERTY() TObjectPtr<class UMaterialInterface> WallLook;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Wall;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Shine;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInterface>> Looks;   // body and metal of each kind
	void Dress();
	int32 Grade = 0;
	float Spin = 1.f, SpinWay = 1.f;
	FVector Home = FVector::ZeroVector;
	float Charge = 0.f, Kicked = 0.f, Strained = 0.f, Power = 0.f, WantPower = 0.f, Sunk = 0.f, Clock = 0.f;
	FLinearColor Tone = FLinearColor::White, WantTone = FLinearColor::White;
	FSpring Lift, Flip[2], Hop;
	int32 Loose = 0;
	bool bBurst = false, bDrop = false, bFeed = false, bShut = false, bAside = false;
	float Tip = 0.f, Aside = 0.f;
};
