// What a bullet leaves on the world: a hole where it hit, and a few chips.
// Looks only: every machine makes its own, the oldest holes go first.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShotMarks.generated.h"

UCLASS(NotPlaceable, Transient)
class SHOOTER_API AShotMarks : public AActor
{
	GENERATED_BODY()
public:
	AShotMarks();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	/** Size 1 is a rifle's hole. bFull false: one of many, like the pellets of a shotgun; less dust for each */
	static void Hit(const UObject* Context, const FHitResult& Hit, float Size, bool bFull = true, bool bSound = true);
	/** A bullet in a soldier: a faint red mist and a few drops, gone in a moment. Way is where the bullet was going */
	static void Blood(const UObject* Context, const FHitResult& Hit, const FVector& Way, float Size = 1.f, bool bFull = true, bool bSound = true);
	/** A faint breath of gas, as from the port of a gun that has just thrown out its case */
	static void Gas(const UObject* Context, const FVector& At, const FVector& Speed, float Size);
	/** The shot of a heavy pistol: a flame, a haze that is gone in a moment, then a thin veil that streams out of the barrel. Size: 1 without a silencer */
	/** Made with the first gun, not with the first shot: the card needs a moment to get ready to draw it, and the first smoke would be missing */
	static void Prepare(UWorld* World);
	static void GunBlast(const class AWeapon* Gun, float Size);
	/** The killing hit: a bigger splash, where the last bullet went in (the chest if none just did) */
	static void DeathBlood(const class AShooterCharacter* Victim);
	/** What a thing is made of, as the sound sets are called: Stone, Rock, Metal, Steel, Wood, Glass, Dirt, Grass or Cloth */
	static const TCHAR* SoundOf(const class UPrimitiveComponent* Part);
	/** The light behind a rifle bullet, from the barrel to where it lands. The bullet itself is there before anybody could see it. Dark: how far out it starts */
	static void Streak(const UObject* Context, const FVector& From, const FVector& To, float Dark);
	UPROPERTY(EditAnywhere) float StreakSpeed = 60000.f;     // cm/s
	UPROPERTY(EditAnywhere) float StreakLength = 900.f;
	UPROPERTY(EditAnywhere) float StreakWidth = 3.f;
	UPROPERTY(EditAnywhere) float StreakStrength = 0.85f;
	/** How much bigger the death splash is than a hit */
	UPROPERTY(EditAnywhere) float DeathBloodScale = 1.8f;

	/** The mist of a hit, in cm, and how thick (0 to 1); the drops, in cm */
	UPROPERTY(EditAnywhere) float BloodMistSize = 34.f;
	UPROPERTY(EditAnywhere) float BloodMistStrength = 0.9f;
	UPROPERTY(EditAnywhere) float BloodDropSize = 2.6f;

	/** A rifle's hole from edge to edge, in cm */
	UPROPERTY(EditAnywhere) float HoleSize = 11.f;
	UPROPERTY(EditAnywhere) int32 MaxHoles = 150;
	/** How wide the puff of dust gets, in cm, and how thick it is (0 to 1) */
	UPROPERTY(EditAnywhere) float DustSize = 50.f;
	UPROPERTY(EditAnywhere) float DustStrength = 0.85f;
	/** The chips that fly off, in cm */
	UPROPERTY(EditAnywhere) float ChipSize = 2.4f;
	/** The sparks on metal; 1 is the effect as it was bought */
	UPROPERTY(EditAnywhere) float SparkSize = 0.5f;
	/** Far walls get bigger dust, or nobody would see it: this many times the size at 30 m */
	UPROPERTY(EditAnywhere) float FarSize = 2.2f;

private:
	enum ESurface { Stone, Metal, Wood, Glass, Soft };
	static ESurface SurfaceOf(const class UPrimitiveComponent* Part);

	UPROPERTY() TArray<TObjectPtr<class UMaterialInterface>> Looks;      // three for each of stone, metal, wood, glass
	UPROPERTY() TObjectPtr<class UParticleSystem> Sparks;
	UPROPERTY() TArray<TObjectPtr<class UDecalComponent>> Holes;
	int32 Next = 0;

	/** Dust and chips: a fixed number of each, the oldest are used again */
	struct FBit { FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector; FQuat Turn = FQuat::Identity; FVector Spin = FVector::ZeroVector; FLinearColor Colour; float Age = 1.f, Life = 0.f, Size = 0.f, Strength = 0.f; };
	enum { NumBits = 120 };
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Dust;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Chips;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Lines;
	struct FStreak { FVector From = FVector::ZeroVector, Way = FVector::ForwardVector; float Length = 0.f, Dark = 0.f, Flown = 0.f; };
	TArray<FStreak> Streaks;
	/** The flame of a big pistol and the haze it leaves */
	struct FPuff { FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector; float Age = 1.f, Life = 0.f, From = 0.f, To = 0.f, Strength = 0.f, Glow = 0.f, Turn = 0.f, Spin = 0.f, Which = 0.f; };
	/** What the barrel breathes out after the shot: one unbroken ribbon through all the points that left it, oldest first */
	struct FWisp { FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector; float Age = 0.f, Life = 1.f, Strength = 0.f, Born = 0.f, Fade = 0.f; };
	struct FBarrel { TWeakObjectPtr<const class AWeapon> Gun; float Age = 0.f, Owed = 0.f, Size = 1.f, Clock = 0.f, Seed = 0.f; FVector Was = FVector::ZeroVector, WasWay = FVector::ZeroVector, WasWith = FVector::ZeroVector; TArray<FWisp> Wisps; };
	enum { NumPuffs = 60, VeilRows = 900 };
	UPROPERTY() TObjectPtr<class UProceduralMeshComponent> Veil;
	void DrawVeil(const FVector& Eye, float DeltaTime, bool& bAny);
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Smoke;
	TArray<FPuff> Puffs;
	TArray<FBarrel> Barrels;
	int32 NextPuff = 0;
	FPuff& NewPuff();
	void DrawSmoke(const FVector& Eye, float DeltaTime, bool& bAny);
	void DrawStreaks(const FVector& Eye, float Pixel, float DeltaTime, bool& bAny);
	void Show(class UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Shown, const TArray<float>& Data);
	TArray<FBit> DustBits, ChipBits;
	int32 NextDust = 0, NextChip = 0;
	void Burst(const FVector& At, const FVector& Out, ESurface Surface, float Scale, bool bFull);
	void Bleed(const FVector& At, const FVector& Way, float Scale, bool bFull);
	/** The last soldier hit on this machine, for the death splash */
	TWeakObjectPtr<const AActor> LastBled;
	FVector LastBledAt = FVector::ZeroVector, LastBledWay = FVector::ZeroVector;
	double LastBledTime = -10.0;
	void Draw(class UInstancedStaticMeshComponent* Mesh, TArray<FBit>& Bits, bool bDust, const FVector& Eye, float DeltaTime, bool& bAny);
};
