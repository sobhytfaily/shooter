// Bot controller: perception, target memory and smooth look (T-0021).

#include "ShooterAIController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Shooter/AI/BotBrainComponent.h"
#include "Shooter/AI/BotAimComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Damage.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Perception/AISense_Damage.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Weapon/SmokeCloud.h"

namespace BotLooks
{
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> Smoke(TEXT("bot.SmokeEyes"), 1, TEXT("Test: 0 = smoke only counts when the senses get round to it, as before."));
	static TAutoConsoleVariable<int32> Switch(TEXT("bot.CalmEyes"), 1, TEXT("Test: 0 = bots stare at whatever they last heard or saw, as they did before."));
	bool IsCalm() { return Switch.GetValueOnGameThread() != 0; }
#else
	bool IsCalm() { return true; }
#endif
}

AShooterAIController::AShooterAIController()
{
	bWantsPlayerState = true;
	PrimaryActorTick.bCanEverTick = true; // AAIController::Tick drives UpdateControlRotation

	BotPerception = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("BotPerception"));
	SetPerceptionComponent(*BotPerception);

	// Everything is "neutral" to the AI team system (no IGenericTeamAgentInterface); teams are filtered in IsEnemy.
	FAISenseAffiliationFilter DetectAll;
	DetectAll.bDetectEnemies = true;
	DetectAll.bDetectNeutrals = true;
	DetectAll.bDetectFriendlies = true;

	UAISenseConfig_Sight* SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("BotSightConfig"));
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = LoseSightRadius;
	SightConfig->PeripheralVisionAngleDegrees = SightHalfAngle;
	SightConfig->DetectionByAffiliation = DetectAll;
	SightConfig->SetMaxAge(MemoryTimeout);
	BotPerception->ConfigureSense(*SightConfig);

	UAISenseConfig_Hearing* HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("BotHearingConfig"));
	HearingConfig->HearingRange = HearingRange;
	HearingConfig->DetectionByAffiliation = DetectAll;
	HearingConfig->SetMaxAge(MemoryTimeout);
	BotPerception->ConfigureSense(*HearingConfig);

	UAISenseConfig_Damage* DamageConfig = CreateDefaultSubobject<UAISenseConfig_Damage>(TEXT("BotDamageConfig"));
	DamageConfig->SetMaxAge(MemoryTimeout);
	BotPerception->ConfigureSense(*DamageConfig);

	BotPerception->SetDominantSense(SightConfig->GetSenseImplementation());

	BotBrain = CreateDefaultSubobject<UBotBrainComponent>(TEXT("BotBrain"));
	BotAim = CreateDefaultSubobject<UBotAimComponent>(TEXT("BotAim"));
	BotAim->SetPreset(FBotDifficultyPreset::ForDifficulty(Difficulty));
}

void AShooterAIController::SetBotDifficulty(EBotDifficulty NewDifficulty)
{
	Difficulty = NewDifficulty;
	const FBotDifficultyPreset Preset = FBotDifficultyPreset::ForDifficulty(NewDifficulty);
	if (BotAim)
	{
		BotAim->SetPreset(Preset);
	}
	TurnRate = Preset.TurnRate;
	SightRadius = Preset.SightRadius;
	LoseSightRadius = Preset.SightRadius + 500.f;
	SightHalfAngle = Preset.SightHalfAngle;
	HearingRange = 3000.f * Preset.HearingMultiplier;
	if (BotPerception)
	{
		if (UAISenseConfig_Sight* SightConfig = Cast<UAISenseConfig_Sight>(BotPerception->GetSenseConfig(UAISense::GetSenseID<UAISense_Sight>())))
		{
			SightConfig->SightRadius = SightRadius;
			SightConfig->LoseSightRadius = LoseSightRadius;
			SightConfig->PeripheralVisionAngleDegrees = SightHalfAngle;
		}
		if (UAISenseConfig_Hearing* HearingConfig = Cast<UAISenseConfig_Hearing>(BotPerception->GetSenseConfig(UAISense::GetSenseID<UAISense_Hearing>())))
		{
			HearingConfig->HearingRange = HearingRange;
		}
		BotPerception->RequestStimuliListenerUpdate();
	}
}

void AShooterAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	if (BotPerception)
	{
		BotPerception->OnTargetPerceptionUpdated.AddUniqueDynamic(this, &AShooterAIController::HandlePerceptionUpdated);
	}
	if (InPawn)
	{
		InPawn->OnTakeAnyDamage.AddUniqueDynamic(this, &AShooterAIController::HandlePawnDamaged);
		if (AShooterCharacter* Soldier = Cast<AShooterCharacter>(InPawn); Soldier && Soldier->GetCombatComponent()) Soldier->GetCombatComponent()->SetFlash(bCarriesFlash);
		DazzledUntil = 0.f;
		// Path following must accelerate like a player: by default it sets velocity directly with zero acceleration,
		// and the anim blueprint keys idle/run off "is accelerating", so bots slid across the floor (moonwalk)
		if (ACharacter* BotCharacter = Cast<ACharacter>(InPawn))
		{
			if (UCharacterMovementComponent* Move = BotCharacter->GetCharacterMovement())
			{
				Move->GetNavMovementProperties()->bUseAccelerationForPaths = true;
				Move->bRequestedMoveUseAcceleration = true;
			}
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(MemoryTimer, this, &AShooterAIController::PruneMemory, 0.5f, true);
	}
}

void AShooterAIController::OnUnPossess()
{
	if (APawn* PossessedPawn = GetPawn())
	{
		PossessedPawn->OnTakeAnyDamage.RemoveDynamic(this, &AShooterAIController::HandlePawnDamaged);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MemoryTimer);
	}
	Memory.Reset();
	bHasLookOverride = false;
	bHasFocus = false;
	LastNoiseTime = -1000.f;
	LastDamageTime = -1000.f;
	Super::OnUnPossess();
}

bool AShooterAIController::IsEnemy(const AActor* Other) const
{
	const AShooterCharacter* OtherChar = Cast<AShooterCharacter>(Other);
	if (OtherChar == nullptr || OtherChar->IsElimed() || OtherChar == GetPawn()) return false;
	const AShooterPlayerState* MyState = GetPlayerState<AShooterPlayerState>();
	const AShooterPlayerState* OtherState = OtherChar->GetPlayerState<AShooterPlayerState>();
	if (MyState && OtherState)
	{
		const ETeam MyTeam = MyState->GetTeam();
		if (MyTeam != ETeam::ET_NoTeam && MyTeam == OtherState->GetTeam()) return false;
	}
	return true;
}

void AShooterAIController::RememberTarget(AActor* Actor, const FVector& Location, EBotSenseSource Sense, bool bVisible)
{
	if (Actor == nullptr || GetWorld() == nullptr) return;
	FBotTargetMemory& Entry = Memory.FindOrAdd(Actor);
	Entry.Actor = Actor;
	Entry.LastPerceivedTime = GetWorld()->GetTimeSeconds();
	Entry.LastSense = Sense;
	if (Sense == EBotSenseSource::Sight)
	{
		Entry.bCurrentlyVisible = bVisible;
		if (bVisible)
		{
			Entry.LastKnownLocation = Location;
		}
	}
	else
	{
		Entry.LastKnownLocation = Location;
	}
}

void AShooterAIController::HandlePerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (Actor == nullptr || Actor == GetPawn() || GetWorld() == nullptr) return;
	if (!IsEnemy(Actor))
	{
		// A remembered enemy that died or left stops mattering
		Memory.Remove(Actor);
		return;
	}

	const FAISenseID SenseId = Stimulus.Type;
	if (SenseId == UAISense::GetSenseID<UAISense_Sight>())
	{
		RememberTarget(Actor, Stimulus.StimulusLocation, EBotSenseSource::Sight, Stimulus.WasSuccessfullySensed());
	}
	else if (SenseId == UAISense::GetSenseID<UAISense_Hearing>())
	{
		if (Stimulus.WasSuccessfullySensed())
		{
			RememberTarget(Actor, Stimulus.StimulusLocation, EBotSenseSource::Hearing, false);
			LastNoiseLocation = Stimulus.StimulusLocation;
			LastNoiseTime = GetWorld()->GetTimeSeconds();
		}
	}
	else if (SenseId == UAISense::GetSenseID<UAISense_Damage>())
	{
		if (Stimulus.WasSuccessfullySensed())
		{
			RememberTarget(Actor, Stimulus.StimulusLocation, EBotSenseSource::Damage, false);
			LastDamageLocation = Stimulus.StimulusLocation;
			LastDamageTime = GetWorld()->GetTimeSeconds();
		}
	}
}

void AShooterAIController::HandlePawnDamaged(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	if (Damage <= 0.f || GetWorld() == nullptr) return;
	APawn* Attacker = InstigatedBy ? InstigatedBy->GetPawn() : nullptr;
	if (Attacker == nullptr || !IsEnemy(Attacker)) return;
	const FVector AttackerLocation = Attacker->GetActorLocation();
	// Direct bookkeeping so the bot reacts this frame; the damage event also feeds the perception system
	RememberTarget(Attacker, AttackerLocation, EBotSenseSource::Damage, false);
	LastDamageLocation = AttackerLocation;
	LastDamageTime = GetWorld()->GetTimeSeconds();
	UAISense_Damage::ReportDamageEvent(GetWorld(), DamagedActor, Attacker, Damage, AttackerLocation,
		DamagedActor ? DamagedActor->GetActorLocation() : AttackerLocation);
}

void AShooterAIController::PruneMemory()
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	for (auto It = Memory.CreateIterator(); It; ++It)
	{
		const FBotTargetMemory& Entry = It.Value();
		const AShooterCharacter* Enemy = Cast<AShooterCharacter>(Entry.Actor.Get());
		const bool bStillVisible = Entry.IsSeen();
		if (Enemy == nullptr || Enemy->IsElimed() || (!bStillVisible && Now - Entry.LastPerceivedTime > MemoryTimeout))
		{
			It.RemoveCurrent();
		}
	}
}

void AShooterAIController::LookThroughSmoke()
{
	const UWorld* World = GetWorld();
	const APawn* MyPawn = GetPawn();
	bool bSmoke = MyPawn && ASmokeCloud::IsAnyIn(World);
#if !UE_BUILD_SHIPPING
	bSmoke &= BotLooks::Smoke.GetValueOnGameThread() != 0;
#endif
	for (TPair<TWeakObjectPtr<AActor>, FBotTargetMemory>& Pair : Memory)
	{
		FBotTargetMemory& Entry = Pair.Value;
		const AShooterCharacter* Enemy = Cast<AShooterCharacter>(Entry.Actor.Get());
		const bool bWas = Entry.bInSmoke;
		Entry.bInSmoke = false;
		if (!bSmoke || !Entry.bCurrentlyVisible || Enemy == nullptr) continue;
		// Once lost, somebody has to come out properly before being seen again. Otherwise every wisp switches them on and off
		FVector Spot;
		const FVector Eye = MyPawn->GetPawnViewLocation();
		if (ASmokeCloud::ClearView(World, Eye, Enemy->GetActorLocation()) > 0.98f) continue;
		Entry.bInSmoke = !Enemy->GetVisibleSpot(Eye, MyPawn, Spot, false, ASmokeCloud::BotsNeed + (bWas ? 0.12f : 0.f));
		if (Entry.bInSmoke && !bWas)
		{
			Entry.LastKnownLocation = Enemy->GetActorLocation();
			Entry.LastPerceivedTime = World->GetTimeSeconds();
		}
	}
}

TArray<FBotTargetMemory> AShooterAIController::GetTargetMemory() const
{
	TArray<FBotTargetMemory> Out;
	Memory.GenerateValueArray(Out);
	for (FBotTargetMemory& Each : Out) Each.bCurrentlyVisible = Each.IsSeen();
	return Out;
}

bool AShooterAIController::GetBestTarget(FBotTargetMemory& OutTarget) const
{
	const APawn* MyPawn = GetPawn();
	const FVector MyLocation = MyPawn ? MyPawn->GetActorLocation() : FVector::ZeroVector;
	const FBotTargetMemory* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (const TPair<TWeakObjectPtr<AActor>, FBotTargetMemory>& Pair : Memory)
	{
		const FBotTargetMemory& Entry = Pair.Value;
		if (!Entry.Actor.IsValid()) continue;
		// Visible enemies first (nearest), then remembered ones (most recently perceived)
		// ... somebody who cannot be hurt yet last of those
		const AShooterCharacter* Fresh = Cast<AShooterCharacter>(Entry.Actor.Get());
		const float Score = Entry.IsSeen()
			? FVector::DistSquared(MyLocation, Entry.Actor->GetActorLocation()) + (Fresh && Fresh->GetSpawnProtectionLeft() > 0.f ? 1.e11f : 0.f)
			: 1.e12f + (100000.f - Entry.LastPerceivedTime);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = &Entry;
		}
	}
	if (Best == nullptr) return false;
	OutTarget = *Best;
	OutTarget.bCurrentlyVisible = Best->IsSeen();
	if (IsDazzled()) OutTarget.bCurrentlyVisible = false;
	return true;
}

void AShooterAIController::Dazzle(float Power)
{
	if (Power < 0.12f || GetWorld() == nullptr) return;
	DazzledUntil = FMath::Max(DazzledUntil, GetWorld()->GetTimeSeconds() + 0.5f + 2.9f * Power);
	if (AShooterCharacter* Soldier = Cast<AShooterCharacter>(GetPawn()))
	{
		if (Soldier->GetCombatComponent()) Soldier->GetCombatComponent()->FireButtonPressed(false);
		Soldier->SetUsingBomb(false);
	}
	UE_LOG(LogTemp, Log, TEXT("[Flash] %s dazzled %.2f"), *GetNameSafe(GetPlayerState<APlayerState>()), Power);
}

void AShooterAIController::SetLookOverride(const FVector& Point, bool bExact)
{
	bHasLookOverride = true;
	bExactLook = bExact;
	LookOverridePoint = Point;
}

void AShooterAIController::ClearLookOverride()
{
	bHasLookOverride = false;
}

bool AShooterAIController::ChooseFocusPoint(FVector& OutPoint, EBotLook& OutKind) const
{
	OutKind = EBotLook::Ahead;
	if (bHasLookOverride)
	{
		OutKind = bExactLook ? EBotLook::Throw : EBotLook::Order;
		OutPoint = LookOverridePoint;
		return true;
	}
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	FBotTargetMemory Target;
	if (GetBestTarget(Target) && Target.Actor.IsValid() && Target.bCurrentlyVisible)
	{
		// Aim model point (chest / head plus error); exact chest if the model has not run yet
		OutKind = EBotLook::Enemy;
		OutPoint = (BotAim && BotAim->HasAimPoint()) ? BotAim->GetAimPoint() : Target.Actor->GetActorLocation() + FVector(0.f, 0.f, 40.f);
		return true;
	}

	// Turn toward the most recent gunshot / hit
	const bool bNoiseFresh = Now - LastNoiseTime < StimulusFocusTime;
	const bool bDamageFresh = Now - LastDamageTime < StimulusFocusTime;
	if (bNoiseFresh || bDamageFresh)
	{
		OutKind = bDamageFresh && (!bNoiseFresh || LastDamageTime >= LastNoiseTime) ? EBotLook::Hit : EBotLook::Noise;
		OutPoint = OutKind == EBotLook::Hit ? LastDamageLocation : LastNoiseLocation;
		return true;
	}

	// Look where a remembered enemy was last seen
	if (Target.Actor.IsValid())
	{
		OutKind = EBotLook::Memory;
		OutPoint = Target.LastKnownLocation;
		return true;
	}
	return false;
}

FRotator AShooterAIController::CalmLook(const FVector& Focus, const FRotator& AtFocus, float DeltaTime)
{
	const APawn* MyPawn = GetPawn();
	const float Now = GetWorld()->GetTimeSeconds();
	FRotator Look = AtFocus.GetNormalized();

	// The feet are on their way somewhere else: look where one runs. Straight after a hit a glance back is allowed
	const FVector Velocity = MyPawn->GetVelocity();
	const bool bJustHit = LookKind == EBotLook::Hit && Now - LastDamageTime < 0.9f;
	if (Velocity.SizeSquared2D() > FMath::Square(150.f) && !bJustHit)
	{
		const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Velocity.Rotation().Yaw, Look.Yaw));
		bLooksAhead = Off > (bLooksAhead ? 50.f : 75.f);
		if (bLooksAhead) return FRotator(0.f, Velocity.Rotation().Yaw, 0.f);
	}
	else bLooksAhead = false;
	if (LookKind == EBotLook::Enemy) return Look;

	const FVector Eye = MyPawn->GetPawnViewLocation();
	const float Flat = FVector::Dist2D(Eye, Focus);
	if (Flat < 80.f) Look.Yaw = GetControlRotation().Yaw;   // right above or below: no spinning on the spot

	// Up or down only as far as there is something to see there. A noise on the floor above is not a reason to stare at the ceiling
	if (Now >= NextHiddenCheck || FVector::DistSquared(Focus, HiddenCheckedAt) > 100.f * 100.f)
	{
		NextHiddenCheck = Now + 0.25f;
		HiddenCheckedAt = Focus;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BotCalmLook), false, MyPawn);
		bFocusHidden = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Focus, ECC_Visibility, Params) && FVector::DistSquared(Hit.ImpactPoint, Focus) > 250.f * 250.f;
	}
	const float Reach = bFocusHidden ? 0.f : 30.f * FMath::SmoothStep(150.f, 600.f, Flat);
	Look.Pitch = FMath::Clamp(Look.Pitch, -Reach, Reach);
	return Look;
}

void AShooterAIController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	APawn* MyPawn = GetPawn();
	if (MyPawn == nullptr) return;

	const FRotator Current = GetControlRotation();
	FRotator Desired = Current;
	FVector Focus;
	LookThroughSmoke();
	if (BotAim)
	{
		FBotTargetMemory BestTarget;
		const bool bVisible = GetBestTarget(BestTarget) && BestTarget.bCurrentlyVisible && BestTarget.Actor.IsValid();
		BotAim->UpdateAim(DeltaTime, bVisible ? BestTarget.Actor.Get() : nullptr);
	}
	bHasFocus = ChooseFocusPoint(Focus, LookKind);
	if (bHasFocus)
	{
		// What is remembered is the middle of a body: look at the chest, not down at the belt
		const bool bRemembered = LookKind == EBotLook::Noise || LookKind == EBotLook::Hit || LookKind == EBotLook::Memory;
		if (bRemembered && BotLooks::IsCalm()) Focus.Z += 40.f;
		CachedFocusPoint = Focus;
		Desired = (Focus - MyPawn->GetPawnViewLocation()).Rotation();
		// Somebody in view is aimed at, except on the run to cover, where nobody shoots: backwards one cannot even sprint
		const bool bFlees = LookKind == EBotLook::Enemy && BotBrain && BotBrain->IsRunningToCover();
		if (BotLooks::IsCalm() && LookKind != EBotLook::Throw && (LookKind != EBotLook::Enemy || bFlees)) Desired = CalmLook(Focus, Desired, DeltaTime);
	}
	else
	{
		// Nothing to look at: face where we are moving, level
		const FVector Velocity = MyPawn->GetVelocity();
		if (Velocity.SizeSquared2D() > 100.f)
		{
			Desired.Yaw = Velocity.Rotation().Yaw;
		}
		Desired.Pitch = 0.f;
	}
	Desired.Roll = 0.f;

	FRotator NewRotation = FMath::RInterpConstantTo(Current, Desired, DeltaTime, TurnRate);
	NewRotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(NewRotation.Pitch), -89.f, 89.f);
	NewRotation.Roll = 0.f;
	SetControlRotation(NewRotation);
	if (bUpdatePawn)
	{
		MyPawn->FaceRotation(NewRotation, DeltaTime);
	}
}

FVector AShooterAIController::GetBotAimPoint() const
{
	if (bHasFocus)
	{
		return CachedFocusPoint;
	}
	const APawn* MyPawn = GetPawn();
	const FVector Eye = MyPawn ? MyPawn->GetPawnViewLocation() : FVector::ZeroVector;
	return Eye + GetControlRotation().Vector() * 10000.f;
}
