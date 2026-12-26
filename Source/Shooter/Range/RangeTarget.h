// The soldiers one shoots at on the range. They stand, duck or walk up and down, and do nothing else.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameFramework/Actor.h"
#include "RangeTarget.generated.h"

UENUM(BlueprintType)
enum class ERangeTarget : uint8
{
	Stand,
	Duck,      // stands, and goes down now and then
	Strafe,    // short quick steps to both sides, facing the shooter
	Walk,
	Run
};

/** Where a target stands (the actor's place is under its feet, its direction where it looks). When it falls, the next one takes its place. */
UCLASS()
class SHOOTER_API ARangeTargetPlace : public AActor
{
	GENERATED_BODY()
public:
	ARangeTargetPlace();

	UPROPERTY(EditAnywhere, Category = "Range")
	ERangeTarget Kind = ERangeTarget::Stand;
	/** How far it goes to each side of its place */
	UPROPERTY(EditAnywhere, Category = "Range")
	float Reach = 500.f;
	/** What it carries, by blueprint name; it never fires it */
	UPROPERTY(EditAnywhere, Category = "Range")
	FName Gun = FName(TEXT("BP_AK"));

	/** From the game mode: this one is down */
	void Fell();
	/** From the game mode, now and then: puts one up if it got lost in another way */
	void Check();

protected:
	virtual void BeginPlay() override;

private:
	static constexpr float DownSeconds = 2.f;

	void StandUp();
	UFUNCTION()
	void OnHit(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

	UPROPERTY(Transient)
	TObjectPtr<class AShooterCharacter> Soldier;
	FTimerHandle AgainTimer;
	float FirstHit = 0.f;   // since it was last unhurt
	bool bDown = false;
};

/** Moves a target between two points without a navigation mesh. Without a player state: the score board, the feed and the bots do not know it. */
UCLASS()
class SHOOTER_API ARangeTargetController : public AAIController
{
	GENERATED_BODY()
public:
	ARangeTargetController();
	virtual void Tick(float DeltaTime) override;
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

	TWeakObjectPtr<ARangeTargetPlace> Place;

private:
	class AShooterCharacter* Standing() const;   // null once it is down

	float Way = 1.f;      // to the right or to the left
	float Wait = 0.f;     // a breath at each end, and between two ducks
	float Stuck = 0.f;
};
