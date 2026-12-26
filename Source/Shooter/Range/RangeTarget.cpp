// The soldiers one shoots at on the range.

#include "RangeTarget.h"
#include "RangeGameMode.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Spawn/FallenBody.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/HeadshotDamage.h"
#include "TimerManager.h"

ARangeTargetPlace::ARangeTargetPlace()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ARangeTargetPlace::BeginPlay()
{
	Super::BeginPlay();
	if (ARangeGameMode::Is(this)) GetWorldTimerManager().SetTimerForNextTick(this, &ARangeTargetPlace::StandUp);
}

void ARangeTargetPlace::StandUp()
{
	UWorld* World = GetWorld();
	const ARangeGameMode* Mode = World ? World->GetAuthGameMode<ARangeGameMode>() : nullptr;
	UClass* Body = Mode ? Mode->DefaultPawnClass.Get() : nullptr;
	if (Body == nullptr || !Body->IsChildOf<AShooterCharacter>()) return;
	GetWorldTimerManager().ClearTimer(AgainTimer);
	if (IsValid(Soldier))
	{
		Soldier->Destroy();   // its controller goes with it
		// The body it leaves would lie at the feet of the next one, and the next
		for (TActorIterator<AFallenBody> It(World); It; ++It)
		{
			if (It->GetGameTimeSinceCreation() < 0.005f) It->Destroy();   // of this moment; the engine rounds, it is never exactly nought
		}
	}

	const float Half = GetDefault<AShooterCharacter>(Body)->GetDefaultHalfHeight();
	const FTransform At(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation() + FVector(0.f, 0.f, Half + 2.f));
	Soldier = World->SpawnActorDeferred<AShooterCharacter>(Body, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Soldier == nullptr) return;
	Soldier->SetFlags(RF_Transient);
	Soldier->bOnStage = true;   // no drone, no sound, no protection at the start: it just stands there again
	Soldier->FinishSpawning(At);
	Soldier->SetTeamColor(ETeam::ET_GreyTeam);   // looks only: told apart from the player's own clothes
	Soldier->OnTakeAnyDamage.AddDynamic(this, &ARangeTargetPlace::OnHit);   // after the soldier's own, which takes the health
	bDown = false;
	FirstHit = 0.f;

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ARangeTargetController* Mind = World->SpawnActor<ARangeTargetController>(ARangeTargetController::StaticClass(), At, Params))
	{
		Mind->Place = this;
		Mind->SetControlRotation(At.Rotator());
		Mind->Possess(Soldier);
	}
	UClass* GunClass = Gun.IsNone() ? nullptr : LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *Gun.ToString(), *Gun.ToString()));
	AWeapon* Weapon = GunClass && Soldier->GetCombatComponent() ? World->SpawnActor<AWeapon>(GunClass, At, Params) : nullptr;
	if (Weapon)
	{
		Weapon->bDestroyWeapon = true;   // goes with its soldier, so no guns pile up on the lanes
		// Nobody wants to hear guns being drawn after every kill
		Weapon->EquipeSound = nullptr;
		if (AWeapon* Pistol = Soldier->GetCombatComponent()->GetHudEquippedWeapon()) Pistol->EquipeSound = nullptr;
		Soldier->GetCombatComponent()->TakeStartRifle(Weapon);
	}
}

void ARangeTargetPlace::Fell()
{
	bDown = true;
	GetWorldTimerManager().SetTimer(AgainTimer, this, &ARangeTargetPlace::StandUp, DownSeconds, false);
}

void ARangeTargetPlace::Check()
{
	const bool bLost = !IsValid(Soldier) || FVector::DistSquared(Soldier->GetActorLocation(), GetActorLocation()) > FMath::Square(Reach + 1500.f);
	if (bLost && !GetWorldTimerManager().IsTimerActive(AgainTimer)) StandUp();
}

void ARangeTargetPlace::OnHit(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	ARangeGameMode* Mode = GetWorld()->GetAuthGameMode<ARangeGameMode>();
	if (Mode == nullptr || !IsValid(Soldier) || DamagedActor != Soldier || Damage <= 0.f || FirstHit < 0.f) return;
	const float Now = GetWorld()->GetTimeSeconds();
	// Unhurt before this one, new or healed: the time to the kill starts here
	if (FirstHit == 0.f || Soldier->getHealth() + Damage >= Soldier->getMaxHealth() - 0.5f) FirstHit = Now;
	Mode->ShowHit(*Soldier, InstigatedBy, Damage, DamageType && DamageType->IsA<UHeadshotDamage>(), bDown ? Now - FirstHit : -1.f);
	if (bDown) FirstHit = -1.f;   // the rest of a shotgun's pellets hits a body
}

ARangeTargetController::ARangeTargetController()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = false;
	bAttachToPawn = false;
	Way = FMath::RandBool() ? 1.f : -1.f;
	Wait = FMath::FRandRange(0.2f, 2.5f);   // not all of them in step
}

AShooterCharacter* ARangeTargetController::Standing() const
{
	AShooterCharacter* Soldier = Cast<AShooterCharacter>(GetPawn());
	return Soldier && !Soldier->IsElimed() ? Soldier : nullptr;
}

void ARangeTargetController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AShooterCharacter* Soldier = Standing();
	const ARangeTargetPlace* At = Place.Get();
	if (Soldier == nullptr || At == nullptr || At->Kind == ERangeTarget::Stand) return;
	Wait -= DeltaTime;
	if (Wait > 0.f) return;
	if (At->Kind == ERangeTarget::Duck)
	{
		const bool bUp = Soldier->bIsCrouched;
		if (bUp) Soldier->UnCrouch(); else Soldier->Crouch();
		Wait = bUp ? FMath::FRandRange(2.5f, 5.f) : FMath::FRandRange(1.5f, 3.f);
		return;
	}
	const FVector Side = At->GetActorRightVector(), Goal = At->GetActorLocation() + Side * (At->Reach * Way);
	const float Left = FVector::DotProduct(Goal - Soldier->GetActorLocation(), Side) * Way;
	Stuck = Soldier->GetVelocity().SizeSquared2D() < FMath::Square(30.f) ? Stuck + DeltaTime : 0.f;
	if (Left < 30.f || Stuck > 0.6f)   // there, or against something
	{
		Way = -Way;
		Stuck = 0.f;
		Wait = At->Kind == ERangeTarget::Strafe ? FMath::FRandRange(0.05f, 1.1f) : FMath::FRandRange(0.3f, 0.9f);
		return;
	}
	const float Pace = At->Kind == ERangeTarget::Run ? 1.f : At->Kind == ERangeTarget::Strafe ? 0.7f : 0.4f;   // of the normal speed, 450 cm/s
	Soldier->AddMovementInput((Goal - Soldier->GetActorLocation()).GetSafeNormal2D(), Pace);
}

void ARangeTargetController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	AShooterCharacter* Soldier = Standing();
	const ARangeTargetPlace* At = Place.Get();
	if (Soldier == nullptr || At == nullptr) return;
	// Whoever walks looks where he goes, the others down the lane to the shooter
	const bool bAhead = At->Kind == ERangeTarget::Walk || At->Kind == ERangeTarget::Run;
	const float Yaw = bAhead ? (At->GetActorRightVector() * Way).Rotation().Yaw : At->GetActorRotation().Yaw;
	SetControlRotation(FMath::RInterpTo(GetControlRotation(), FRotator(0.f, Yaw, 0.f), DeltaTime, 7.f));
	if (bUpdatePawn) Soldier->FaceRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f), DeltaTime);
}
