#include "Bomb.h"
#include "BombBlast.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "BombSite.h"
#include "SearchGameMode.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

#include "Perception/AISense_Hearing.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/ShooterCharacter.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Shooter/Props/SmashProps.h"
#include "NavigationSystem.h"
#include "Components/CapsuleComponent.h"

ABomb::ABomb()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(20.f);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetReceivesDecals(false);   // the site letters under it
	Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(Mesh);
	Lamp->SetRelativeLocation(FVector(0.f, 0.f, 30.f));
	Lamp->SetLightColor(FLinearColor(1.f, 0.04f, 0.02f));
	Lamp->SetAttenuationRadius(420.f);
	Lamp->SetIntensity(0.f);
	Lamp->SetCastShadows(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Pack(TEXT("/Game/MilitaryPolygon/Models/SM_Prop_C4_01_SM_Prop_C4_01"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Game/BluePrints/Search/MI_Bomb"));

	static ConstructorHelpers::FObjectFinder<USoundBase> Beep(TEXT("/Game/Sound/Interface/SW_Bomb_Beep"));
	if (Pack.Succeeded()) Mesh->SetStaticMesh(Pack.Object);
	if (Paint.Succeeded()) Mesh->SetMaterial(0, Paint.Object);

	BeepSound = Beep.Object;
}

void ABomb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABomb, State);
	DOREPLIFETIME(ABomb, Carrier);
	DOREPLIFETIME(ABomb, User);
	DOREPLIFETIME(ABomb, UseStart);
	DOREPLIFETIME(ABomb, UseLength);
	DOREPLIFETIME(ABomb, Site);
	DOREPLIFETIME(ABomb, Ground);
}

ABombBlast* ABomb::Fx()
{
	if (!IsValid(BlastFx) && GetNetMode() != NM_DedicatedServer && !IsActorBeingDestroyed())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		BlastFx = GetWorld()->SpawnActor<ABombBlast>(Params);
	}
	return BlastFx;
}

void ABomb::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(BlastFx)) BlastFx->Destroy();
	Super::EndPlay(Reason);
}

ABomb* ABomb::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const AShooterGameState* GS = World ? World->GetGameState<AShooterGameState>() : nullptr;
	return GS && IsValid(GS->Bomb) ? GS->Bomb.Get() : nullptr;
}

ASearchGameMode* ABomb::Mode() const { return GetWorld() ? GetWorld()->GetAuthGameMode<ASearchGameMode>() : nullptr; }

float ABomb::ServerTime() const
{
	if (HasAuthority()) return GetWorld()->GetTimeSeconds();
	AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetWorld()->GetFirstPlayerController());
	return PC ? PC->GetServerTime() : GetWorld()->GetTimeSeconds();
}

float ABomb::GetUseShare() const { return User ? FMath::Clamp((ServerTime() - UseStart) / FMath::Max(UseLength, 0.1f), 0.f, 1.f) : 0.f; }

EBombUse ABomb::WhatCanDo(const AShooterCharacter* Who) const
{
	const AShooterGameState* GS = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	if (GS == nullptr || !IsValid(Who) || Who->IsElimed() || Who->getDisabledGameplay() || Who->GetCharacterMovement()->IsFalling()) return EBombUse::None;
	if (IsValid(User) && User != Who && !User->IsElimed()) return EBombUse::None;   // one pair of hands at a time
	const ESearchPhase Phase = GS->Search.Phase;
	if (Phase == ESearchPhase::Live && State == EBombState::Carried && Carrier == Who)
	{
		for (TActorIterator<ABombSite> It(GetWorld()); It; ++It) if (It->Contains(Who->GetActorLocation())) return EBombUse::Plant;
	}
	if (Phase == ESearchPhase::Planted && State == EBombState::Planted && const_cast<AShooterCharacter*>(Who)->GetTeam() == AShooterGameState::Defenders
		&& FVector::DistSquared(Who->GetActorLocation() - FVector(0.f, 0.f, 80.f), Ground) < FMath::Square(DefuseReach)) return EBombUse::Defuse;
	return EBombUse::None;
}

void ABomb::SetState(EBombState New, AShooterCharacter* NewCarrier)
{
	State = New;
	Carrier = NewCarrier;
	User = nullptr;
	ForceNetUpdate();
	OnRep_State();
}

void ABomb::GiveTo(AShooterCharacter* Who)
{
	if (!HasAuthority() || !IsValid(Who)) return;
	LastSeen = Who->GetActorLocation();
	SetState(EBombState::Carried, Who);
	UE_LOG(LogTemp, Log, TEXT("[Search] bomb with %s"), Who->GetPlayerState() ? *Who->GetPlayerState()->GetPlayerName() : TEXT("?"));
}

void ABomb::PutDown(const FVector& From)
{
	FHitResult Hit;
	FCollisionQueryParams Params(NAME_None, true, this);
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) Params.AddIgnoredActor(*It);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0.f, 0.f, 3000.f), ECC_Visibility, Params);
	Ground = bHit ? Hit.ImpactPoint : From - FVector(0.f, 0.f, 80.f);

	// Dropped straight down it could land on a box or a ledge that bots walk beside but never reach, and the last attacker
	// stood next to it till the time ran out. It goes on the walkable floor close by instead
	if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation OnNav;
		if (Nav->ProjectPointToNavigation(Ground, OnNav, FVector(300.f, 300.f, 250.f)) && FVector::Dist2D(OnNav.Location, Ground) < 320.f)
		{
			FHitResult Floor;
			const FVector Above = OnNav.Location + FVector(0.f, 0.f, 60.f);
			const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, Above, Above - FVector(0.f, 0.f, 200.f), ECC_Visibility, Params);
			const FVector Before = Ground;
			Ground = bFloor ? Floor.ImpactPoint : OnNav.Location;
			if (FVector::Dist(Before, Ground) > 30.f) UE_LOG(LogTemp, Log, TEXT("[Search] bomb moved from %s to the floor at %s"), *Before.ToCompactString(), *Ground.ToCompactString());
		}
	}
}

void ABomb::OnRep_State()
{
	// On the back of whoever has it, otherwise on the ground
	if (State == EBombState::Carried && IsValid(Carrier) && User != Carrier)
	{
		AttachToComponent(Carrier->GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("spine_03"));
		SetActorRelativeLocation(FVector(2.f, -17.f, 0.f));
		SetActorRelativeRotation(FRotator(0.f, 0.f, 90.f));
		Mesh->SetWorldScale3D(FVector(0.62f));
		// The own back is never in the own first-person view
		Mesh->SetOwnerNoSee(false);
	}
	else
	{
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		SetActorLocationAndRotation(Ground, FRotator(0.f, 35.f, 0.f));
		Mesh->SetWorldScale3D(FVector(0.85f));
	}
	SetActorHiddenInGame(State == EBombState::Exploded);
	if (State != Shown)
	{
		Shown = State;
		BeepWait = 0.f;
		ABombBlast* Seen = Fx();
		if (State == EBombState::Exploded)
		{
			// Known only since it went off: this player has just joined and finds what is left of it
			const float Late = HasActorBegunPlay() || HasAuthority() ? 0.f : 3.f;
			BlastAge = Late;
			Smashed = Late * WaveSpeed;
			if (Seen) Seen->Go(Ground, Late);
		}
		else if (Seen && State == EBombState::Planted) Seen->Arm(Ground);
		if (Seen && bHushed && State != EBombState::Exploded) Seen->Hush(false);
		bHushed = false;
	}
}

void ABomb::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (HasAuthority()) UpdateServer();

	if (State == EBombState::Exploded)
	{
		BlastAge += DeltaTime;
		const float Front = BlastAge * WaveSpeed;
		if (HasAuthority() && Front - DeltaTime * WaveSpeed < KillReach) Strike(FMath::Min(Front, KillReach));
		// Things break as it comes by, a ring at a time
		if (Smashed < KillReach && Front - Smashed > 350.f)
		{
			ASmashProps::Blast(this, FVector(Ground) + FVector(0.f, 0.f, 60.f), KillReach, Smashed, Front);
			Smashed = Front;
		}
		return;
	}

	// The lamp blinks and the beeps come quicker as the time runs out
	const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
	LampGlow = FMath::Max(0.f, LampGlow - DeltaTime * 7.f);
	if (State == EBombState::Planted && GS && GS->Search.Phase == ESearchPhase::Planted)
	{
		const float Left = FMath::Max(0.f, GS->Search.PhaseEnd - ServerTime());
		if (Left < 1.32f && !bHushed)
		{
			bHushed = true;
			if (ABombBlast* Seen = Fx()) Seen->Hush(true);
		}
		BeepWait -= DeltaTime;
		if (Left < 1.f)
		{
			// It has made up its mind: no more beeps, the light swells and stays
			const float Rise = FMath::Square(1.f - Left);
			LampGlow = 1.2f + 14.f * Rise * (0.8f + 0.2f * FMath::Sin(Left * 90.f));
			Lamp->SetAttenuationRadius(420.f + 900.f * Rise);
		}
		else if (BeepWait <= 0.f)
		{
			BeepWait = FMath::Clamp(Left / 45.f, 0.09f, 1.f);
			LampGlow = 1.f;
			if (BeepSound && GetNetMode() != NM_DedicatedServer)
			{
				if (BeepReach == nullptr) BeepReach = Reach(4200.f);
				UGameplayStatics::PlaySoundAtLocation(this, BeepSound, Ground + FVector(0.f, 0.f, 20.f), 0.9f, Left < 10.f ? 1.12f : 1.f, 0.f, BeepReach);
			}
		}
	}
	else if (State == EBombState::Dropped) LampGlow = FMath::Max(LampGlow, 0.35f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * 4.f));
	// Somebody is typing on it
	if (IsValid(User))
	{
		KeyWait -= DeltaTime;
		if (KeyWait <= 0.f)
		{
			KeyWait = FMath::FRandRange(0.24f, 0.46f);
			LampGlow = FMath::Max(LampGlow, 0.6f);
			if (KeyReach == nullptr) KeyReach = Reach(1500.f);
			if (BeepSound && GetNetMode() != NM_DedicatedServer) UGameplayStatics::PlaySoundAtLocation(this, BeepSound, GetActorLocation(), 0.3f, State == EBombState::Planted ? 1.5f : 1.75f, 0.f, KeyReach);
		}
	}
	else KeyWait = 0.35f;
	Lamp->SetIntensity(LampGlow * 1300.f);
}

USoundAttenuation* ABomb::Reach(float Far)
{
	USoundAttenuation* New = NewObject<USoundAttenuation>(this);
	New->Attenuation.AttenuationShapeExtents = FVector(350.f);
	New->Attenuation.FalloffDistance = Far;
	New->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	return New;
}

void ABomb::UpdateServer()
{
	ASearchGameMode* Game = Mode();
	if (Game == nullptr) return;
	const float Now = GetWorld()->GetTimeSeconds();

	// Won or lost without it: then it stays as it is
	if (const AShooterGameState* Rounds = GetWorld()->GetGameState<AShooterGameState>(); State == EBombState::Planted && Rounds && Rounds->Search.Phase == ESearchPhase::Planted && Now >= Game->GetPhaseEnd()) { Explode(); return; }
	if (State == EBombState::Carried)
	{
		if (!IsValid(Carrier) || Carrier->IsElimed() || Carrier->GetController() == nullptr)
		{
			PutDown(LastSeen);
			SetState(EBombState::Dropped);
			Game->OnBombDropped();
			return;
		}
		LastSeen = Carrier->GetActorLocation();
		const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
		const FRotator Aim = Carrier->GetBaseAimRotation();
		if (GS == nullptr || GS->Search.Phase != ESearchPhase::Live || User || FVector::DistSquared(LastSeen, IdleAt) > FMath::Square(120.f) || !Aim.Equals(IdleLook, 2.f))
		{
			IdleAt = LastSeen;
			IdleLook = Aim;
			IdleSince = Now;
		}
		else if (Now - IdleSince > IdleSeconds)
		{
			Sleeper = Carrier;
			PutDown(LastSeen + Carrier->GetActorForwardVector() * 70.f);
			SetState(EBombState::Dropped);
			Game->OnBombDropped();
			return;
		}
	}
	if (Sleeper.IsValid() && Sleeper->GetVelocity().SizeSquared2D() > FMath::Square(100.f)) Sleeper.Reset();
	if (State == EBombState::Dropped && bCanPickUp)
	{
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Sleeper.Get() || It->IsElimed() || It->GetTeam() != AShooterGameState::Attackers) continue;
			if (Now < PlayersFirstUntil && !It->IsPlayerControlled()) continue;
			// Measured flat, with the height checked apart: on stairs the bomb lay a step above the last attacker,
			// 1 m away, and counted as out of reach; he stood beside it till the time ran out.
			// Bots stop 1.3 m short of where they go, so the reach is a bit more than that
			const FVector At = It->GetActorLocation();
			const float Feet = At.Z - It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			if (FVector::Dist2D(At, Ground) > PickUpReach || Ground.Z < Feet - 70.f || Ground.Z > Feet + 130.f) continue;
			GiveTo(*It);
			Game->OnBombTaken(*It);
			return;
		}
	}

	// Planting and defusing: whoever holds the key, one at a time
	if (User)
	{
		const EBombUse Use = IsValid(User) && User->IsUsingBomb() ? WhatCanDo(User) : EBombUse::None;
		// Whoever came running needs a moment to stand; the bomb goes down where they do
		const float Speed = IsValid(User) ? User->GetVelocity().Size2D() : 0.f;
		const bool bSettled = Now - UseStart > SettleSeconds;
		if (Use == EBombUse::Plant && !bLaid && (Speed < 60.f || bSettled)) LayForPlanting();
		if (Use == EBombUse::None || (bSettled && Speed > 180.f))
		{
			if (IsValid(User)) User->SetUsingBomb(false);
			User = nullptr;
			OnRep_State();   // back on the shoulders
			ForceNetUpdate();
			return;
		}
		// Two pressed it in the same moment: the other one gets up again
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (*It != User && It->IsUsingBomb()) It->SetUsingBomb(false);
		if (Now - UseStart < UseLength) return;
		AShooterCharacter* Who = User;
		Who->SetUsingBomb(false);
		if (Use == EBombUse::Plant)
		{
			for (TActorIterator<ABombSite> It(GetWorld()); It; ++It) if (It->Contains(Who->GetActorLocation())) Site = *It;
			SetState(EBombState::Planted);
			Game->OnBombPlanted(Who, Site);
		}
		else
		{
			SetState(EBombState::Defused);
			Game->OnBombDefused(Who);
		}
		return;
	}
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsUsingBomb()) continue;
		const EBombUse Use = WhatCanDo(*It);
		if (Use == EBombUse::None) { It->SetUsingBomb(false); continue; }
		User = *It;
		UseStart = Now;
		UseLength = Use == EBombUse::Plant ? PlantSeconds : Mode() && Mode()->HasKit(User) ? KitDefuseSeconds : DefuseSeconds;
		// It goes on the ground as soon as they stand and is armed there
		bLaid = false;
		if (Use == EBombUse::Plant && It->GetVelocity().SizeSquared2D() < FMath::Square(60.f)) LayForPlanting();
		ForceNetUpdate();
		UAISense_Hearing::ReportNoiseEvent(this, It->GetActorLocation(), 0.6f, *It, 0.f, TEXT("Bomb"));
		break;
	}
}

void ABomb::LayForPlanting()
{
	bLaid = true;
	PutDown(User->GetActorLocation() + User->GetActorForwardVector() * 38.f);
	OnRep_State();
	ForceNetUpdate();
}

void ABomb::Explode()
{
	SetState(EBombState::Exploded);
	if (ASearchGameMode* Game = Mode()) Game->OnBombExploded();
}

void ABomb::Strike(float Front)
{
	TArray<TPair<float, TWeakObjectPtr<AShooterCharacter>>> Reached;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const float Away = FVector::Dist(It->GetActorLocation(), Ground);
		if (!It->IsElimed() && Away < Front) Reached.Emplace(Away, *It);
	}
	Reached.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	// The blast takes no sides and nobody gets the kill
	for (const auto& Each : Reached)
	{
		AShooterCharacter* Who = Each.Value.Get();
		if (Who == nullptr || Who->IsElimed()) continue;
		TGuardValue<bool> Now(bStriking, true);
		UGameplayStatics::ApplyDamage(Who, 1000.f, nullptr, this, nullptr);
		UE_LOG(LogTemp, Log, TEXT("[Search] the blast reached %s after %.2f s at %.0f cm%s"), *Who->GetName(), BlastAge, Each.Key, Who->IsElimed() ? TEXT("") : TEXT(", still standing"));
	}
}

#if !UE_BUILD_SHIPPING
void ABomb::TestPlant(const FVector& Where)
{
	PutDown(Where);
	SetState(EBombState::Planted);
	if (ASearchGameMode* Game = Mode()) Game->OnBombPlanted(nullptr, nullptr);
}
#endif
