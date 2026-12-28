// The scene behind the main menu: the soldiers of the game with their real guns and hands. The one in front plays captured
// movements (breathing, looking round, shifting his weight), others fight in the smoke behind him or run through the picture.
// Nobody can be hurt and none of it makes a sound.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Shooter/Interfaces/BotAimInterface.h"
#include "MenuStage.generated.h"

/** What the soldier in front is doing right now, for the thread that makes his pose */
USTRUCT()
struct FMenuHeroProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FMenuHeroProxy() = default;
	explicit FMenuHeroProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	void Hold(FPoseContext& Output) const;
	const class UAnimSequence* Clip[2] = {};
	float Time[2] = {};
	float Share = 1.f;                             // of the newer clip
	FTransform GunOnHand = FTransform::Identity;   // the gun in the space of the right hand
	bool bGun = false;
};

/** The soldier in front: captured movements one after the other, and both hands closed round the rifle whatever the clip does with them */
UCLASS(Transient, NotBlueprintable)
class SHOOTER_API UMenuHeroAnim : public UAnimInstance
{
	GENERATED_BODY()
public:
	void Play(class UAnimSequence* Next, float Seconds);

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FMenuHeroProxy(this); }
	virtual void NativeUpdateAnimation(float DeltaTime) override;

private:
	friend struct FMenuHeroProxy;
	UPROPERTY()
	TObjectPtr<class UAnimSequence> Clip[2];   // the one before, the one now
	float Time[2] = {};
	float Share = 1.f;
	float Ease = 0.f;
};

UCLASS()
class SHOOTER_API AMenuActor : public AAIController, public IBotAimInterface
{
	GENERATED_BODY()
public:
	/** Brings everybody on. True once they stand there */
	static bool Raise(UWorld* World);

	/** How the menu's camera sees it: a long lens, the soldier in front sharp */
	static void Lens(class UCameraComponent* Camera);

	AMenuActor();
	virtual FVector GetBotAimPoint() const override { return Aim; }
	virtual void Tick(float DeltaTime) override;
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

private:
	struct FBeat { float Seconds; uint8 Does; };
	static TArrayView<const FBeat> Part(int32 Which);
	void Act(class AShooterCharacter* Soldier, float DeltaTime);
	void Glaze(class AWeapon* Gun);
	void RunBy(class AShooterCharacter* Soldier, float DeltaTime);

	/** The captured movements, in the order of the enum in the cpp. Named here so that they are in the packaged game */
	UPROPERTY()
	TArray<TObjectPtr<class UAnimSequence>> Clips;
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Glass;   // in the scope of the one in front
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Bore;    // the dark in his barrel
	UPROPERTY()
	TObjectPtr<class UStaticMesh> Disc;
	UPROPERTY()
	TObjectPtr<class UAnimationAsset> Shot;       // of the two who shoot: the light of its flash is weaker
	bool bGlazed = false;
	FVector From = FVector::ZeroVector;   // where a runner starts
	bool bRuns = false;
	float Rest = 0.f;

	int32 Role = 0;
	int32 Beat = -1;
	float Left = 0.f;
	FVector At = FVector::ZeroVector;    // what this one shoots at
	FVector Aim = FVector::ZeroVector;
	float Seed = 0.f;
};

/** What the helicopter over the fight is missing: a pilot, a turning tail rotor, a little wind and a searchlight. It also keeps the fires flickering */
UCLASS()
class SHOOTER_API AMenuHelicopter : public AActor
{
	GENERATED_BODY()
public:
	static void Crew(UWorld* World);

	AMenuHelicopter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

private:
	void Point(FName Bone, FName Next, const FVector& Way);   // turns a bone so that the next one lies that way

	UPROPERTY()
	TObjectPtr<class UPoseableMeshComponent> Pilot;
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Tail;
	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> Helmet;   // shell, visor, mask
	FQuat Head = FQuat::Identity;
	float Turned = 0.f;

	UPROPERTY()
	TObjectPtr<class USpotLightComponent> Beam;
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Lamp;
	UPROPERTY()
	TObjectPtr<AActor> Machine;
	UPROPERTY()
	TArray<TObjectPtr<class ULightComponent>> Fires;
	TArray<float> Glow;
	FTransform Hover;
	FVector Mark = FVector::ZeroVector;   // what the searchlight goes over
};
