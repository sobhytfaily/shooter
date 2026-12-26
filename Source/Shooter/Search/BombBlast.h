// The bomb goes off: what one sees and feels of it. Every machine makes its own; who dies and when is up to the server (ABomb).
// All of it is moved here and drawn as cards sorted from back to front, like APackSparks. Materials: docs/search/make_blast.py, sounds: SourceAudio/Bomb/mix.sh

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "GameFramework/Actor.h"
#include "BombBlast.generated.h"

class UAudioComponent;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;

UCLASS(NotBlueprintable, Transient)
class SHOOTER_API ABombBlast : public AActor
{
	GENERATED_BODY()
public:
	ABombBlast();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** The bomb is planted there: finds the ground around it, a little each frame, and brings the pictures into memory */
	void Arm(const FVector& Where);
	/** Late: seconds since it really happened, for somebody who joins afterwards */
	void Go(const FVector& Where, float Late);
	/** The last second: the sound that draws everything in. Off: somebody was in time */
	void Hush(bool bOn);

private:
	enum class EPuff : uint8 { Fire, Smoke, Dust, Trail, Flame };
	struct FPuff
	{
		FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector;
		EPuff Kind = EPuff::Fire;
		float Age = 0.f, Life = 1.f;                     // below zero: not yet there
		float Size = 100.f, Grown = 200.f, Grow = 5.f;   // radius in cm at first and in the end, how quickly it gets there
		float Drag = 5.f, Rise = 0.f;
		float Roll = 0.f, Spin = 0.f, Frame = 0.f, Rate = 14.f;
		float HeatLife = 0.f, Glow = 1.f;                // how long there is fire in it
		float Peak = 1.f;                                // opacity
		FLinearColor Tint = FLinearColor(0.05f, 0.045f, 0.042f);
		float Way = 0.f, Behind = 0.f, High = 0.f;       // dust of the wave: direction, how far behind the front, how far above the ground
	};
	struct FBit { FVector At, Speed; float Age, Life, Size, Peak, Drag, Fall, Wild; bool bStreak; };
	struct FChunk { FVector At, Speed, Axis; FQuat Turn; float Spin, Scale, Owed; int32 Mesh, Hits; bool bBurns, bLies; };
	struct FFire { FVector At; float Size, Owed; bool bLit; };

	FPuff& Puff(EPuff Kind, const FVector& At, float Life);
	void Burst(const FVector& At, int32 Num, float Fast, float Big, float Delay, const FVector& Lean, float Hot);
	void Dust();
	void Throw();
	void Step(float Dt);
	void StepChunks(float Dt);
	void Lights();
	void Show();
	void FindSun();
	void FeelGround(int32 Places);
	/** While it is planted: one of each, too small to see, so that the graphics card has met them before the bang */
	void Warm();
	float FloorAt(float Angle, float Far) const;
	float FloorAt(const FVector& At) const;
	/** How far the front is after so many seconds; it slows down past the last one it kills */
	static float FrontAt(float Seconds);

	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Puffs;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Bits;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Chunks;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Wave;
	UPROPERTY() TObjectPtr<UDecalComponent> Mark;
	UPROPERTY() TObjectPtr<UPointLightComponent> Flash;
	UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
	UPROPERTY() TObjectPtr<UMaterialInterface> PuffLook;
	UPROPERTY() TObjectPtr<UMaterialInterface> WaveLook;
	UPROPERTY() TObjectPtr<UMaterialInterface> MarkLook;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> PuffCopy;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WaveCopy;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MarkCopy;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Heard;     // the hush
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Burning;

	TArray<FPuff> Air;
	TArray<FBit> Sparks;
	TArray<FChunk> Flying;
	TArray<FFire> Fires;
	TArray<float> Floor;
	int32 Felt = 0;                  // places of the ground found so far
	FVector Ground = FVector::ZeroVector;
	FVector ToSun = FVector::UpVector;
	FVector Wind = FVector::ForwardVector;
	FLinearColor Sun = FLinearColor::White;
	float SunPower = 1.f;
	float Age = -1.f;
	float Much = 1.f;                // of everything, by the effects quality
	float OwedSmoke = 0.f, OwedAsh = 0.f;
	int32 PuffsShown = 0, BitsShown = 0;
	bool bArmed = false;
	float WarmFor = 0.f;
};

/** What the camera goes through: a blow, a tremble that dies away, a moment of white, ears that ring. Only the picture: nobody's aim is moved */
UCLASS(NotBlueprintable)
class SHOOTER_API UBlastFeel : public UCameraModifier
{
	GENERATED_BODY()
public:
	static void Begin(APlayerController* Player, const FVector& At);
	virtual void ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV, FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV) override;
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

private:
	float Age = 0.f, Hard = 0.f, Delay = 0.f, Seen = 0.f, Near = 0.f, Seed = 0.f;
	bool bDeaf = false;
};
