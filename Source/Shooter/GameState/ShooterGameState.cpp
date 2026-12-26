// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterGameState.h"
#include "Net/UnrealNetwork.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/ShooterGameMode.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"

void AShooterGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShooterGameState, TopScoringPlayers);
	DOREPLIFETIME(AShooterGameState, GreenTeamScore);
	DOREPLIFETIME(AShooterGameState, GreyTeamScore);
	DOREPLIFETIME(AShooterGameState, Search);
	DOREPLIFETIME(AShooterGameState, Bomb);
	DOREPLIFETIME(AShooterGameState, RoundMvp);
	DOREPLIFETIME(AShooterGameState, MatchMvp);
}

void AShooterGameState::ReceivedGameModeClass()
{
	Super::ReceivedGameModeClass();
	if (HasAuthority()) return;
	if (const AShooterGameMode* Rules = GameModeClass ? Cast<AShooterGameMode>(GameModeClass->GetDefaultObject()) : nullptr) AShooterGameMode::KeepOwnThings(GetWorld(), Rules->GetMode());
}

void AShooterGameState::SetSearch(const FSearchRound& New)
{
	const FSearchRound Old = Search;
	Search = New;
	OnRep_Search(Old);
	if (Old.Phase != New.Phase) ForceNetUpdate();
}

void AShooterGameState::OnRep_Search(FSearchRound Old)
{
	AShooterPlayerController* Player = Cast<AShooterPlayerController>(GetWorld()->GetFirstPlayerController());
	if (Player && Player->IsLocalController()) Player->OnSearchChanged(Old, Search);
}

void AShooterGameState::UpdateTopScore(AShooterPlayerState* ScoringPlayer)
{
	if (TopScoringPlayers.Num() == 0)
	{
		TopScoringPlayers.Add(ScoringPlayer);
		TopScore = ScoringPlayer->GetScore();
	}
	else if(ScoringPlayer->GetScore() == TopScore)
	{
		TopScoringPlayers.AddUnique(ScoringPlayer);
	}
	else if (ScoringPlayer->GetScore() > TopScore)
	{
		TopScoringPlayers.Empty();
		TopScoringPlayers.AddUnique(ScoringPlayer);
		TopScore = ScoringPlayer->GetScore();

	}

}

void AShooterGameState::RecomputeTopScore(AShooterPlayerState* ExcludedPlayer)
{
	if (!HasAuthority()) return;
	TopScoringPlayers.Empty();
	TopScore = 0.f;
	for (APlayerState* PS : PlayerArray)
	{
		AShooterPlayerState* ShooterPS = Cast<AShooterPlayerState>(PS);
		if (ShooterPS == nullptr || ShooterPS == ExcludedPlayer) continue;
		const float PlayerScore = ShooterPS->GetScore();
		if (TopScoringPlayers.Num() == 0 || PlayerScore > TopScore)
		{
			TopScoringPlayers.Empty();
			TopScoringPlayers.Add(ShooterPS);
			TopScore = PlayerScore;
		}
		else if (PlayerScore == TopScore)
		{
			TopScoringPlayers.Add(ShooterPS);
		}
	}
	// Nobody has scored: no winner (matches UpdateTopScore, which only ever adds scorers)
	if (TopScore <= 0.f)
	{
		TopScoringPlayers.Empty();
		TopScore = 0.f;
	}
}

void AShooterGameState::GreenTeamScores()
{
	GreenTeamScore++;

	AShooterPlayerController* ShooterPlayer = Cast<AShooterPlayerController>(GetWorld()->GetFirstPlayerController());
	if (ShooterPlayer)
	{
		ShooterPlayer->SetHudGreenTeamScore(GreenTeamScore);
	}
}

void AShooterGameState::GreyTeamScores()
{
	GreyTeamScore++;

	AShooterPlayerController* ShooterPlayer = Cast<AShooterPlayerController>(GetWorld()->GetFirstPlayerController());
	if (ShooterPlayer)
	{
		ShooterPlayer->SetHudGreyTeamScore(GreyTeamScore);
	}
}

void AShooterGameState::OnRep_GreenTeamScore()
{
	AShooterPlayerController* ShooterPlayer = Cast<AShooterPlayerController>(GetWorld()->GetFirstPlayerController());
	if (ShooterPlayer)
	{
		ShooterPlayer->SetHudGreenTeamScore(GreenTeamScore);
	}
}

void AShooterGameState::OnRep_GreyTeamScore()
{
	AShooterPlayerController* ShooterPlayer = Cast<AShooterPlayerController>(GetWorld()->GetFirstPlayerController());
	if (ShooterPlayer)
	{
		ShooterPlayer->SetHudGreyTeamScore(GreyTeamScore);
	}
}
