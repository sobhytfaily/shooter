// Takes players out of a running match who do nothing at all, so that somebody else can have the place.
// The server counts. It knows a player is there from the way they walk and from a rare word of their machine that there was input:
// that covers looking around with a scope, reading the map and the menus. A machine that says nothing is counted out like an empty chair.

#include "ShooterPlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameSession.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/HUD/QuietNote.h"
#include "Shooter/HUD/ReturnToMainMenu.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterGameMode.h"
#include "TimerManager.h"

namespace IdleWatch
{
	constexpr float WarnAfter = 150.f;
	constexpr float OutAfter = 180.f;
	constexpr double TellEvery = 10.0;    // the most often a player's machine says that somebody is there
	constexpr float Grace = 6.f;          // to leave by itself; after that the server ends the connection
	constexpr float StickMoved = 0.05f;   // past the dead zone, which is already taken off; less may be a worn stick
	FString LeaveReason;                  // outlives the match

	float Limit(const TCHAR* Name, float Usual)
	{
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), Name, Usual);   // tests: -IdleWarn=8 -IdleOut=16
#endif
		return Usual;
	}
}

FString AShooterPlayerController::TakeLeaveReason()
{
	FString Reason = MoveTemp(IdleWatch::LeaveReason);
	IdleWatch::LeaveReason.Reset();
	return Reason;
}

UQuietNote* AShooterPlayerController::GetNote()
{
	if (!IsLocalController()) return nullptr;
	if (QuietNote == nullptr) QuietNote = CreateWidget<UQuietNote>(this, UQuietNote::StaticClass());
	if (QuietNote && !QuietNote->IsInViewport()) QuietNote->AddToViewport(120);   // over the pause menu as well
	return QuietNote;
}

// ------------------------------------------------------------ server

bool AShooterPlayerController::CountsAsIdle() const
{
	// Without its host the match is over, and nobody waits for the place of somebody who plays alone
	const AShooterGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : nullptr;
	if (Mode == nullptr || IsLocalController() || Mode->GetMatchState() != MatchState::InProgress || ARangeGameMode::Is(this)) return false;
	if (GetWorld()->GetNumPlayerControllers() < 2 || !const_cast<AShooterPlayerController*>(this)->HasClientLoadedCurrentWorld()) return false;
	const AShooterGameState* Rounds = GetWorld()->GetGameState<AShooterGameState>();
	if (Rounds && Rounds->IsSearch() && Rounds->Search.Phase != ESearchPhase::Live && Rounds->Search.Phase != ESearchPhase::Planted) return false;
	const AShooterCharacter* Me = Cast<AShooterCharacter>(GetPawn());
	return Me && !Me->IsElimed() && !Me->bDisableGameplay;
}

void AShooterPlayerController::WatchIdle()
{
	if (bIdleOut || IsLocalController()) return;
	static const float Warn = IdleWatch::Limit(TEXT("-IdleWarn="), IdleWatch::WarnAfter), Out = IdleWatch::Limit(TEXT("-IdleOut="), IdleWatch::OutAfter);
	if (!CountsAsIdle())
	{
		// The clock stands still. A warning goes away and comes back later with enough time to answer it
		if (bIdleWarned) ClientIdleWarning(0.f);
		bIdleWarned = false;
		IdleFor = FMath::Min(IdleFor, (Warn + Out) * 0.5f);
		return;
	}
	const UCharacterMovementComponent* Legs = CastChecked<ACharacter>(GetPawn())->GetCharacterMovement();
	if (Legs && !Legs->GetCurrentAcceleration().IsNearlyZero()) { ServerStillHere_Implementation(); return; }   // walks; not pushed, not falling
	IdleFor += 1.f;
	if (IdleFor >= Out)
	{
		bIdleOut = true;
		UE_LOG(LogTemp, Log, TEXT("[Idle] %s did nothing for %.0f s and leaves"), PlayerState ? *PlayerState->GetPlayerName() : TEXT("?"), IdleFor);
		ClientIdleLeave();
		// From here on like somebody who leaves through the menu
		if (AShooterGameMode* Mode = GetWorld()->GetAuthGameMode<AShooterGameMode>()) Mode->PlayerLeftGame(GetPlayerState<AShooterPlayerState>());
		GetWorldTimerManager().SetTimer(IdleTimer, FTimerDelegate::CreateWeakLambda(this, [this]
		{
			const AGameModeBase* Mode = GetWorld()->GetAuthGameMode();
			if (Mode && Mode->GameSession) Mode->GameSession->KickPlayer(this, FText::FromString(TEXT("Removed for inactivity")));
		}), IdleWatch::Grace, false);
	}
	else if (IdleFor >= Warn && !bIdleWarned)
	{
		bIdleWarned = true;
		UE_LOG(LogTemp, Log, TEXT("[Idle] %s did nothing for %.0f s"), PlayerState ? *PlayerState->GetPlayerName() : TEXT("?"), IdleFor);
		ClientIdleWarning(Out - IdleFor);
	}
}

void AShooterPlayerController::ServerStillHere_Implementation()
{
	if (bIdleOut) return;
	IdleFor = 0.f;
	if (!bIdleWarned) return;
	bIdleWarned = false;
	UE_LOG(LogTemp, Log, TEXT("[Idle] %s is back"), PlayerState ? *PlayerState->GetPlayerName() : TEXT("?"));
	ClientIdleWarning(0.f);
}

// ------------------------------------------------------------ the player's own machine

void AShooterPlayerController::UpdateIdle()
{
	if (HasAuthority()) return;   // the host is never taken out
	// Everything Windows hands to the game: keys, buttons and the mouse, in the match as in its menus. Not what happens in other windows
	if (FSlateApplication::IsInitialized()) LastInputAt = FMath::Max(LastInputAt, FSlateApplication::Get().GetLastUserInteractionTime());
	const double Now = FPlatformTime::Seconds();
	// Slate only counts a stick that is pushed half way
	for (const FKey& Stick : { EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY, EKeys::Gamepad_RightX, EKeys::Gamepad_RightY })
		if (FMath::Abs(GetInputAnalogKeyState(Stick)) > IdleWatch::StickMoved) LastInputAt = Now;
	if (LastInputAt <= ToldInputAt || (!bIdleWarning && Now - ToldInputAt < IdleWatch::TellEvery)) return;
	ToldInputAt = Now;
	ServerStillHere();
	if (bIdleWarning) ClientIdleWarning_Implementation(0.f);   // at once, not after the way to the server and back
}

void AShooterPlayerController::ClientIdleWarning_Implementation(float SecondsLeft)
{
	bIdleWarning = SecondsLeft > 0.f;
	if (!bIdleWarning) { if (QuietNote) QuietNote->Clear(); return; }
	if (UQuietNote* Note = GetNote()) Note->CountDown(TEXT("STILL THERE?"), TEXT("LEAVING THE MATCH IN"), SecondsLeft, ReturnToMainMenu && ReturnToMainMenu->IsInViewport());
}

void AShooterPlayerController::ClientIdleLeave_Implementation()
{
	bIdleWarning = false;
	if (QuietNote) QuietNote->Clear();
	IdleWatch::LeaveReason = TEXT("Removed for inactivity");
	if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(0.f, 1.f, 0.6f, FLinearColor::Black, false, true);
	FTimerHandle Soon;
	GetWorldTimerManager().SetTimer(Soon, this, &AShooterPlayerController::LeaveIdle, 0.7f, false);
}

void AShooterPlayerController::LeaveIdle()
{
	// The match goes on without us: nobody has to take over as its host. The session is let go when the menu has loaded
	if (UMultiplayerSessionsSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr) Sessions->ClearMigration();
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/StartGameMap")));
}
