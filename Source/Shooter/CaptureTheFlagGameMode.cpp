// Fill out your copyright notice in the Description page of Project Settings.


#include "CaptureTheFlagGameMode.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "EngineUtils.h"
#include "Shooter/Flag.h"
#include "Shooter/CaptureTheFlag/FlagZone.h"
#include "Shooter/GameState/ShooterGameState.h"

EBotMatchMode ACaptureTheFlagGameMode::GetMode() const { return EBotMatchMode::CaptureTheFlag; }

void ACaptureTheFlagGameMode::PlayerEliminated(AShooterCharacter* ElimedCharacter, AController* VictemController, AController* AttackerController)
{
	AShooterGameMode::PlayerEliminated(ElimedCharacter, VictemController, AttackerController);

}

void ACaptureTheFlagGameMode::Logout(AController* Exiting)
{
	// A leaving carrier must not take the flag with them: send any flag they own back to its base
	// GetPawn() may already be null here, so also match carriers whose controller is Exiting or already gone
	APawn* ExitingPawn = Exiting ? Exiting->GetPawn() : nullptr;
	if (Exiting && GetWorld())
	{
		for (TActorIterator<AFlag> It(GetWorld()); It; ++It)
		{
			AFlag* Flag = *It;
			if (Flag == nullptr) continue;
			APawn* FlagOwnerPawn = Cast<APawn>(Flag->GetOwner());
			if (FlagOwnerPawn == nullptr) continue;
			AController* OwnerController = FlagOwnerPawn->GetController();
			// Match the leaving player only; the controller-less branch is a fallback for when the pawn is already gone
			if (FlagOwnerPawn == ExitingPawn || OwnerController == Exiting || (ExitingPawn == nullptr && OwnerController == nullptr))
			{
				Flag->ResetFlag();
			}
		}
	}
	Super::Logout(Exiting);
}

void ACaptureTheFlagGameMode::FlagCaptured(AFlag* Flag, AFlagZone* Zone)
{
	if (Flag == nullptr || Zone == nullptr) return;
	bool bValidCapture = Flag->GetTeam() != Zone->Team;
	AShooterGameState* BGameState = Cast<AShooterGameState>(GameState);
	if (bValidCapture && BGameState)
	{
		if (Zone->Team == ETeam::ET_GreenTeam)
		{
			BGameState->GreenTeamScores();
		}
		if (Zone->Team == ETeam::ET_GreyTeam)
		{
			BGameState->GreyTeamScores();
		}
	}
}
