// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterPlayerState.h"

#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterHud.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/Levels/LevelGuns.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameState.h"
#include "Net/UnrealNetwork.h"

void AShooterPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShooterPlayerState, Deaths);
	DOREPLIFETIME(AShooterPlayerState, DamageDealt);
	DOREPLIFETIME(AShooterPlayerState, GunDamage);
	DOREPLIFETIME(AShooterPlayerState, Worth);
	DOREPLIFETIME(AShooterPlayerState, Assists);
	DOREPLIFETIME(AShooterPlayerState, KillsLost);
	DOREPLIFETIME(AShooterPlayerState, Plants);
	DOREPLIFETIME(AShooterPlayerState, Defuses);
	DOREPLIFETIME(AShooterPlayerState, MvpStars);
	DOREPLIFETIME(AShooterPlayerState, bDown);
	DOREPLIFETIME(AShooterPlayerState, bIsHost);
	DOREPLIFETIME(AShooterPlayerState, bPickedSide);
	DOREPLIFETIME(AShooterPlayerState, bChangesSide);
	DOREPLIFETIME_CONDITION(AShooterPlayerState, NextSideChange, COND_OwnerOnly);
	DOREPLIFETIME(AShooterPlayerState, Team);
}

void AShooterPlayerState::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (HasAuthority()) OnPawnSet.AddUniqueDynamic(this, &AShooterPlayerState::OnSoldierSet);
}

void AShooterPlayerState::OnSoldierSet(APlayerState* Player, APawn* NewPawn, APawn* OldPawn)
{
	const AShooterCharacter* Soldier = Cast<AShooterCharacter>(NewPawn);
	if (Soldier && !Soldier->IsElimed()) SetDown(false);
}

void AShooterPlayerState::SetDown(bool bNew)
{
	if (!HasAuthority() || bDown == bNew) return;
	bDown = bNew;
	ForceNetUpdate();   // otherwise up to a second late
}

void AShooterPlayerState::Reset()
{
	Super::Reset();   // the engine does it with the kills on the way to the next match
	Assists = 0;
	KillsLost = 0;
	Streak = 0;
	KilledBy = nullptr;
	Plants = Defuses = 0;
	MvpStars = 0;
	Mvp = FMvpTally();
	bDown = false;
	bChangesSide = false;
	NextSideChange = 0.f;
	Hurt.Reset();
}

void AShooterPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);
	// Like the kills: they are still there for somebody who lost the connection and comes back
	if (AShooterPlayerState* New = Cast<AShooterPlayerState>(PlayerState)) { New->Assists = Assists; New->KillsLost = KillsLost; New->Plants = Plants; New->Defuses = Defuses; New->MvpStars = MvpStars; New->Mvp = Mvp; }
}

void AShooterPlayerState::AddDamageDealt(float Amount, const AShooterPlayerState* To, uint8 Gun)
{
	if (!HasAuthority() || Amount <= 0.f) return;
	DamageDealt += Amount;
	if (To == nullptr) return;
	const AGameState* State = GetWorld()->GetGameState<AGameState>();
	if (Gun != LevelGuns::NotCounted && !IsABot() && State && State->GetMatchState() == MatchState::InProgress)
	{
		FGunDamage* With = GunDamage.FindByPredicate([&](const FGunDamage& Each) { return Each.Gun == Gun && Each.Worth == To->Worth; });
		if (With == nullptr) { With = &GunDamage.AddDefaulted_GetRef(); With->Gun = Gun; With->Worth = To->Worth; }
		With->Amount += Amount;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	Hurt.RemoveAll([Now](const FHurt& Each) { return Now - Each.Time > AssistSeconds || !Each.Whom.IsValid(); });
	FHurt& New = Hurt.AddDefaulted_GetRef();
	New.Whom = To;
	New.Amount = Amount;
	New.Time = Now;
}

float AShooterPlayerState::GetHurtLately(const AShooterPlayerState* Whom) const
{
	const float Now = GetWorld()->GetTimeSeconds();
	float Sum = 0.f;
	for (const FHurt& Each : Hurt) if (Each.Whom == Whom && Now - Each.Time <= AssistSeconds) Sum += Each.Amount;
	return Sum;
}

void AShooterPlayerState::ForgetHurt(const AShooterPlayerState* Whom)
{
	Hurt.RemoveAll([Whom](const FHurt& Each) { return Each.Whom == Whom; });
}

void AShooterPlayerState::AddAssist(AShooterPlayerState* Victim)
{
	if (!HasAuthority()) return;
	++Assists;
	SearchMvp::Assist(this);
	ForceNetUpdate();
	UE_LOG(LogTemp, Log, TEXT("[Assist] %s helped with %s, %d now"), *GetPlayerName(), Victim ? *Victim->GetPlayerName() : TEXT("?"), Assists);
	if (!IsABot()) ClientAssist(Victim);
}

void AShooterPlayerState::ClientAssist_Implementation(AShooterPlayerState* Victim)
{
	const APlayerController* Mine = GetPlayerController();
	AShooterHud* Hud = Mine && Mine->IsLocalController() ? Cast<AShooterHud>(Mine->GetHUD()) : nullptr;
	if (Hud && Victim) Hud->AddAssist(Victim->GetPlayerName());
}
void AShooterPlayerState::OnRep_Score()
{
	Super::OnRep_Score();
	Character = Character == nullptr ? Cast<AShooterCharacter>(GetPawn()) : Character;
	if (Character)
	{
		Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
		if (Controller)
		{
			Controller->SetHudScore(GetScore());
		}
	}
}
void AShooterPlayerState::OnRep_Deaths()
{
	Character = Character == nullptr ? Cast<AShooterCharacter>(GetPawn()) : Character;
	if (Character)
	{
		Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
		if (Controller)
		{
			Controller->SetHudDeaths(Deaths);
		}
	}
}
void AShooterPlayerState::AddToDeaths(int32 DeathsAmount)
{
	Deaths += DeathsAmount;
	Character = Character == nullptr ? Cast<AShooterCharacter>(GetPawn()) : Character;
	if (Character)
	{
		Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
		if (Controller)
		{
			Controller->SetHudDeaths(Deaths);
		}
	}
}
void AShooterPlayerState::LoseKill()
{
	if (!HasAuthority() || GetScore() < 1.f) return;
	++KillsLost;
	AddToScore(-1.f);
	ForceNetUpdate();   // both numbers together
}

void AShooterPlayerState::AddToScore(float ScoreAmount)
{
	SetScore(GetScore() + ScoreAmount);
	Character = Character == nullptr ? Cast<AShooterCharacter>(GetPawn()) : Character;
	if (Character)
	{
		Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
		if (Controller)
		{
			Controller->SetHudScore(GetScore());
		}
	}
}

void AShooterPlayerState::SetTeam(ETeam TeamToSet)
{
	Team = TeamToSet;

	AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(GetPawn());
	if (ShooterCharacter)
	{
		ShooterCharacter->SetTeamColor(Team);
		ShooterCharacter->CheckSidePistol();
	}
}
void AShooterPlayerState::OnRep_Team()
{
	AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(GetPawn());
	if (ShooterCharacter)
	{
		ShooterCharacter->SetTeamColor(Team);
	}
}