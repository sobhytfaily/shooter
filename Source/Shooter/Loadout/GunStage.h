// The dark room where a gun hangs in the light: what the WEAPONS page of the menu looks at. High above the scene of the menu, with
// lights that reach nothing else and that nothing else reaches.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GunSetups.h"
#include "Shooter/Knife/KnifeLook.h"
#include "Shooter/Weapon.h"
#include "GunStage.generated.h"

/** What hangs in the light beside the gun: another gun, a knife (no class, its paint says which) or something thrown */
struct FStageExtra
{
	TSubclassOf<AWeapon> Class;
	FThings Things;
	FName Camo;
	const class UStaticMeshComponent* Thrown = nullptr;
	bool operator==(const FStageExtra& O) const { return Class == O.Class && Things == O.Things && Camo == O.Camo && Thrown == O.Thrown; }
};

UCLASS(NotBlueprintable, Transient)
class SHOOTER_API AGunStage : public AActor
{
	GENERATED_BODY()
public:
	static AGunStage* Raise(UWorld* World);

	AGunStage();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** The light goes down, the other gun is there, the light comes up. No class: a knife, and its paint says which (karambit.opal, none for the plain one) */
	void Show(TSubclassOf<AWeapon> Class, const FThings& Things);
	/** Changes what is on it. What is new slides into its place */
	void Dress(const FThings& Things);
	/** The paint of the gun that is shown or about to be. A new one goes over it in a moment, with a flash of the lights */
	void Paint(FName Camo);
	/** These paints are about to be looked at: the graphics card gets them ready now, one after the other, and not at the moment each is first seen */
	void Warm(const TArray<class UMaterialInterface*>& Paints);
	/** Turns to where this is seen best. Not set: the whole gun */
	void LookAt(TOptional<EAttachSlot> Slot);
	/** At once and in full light: it comes up from below into its place */
	void Present(TSubclassOf<AWeapon> Class, const FThings& Things, FName Camo);
	/** This will be presented soon: it is built now, out of sight, so that everything it needs is loaded and the graphics card knows it */
	void Ready(TSubclassOf<AWeapon> Class, const FThings& Things, FName Camo);
	/** These hang there too, each at its own place. With another gun they all come up together from below; without, only what is new. None: they go down again */
	void LayOut(const TArray<FStageExtra>& All);
	/** Where one of them is: from the middle of the screen in shares of the height, how much of the width and of the height it may take; Much: 0..1, it is the chosen one */
	void PutExtra(int32 Which, const FVector2f& Where, float Part, float Tall, float Much);
	/** Nothing hangs there */
	void Clear();
	/** The two edges of light from behind take this colour. Much: 0..1, above it they get stronger */
	void Rim(const FLinearColor& Tone, float Much) { RimTone = Tone; RimMuch = Much; }
	void SetWall(class UMaterialInterface* Wall);
	/** For this moment, in centimetres */
	/** The camera comes closer, 0 to 1. Back out it goes by itself, fast */
	void Push(float Much) { WantPush = Much; }
	void Shake(float Much) { Shaking = FMath::Max(Shaking, Much); }
	/** By hand, in every direction and as far as you like. Let go in the middle of it and it turns on, with weight */
	void Turn(const FVector2f& Degrees);
	void Hold(bool bNow) { bHeld = bNow; Idle = 0.f; }
	/** Back to how it hangs by itself */
	void Reset();
	void Zoom(float Steps, float Least = 0.75f, float Most = 3.2f);
	float GetNear() const { return Near; }   // 1 as it stands
	/** Where the barrel points, degrees; 0 = to the right */
	float GetHeading() const;
	/** 0..1: it is being turned */
	float GetTurning() const { return Turning; }
	/** Where on the screen the gun hangs, from the middle in shares of the height, and how much of the width it may take */
	void Place(const FVector2f& Where, float Part, float Tall = 0.21f) { WantShift = Where; WantShare = Part; Room = Tall; }   // Tall: the same for the height of tall ones
	AWeapon* GetGun() const { return Gun; }
	bool IsEmpty() const { return Gun == nullptr && Blade == nullptr; }
	/** Where this place of the gun is on the screen, 0..1. False: no such place */
	bool Find(EAttachSlot Slot, FVector2f& Out) const;
	float GetLight() const { return Light; }
	/** The place in the room that is seen there: shares of the screen from its upper left corner, X as in the room, 0 = where the gun hangs */
	FVector PointAt(const FVector2f& Part, float Aspect, double X = 0.) const;
#if !UE_BUILD_SHIPPING
	/** Every gun from the side in this light, and which pixels are gun, as PNGs: docs/weapons/make_gun_pictures.py makes the pictures of the packs page out of them */
	void TakePictures(const FString& Folder);
#endif

private:
	void Swap();
	void WarmOne();
	static void SetUpParts(AWeapon* Of);
	AActor* SpawnHook();
	void TakeExtras(bool bAnew);               // anew: those that stay come up again with the others
	void MoveExtras(float Dt, double Tall);
	struct FExtra { FStageExtra What; TWeakObjectPtr<AActor> Actor; FKnifeParts Knife; FVector Middle = FVector::ZeroVector; double Long = 1., High = 1.; FVector2f Where = FVector2f(0.f, 0.8f); float Share = 0.1f, Room = 0.1f, Much = 0.f, Lit = 0.f, Here = 0.f; };
	TArray<FExtra> Extras;
	TArray<FStageExtra> NextExtras;
	bool bExtras = false, bExtrasGo = false;   // others are to come; they are on their way out
	void Measure();
	FVector PlaceOf(EAttachSlot Slot) const;   // on the gun's mesh

	UPROPERTY() TObjectPtr<class UCameraComponent> Eye;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Back;
	UPROPERTY() TArray<TObjectPtr<class URectLightComponent>> Lights;
	UPROPERTY() TObjectPtr<class URectLightComponent> Soft;
	TArray<float> Strength;
	TMap<TWeakObjectPtr<class USkyLightComponent>, float> Sky;   // as it was
	UPROPERTY() TObjectPtr<AWeapon> Gun;
	UPROPERTY() TSubclassOf<AWeapon> Next;
	bool bNext = false;                        // it comes when the light is down
	UPROPERTY() TObjectPtr<AActor> Blade;      // a knife instead of a gun
	UPROPERTY() TObjectPtr<AActor> Spare;      // the next one, out of sight until it is presented
	UPROPERTY() TSubclassOf<AWeapon> SpareClass;
	FName SpareCamo;
	FKnifeParts SpareKnife;
	FKnifeParts Knife;
	void TakeKnife();
	FThings NextThings;
	FThings Now;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInterface>> ToWarm;
	UPROPERTY() TArray<TObjectPtr<class UMeshComponent>> Warming;   // never drawn: they only ask for the shaders
	int32 Warmed = 0;
	FName Camo;
	float Flash = 0.f;
	FVector Middle = FVector::ZeroVector;   // of the bare gun, on its mesh
	double Long = 60., High = 20.;             // with everything on it
	FVector WantMiddle = FVector::ZeroVector;
	double WantLong = 60., WantHigh = 20., Tallness = 1.;             // against the bare gun
	TOptional<EAttachSlot> Seen;
	struct FSlide { TWeakObjectPtr<class USceneComponent> Part; FVector Home, From; float Age; };
	TArray<FSlide> Slides;
	float Light = 0.f;
	FQuat Pose = FQuat::Identity;
	bool bGuided = true;                       // on its way to where it is seen best; not once a hand has touched it
	bool bHeld = false;
	FVector2f Moved = FVector2f::ZeroVector;   // by hand since the last picture
	FVector2f Spin = FVector2f::ZeroVector;    // degrees a second
	float Bank = 0.f, Turning = 0.f, Near = 1.f, Close = 1.f;
	float Idle = 0.f;                          // nobody has touched it for so long
	float Table = 0.f, TableSpeed = 0.f;       // then it turns by itself, like on a turntable
	FVector2f Shift = FVector2f::ZeroVector, WantShift = FVector2f::ZeroVector;
	float Share = 0.5f, WantShare = 0.5f, Room = 0.21f;
	FVector Focus = FVector::ZeroVector;
	float Clock = 0.f;
	bool bFirst = true;
	FLinearColor RimTone = FLinearColor::White;
	float RimMuch = 0.f, Shaking = 0.f, Pushed = 0.f, WantPush = 0.f;
	float Calm = 1.f;                          // slower on its way up
	float Waited = 0.f;                        // for the graphics card, before they come up
	bool Unready() const;
	float Come = 1.f;                          // with others beside it, it comes up from below as they do
};
