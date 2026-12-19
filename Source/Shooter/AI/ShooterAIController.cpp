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
		const bool bStillVisible = Entry.bCurrentlyVisible;
		if (Enemy == nullptr || Enemy->IsElimed() || (!bStillVisible && Now - Entry.LastPerceivedTime > MemoryTimeout))
		{
			It.RemoveCurrent();
		}
	}
}

TArray<FBotTargetMemory> AShooterAIController::GetTargetMemory() const
{
	TArray<FBotTargetMemory> Out;
	Memory.GenerateValueArray(Out);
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
		const float Score = Entry.bCurrentlyVisible
			? FVector::DistSquared(MyLocation, Entry.Actor->GetActorLocation())
			: 1.e12f + (100000.f - Entry.LastPerceivedTime);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = &Entry;
		}
	}
	if (Best == nullptr) return false;
	OutTarget = *Best;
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

void AShooterAIController::SetLookOverride(const FVector& Point)
{
	bHasLookOverride = true;
	LookOverridePoint = Point;
}

void AShooterAIController::ClearLookOverride()
{
	bHasLookOverride = false;
}

bool AShooterAIController::ChooseFocusPoint(FVector& OutPoint) const
{
	if (bHasLookOverride)
	{
		OutPoint = LookOverridePoint;
		return true;
	}
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	FBotTargetMemory Target;
	if (GetBestTarget(Target) && Target.Actor.IsValid() && Target.bCurrentlyVisible)
	{
		// Aim model point (chest / head plus error); exact chest if the model has not run yet
		OutPoint = (BotAim && BotAim->HasAimPoint()) ? BotAim->GetAimPoint() : Target.Actor->GetActorLocation() + FVector(0.f, 0.f, 40.f);
		return true;
	}

	// Turn toward the most recent gunshot / hit
	const bool bNoiseFresh = Now - LastNoiseTime < StimulusFocusTime;
	const bool bDamageFresh = Now - LastDamageTime < StimulusFocusTime;
	if (bNoiseFresh || bDamageFresh)
	{
		OutPoint = (bDamageFresh && (!bNoiseFresh || LastDamageTime >= LastNoiseTime)) ? LastDamageLocation : LastNoiseLocation;
		return true;
	}

	// Look where a remembered enemy was last seen
	if (Target.Actor.IsValid())
	{
		OutPoint = Target.LastKnownLocation;
		return true;
	}
	return false;
}

void AShooterAIController::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	APawn* MyPawn = GetPawn();
	if (MyPawn == nullptr) return;

	const FRotator Current = GetControlRotation();
	FRotator Desired = Current;
	FVector Focus;
	if (BotAim)
	{
		FBotTargetMemory BestTarget;
		const bool bVisible = GetBestTarget(BestTarget) && BestTarget.bCurrentlyVisible && BestTarget.Actor.IsValid();
		BotAim->UpdateAim(DeltaTime, bVisible ? BestTarget.Actor.Get() : nullptr);
	}
	bHasFocus = ChooseFocusPoint(Focus);
	if (bHasFocus)
	{
		CachedFocusPoint = Focus;
		Desired = (Focus - MyPawn->GetPawnViewLocation()).Rotation();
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
