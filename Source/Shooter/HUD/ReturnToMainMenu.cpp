#include "ReturnToMainMenu.h"
#include "HudPaint.h"
#include "MatchBoardWidget.h"
#include "SettingsWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameState.h"
#include "Kismet/GameplayStatics.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Loadout/PlayerGuns.h"
#include "Shooter/Loadout/WeaponsPage.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/TeamsGameMode.h"
#include "TimerManager.h"

namespace PauseMenu
{
	constexpr float RowHigh = 70.f, LineAt = 0.5f;   // the middle of all lines on the screen
	const FLinearColor Idle(1.f, 0.97f, 0.92f, 0.62f);
	const FLinearColor Dark(0.006f, 0.006f, 0.009f, 1.f);

	float Ease(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
	FLinearColor With(FLinearColor C, float Share) { C.A *= Share; return C; }
	FSlateFontInfo Face(const TCHAR* Cut, float Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(Cut, FMath::Max(1, FMath::RoundToInt(Size)));
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 0;
		return F;
	}
}

// ---------------------------------------------------------------- what there is

AShooterPlayerController* UReturnToMainMenu::Player() const { return Cast<AShooterPlayerController>(GetOwningPlayer()); }
const AShooterGameState* UReturnToMainMenu::Match() const { return GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr; }

AShooterCharacter* UReturnToMainMenu::Body() const
{
	AShooterCharacter* Me = GetOwningPlayer() ? Cast<AShooterCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
	return Me && !Me->IsElimed() ? Me : nullptr;
}

TArray<UReturnToMainMenu::ELine, TInlineAllocator<6>> UReturnToMainMenu::Lines() const
{
	TArray<ELine, TInlineAllocator<6>> Out;
	for (int32 i = 0; i < (int32)ELine::Num; ++i) if (IsOffered((ELine)i)) Out.Add((ELine)i);
	return Out;
}

bool UReturnToMainMenu::HasStage() const { return (WeaponsPage.IsValid() && WeaponsPage->HasStage()); }

bool UReturnToMainMenu::IsOffered(ELine Line) const
{
	if (Line == ELine::Team)
	{
		AShooterPlayerController* PC = Player();
		return PC && PC->IsTeamMatch() && PC->SideChoice == nullptr && ATeamsGameMode::CanChangeSide(Match(), PC->GetPlayerState<AShooterPlayerState>(), PC->GetServerTime()) != ESideChange::NotNow;
	}
	return true;
}

bool UReturnToMainMenu::IsReady(ELine Line) const
{
	if (bLeaving) return false;
	if (Line == ELine::Respawn) return Body() && Match() && Match()->GetMatchState() == MatchState::InProgress;
	if (Line != ELine::Team) return true;
	AShooterPlayerController* PC = Player();
	const ESideChange Can = PC ? ATeamsGameMode::CanChangeSide(Match(), PC->GetPlayerState<AShooterPlayerState>(), PC->GetServerTime()) : ESideChange::NotNow;
	return Can == ESideChange::Yes || Can == ESideChange::NextRound;
}

bool UReturnToMainMenu::NeedsASecond(ELine Line) const
{
	return Line == ELine::Leave || (Line == ELine::Respawn && Match() && Match()->IsSearch());
}

FString UReturnToMainMenu::NameOf(ELine Line) const
{
	switch (Line)
	{
	case ELine::Resume: return TEXT("RESUME");
	case ELine::Weapons: return TEXT("WEAPONS");
	case ELine::Settings: return TEXT("SETTINGS");
	case ELine::Team:
	{
		AShooterPlayerController* PC = Player();
		return PC && ATeamsGameMode::CanChangeSide(Match(), PC->GetPlayerState<AShooterPlayerState>(), PC->GetServerTime()) == ESideChange::NextRound ? TEXT("STAY ON THIS TEAM") : TEXT("CHANGE TEAM");
	}
	case ELine::Respawn: return TEXT("RESPAWN");
	default: return bLeaving ? TEXT("LEAVING...") : ARangeGameMode::Is(this) ? TEXT("LEAVE THE RANGE") : TEXT("LEAVE MATCH");
	}
}

FString UReturnToMainMenu::HintOf(ELine Line) const
{
	const bool bSearch = Match() && Match()->IsSearch(), bRange = ARangeGameMode::Is(this);
	if (bAsked && NeedsASecond(Line)) return Line == ELine::Leave ? TEXT("Press again to leave") : TEXT("Press again. You sit out this round");
	switch (Line)
	{
	case ELine::Resume: return FString();
	case ELine::Weapons: return bRange ? TEXT("") : bSearch ? TEXT("Changes apply next match") : TEXT("Changes apply when you respawn");
	case ELine::Settings: return TEXT("");
	case ELine::Team:
	{
		AShooterPlayerController* PC = Player();
		const AShooterPlayerState* Mine = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
		const ESideChange Can = ATeamsGameMode::CanChangeSide(Match(), Mine, PC ? PC->GetServerTime() : 0.f);
		return Can == ESideChange::NextRound ? FString(TEXT("Next round")) : Can == ESideChange::Soon && Mine ? FString::Printf(TEXT("Again in %d s"), FMath::CeilToInt(Mine->NextSideChange - PC->GetServerTime()))
			: Can == ESideChange::Uneven ? FString(TEXT("Teams would be uneven")) : bSearch ? FString(TEXT("Next round")) : FString(TEXT(""));
	}
	case ELine::Respawn: return !IsReady(Line) ? TEXT("Not available right now") : bSearch ? TEXT("You sit out this round") : TEXT("");
	default: return TEXT("");
	}
}

// ---------------------------------------------------------------- doing things

bool UReturnToMainMenu::Initialize()
{
	if (!Super::Initialize()) return false;
	if (WidgetTree && WidgetTree->RootWidget == nullptr)
	{
		Blur = WidgetTree->ConstructWidget<UBackgroundBlur>();
		Blur->SetBlurStrength(0.f);
		Blur->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = Blur;
	}
	return true;
}

void UReturnToMainMenu::MenuSetup()
{
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	AddToViewport(45);   // under the pages it opens
	Chosen = ELine::Resume;
	bAsked = bLeaving = bDestroyIssued = false;
	In = Away = 0.f;
	for (float& Each : Lit) Each = 0.f;
	Opened = FPlatformTime::Seconds();
	bWasOver = IsOver();
	if (APlayerController* PC = GetOwningPlayer()) PC->FlushPressedKeys();   // nobody runs on because the key was down when the menu came
	TakeInput();
	Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr;
	if (Sessions) Sessions->MultiplayerOnDestroySessionComplete.AddUniqueDynamic(this, &UReturnToMainMenu::OnDestroySession);
}

void UReturnToMainMenu::TakeInput()
{
	APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr) return;
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
}

void UReturnToMainMenu::MenuTearDown()
{
	// On the way out the server has let the body go already: without this menu nobody would finish it, and the player would stay behind dead
	if (bLeaving) return;
	if (SettingsPage.IsValid()) SettingsPage->RemoveFromParent();
	if (WeaponsPage.IsValid()) WeaponsPage->RemoveFromParent();
	RemoveFromParent();
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
	if (Sessions) Sessions->MultiplayerOnDestroySessionComplete.RemoveDynamic(this, &UReturnToMainMenu::OnDestroySession);
	UnbindLeftGame();
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(LeaveFallbackTimer);
}

bool UReturnToMainMenu::IsOver() const
{
	// The game has a state of its own for the pause after a match
	const FName State = Match() ? Match()->GetMatchState() : NAME_None;
	return !State.IsNone() && State != MatchState::EnteringMap && State != MatchState::WaitingToStart && State != MatchState::InProgress;
}

bool UReturnToMainMenu::IsAway() const
{
	return (WeaponsPage.IsValid() && WeaponsPage->IsInViewport()) || (SettingsPage.IsValid() && SettingsPage->IsInViewport());
}

void UReturnToMainMenu::Pick(ELine Line)
{
	if (Line == Chosen) return;
	Chosen = Line;
	bAsked = false;
}

void UReturnToMainMenu::Move(int32 Step)
{
	const auto All = Lines();
	Pick(All[(FMath::Max(All.IndexOfByKey(Chosen), 0) + Step + All.Num()) % All.Num()]);
}

void UReturnToMainMenu::Use(ELine Line)
{
	AShooterPlayerController* PC = Player();
	if (PC == nullptr || !IsReady(Line)) return;
	if (NeedsASecond(Line) && !bAsked) { bAsked = true; return; }
	bAsked = false;
	switch (Line)
	{
	case ELine::Weapons: WeaponsPage = UWeaponsPage::Open(PC); return;
	case ELine::Settings:
	{
		SettingsPage = USettingsWidget::Open(PC);
		return;
	}
	case ELine::Team:
		PC->ServerChangeSide();
		if (Match() && !Match()->IsSearch()) MenuTearDown();   // it happens at once. In Search and Destroy the words change
		return;
	case ELine::Respawn:
		if (AShooterCharacter* Me = Body()) Me->ServerSelfRespawn();
		MenuTearDown();
		return;
	case ELine::Leave: LeaveMatch(); return;
	default: MenuTearDown();
	}
}

void UReturnToMainMenu::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	In = FMath::Min(1.f, In + Dt / 0.28f);
	const bool bAway = IsAway();
	Away = FMath::FInterpTo(Away, bAway ? 1.f : 0.f, Dt, 12.f);
	for (int32 i = 0; i < (int32)ELine::Num; ++i) Lit[i] = FMath::FInterpTo(Lit[i], (ELine)i == Chosen ? 1.f : 0.f, Dt, 14.f);
	if (!IsOffered(Chosen)) Pick(ELine::Resume);
	// Nothing to blur when the camera is with the guns
	if (Blur) Blur->SetBlurStrength(HasStage() ? 0.f : 9.f * PauseMenu::Ease(In));
	// The result and the vote for the next match belong to everybody
	if (!bWasOver && !bLeaving && IsOver()) { MenuTearDown(); return; }
	APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr || bAway) return;
	if (!PC->bShowMouseCursor) TakeInput();   // something of the match took it back, such as the end of the choice of a team
	else if (!HasUserFocus(PC) && !HasUserFocusedDescendants(PC)) SetUserFocus(PC);
}

// ---------------------------------------------------------------- hands

float UReturnToMainMenu::Middle(int32 Which, const FVector2f& Screen) const
{
	const int32 Many = Lines().Num();
	return Screen.Y * PauseMenu::LineAt + (Which - (Many - 1) * 0.5f) * PauseMenu::RowHigh * Scale(Screen);
}

int32 UReturnToMainMenu::Under(const FVector2f& Screen, const FVector2f& At) const
{
	const float F = Scale(Screen);
	if (FMath::Abs(At.X - Screen.X * 0.5f) > 300.f * F) return INDEX_NONE;
	const int32 Many = Lines().Num();
	for (int32 i = 0; i < Many; ++i) if (FMath::Abs(At.Y - Middle(i, Screen)) <= PauseMenu::RowHigh * 0.5f * F) return i;
	return INDEX_NONE;
}

FReply UReturnToMainMenu::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!Event.GetCursorDelta().IsNearlyZero())
		if (const int32 Which = Under(FVector2f(Geometry.GetLocalSize()), FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()))); Which != INDEX_NONE) Pick(Lines()[Which]);
	return FReply::Handled();
}

FReply UReturnToMainMenu::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FReply Mine = FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return Mine;
	const int32 Which = Under(FVector2f(Geometry.GetLocalSize()), FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())));
	if (Which == INDEX_NONE) { bAsked = false; return Mine; }
	const ELine Line = Lines()[Which];
	Pick(Line);
	Use(Line);
	return IsInViewport() && !IsAway() ? Mine : FReply::Handled();
}

FReply UReturnToMainMenu::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	auto Any = [&Key](std::initializer_list<FKey> Keys) { for (const FKey& Each : Keys) if (Key == Each) return true; return false; };
	if (Any({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up })) Move(-1);
	else if (Any({ EKeys::Down, EKeys::S, EKeys::Tab, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down })) Move(1);
	else if (Event.IsRepeat()) return FReply::Handled();
	else if (Any({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom })) Use(Chosen);
	else if (Any({ EKeys::Escape, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_Special_Right })) { if (bAsked) bAsked = false; else MenuTearDown(); }
	return FReply::Handled();
}

// ---------------------------------------------------------------- the picture

int32 UReturnToMainMenu::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	using namespace PauseMenu;
	using namespace HudColor;
	const int32 L = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bEnabled) + 1;
	if (HasStage()) return L;   // the camera is somewhere else
	const FVector2f Size(Geometry.GetLocalSize());
	const float F = Scale(Size), X = Size.X * 0.5f, Life = float(FPlatformTime::Seconds() - Opened);
	FHudPaint P(Geometry, Out, Face(TEXT("BoldCondensed"), 20.f, 60));
	P.Alpha = Ease(In);
	P.Box(L, FVector2f::ZeroVector, Size, With(Dark, 0.60f));
	P.Fade(L, FVector2f::ZeroVector, Size, Dark, { 0.f, 0.05f, 0.22f, 0.34f, 0.22f, 0.05f, 0.f });   // darkest behind the words
	const float Shown = 1.f - Away;
	if (Shown < 0.01f) return L + 1;

	const auto All = Lines();
	// Which match this is, small and above it
	const float Head = Middle(0, Size) - 96.f * F, Here = Ease(Life / 0.3f);
	FString Where = UBotMatchSubsystem::NameOfMap(FName(*UGameplayStatics::GetCurrentLevelName(this, true)));
	const FString Mode = ARangeGameMode::Is(this) ? FString() : UMatchBoardWidget::ModeName(this);
	if (!Mode.IsEmpty()) Where = Where.IsEmpty() ? Mode : Mode + TEXT("   /   ") + Where;
	P.Alpha = Shown * Here;
	P.Text(L + 2, FVector2f(X, Head), Where, Face(TEXT("Regular"), 10.5f * F, 240), With(White, 0.55f), 0.5f, 0.5f);
	P.Box(L + 2, FVector2f(X - 22.f * F * Here, Head + 22.f * F), FVector2f(44.f * F * Here, 2.f * F), Amber);

	for (int32 i = 0; i < All.Num(); ++i)
	{
		const ELine Line = All[i];
		const float T = Lit[(int32)Line], Come = Ease((Life - 0.05f - i * 0.035f) / 0.28f), Y = Middle(i, Size) + 10.f * F * (1.f - Come);
		P.Alpha = Shown * Come * (IsReady(Line) || (bLeaving && Line == ELine::Leave) ? 1.f : 0.38f);
		const bool bSure = bAsked && Line == Chosen;
		const float W = P.Text(L + 3, FVector2f(X, Y), NameOf(Line), Face(TEXT("BoldCondensed"), 29.f * F, 70), bSure ? Amber : FMath::Lerp(Idle, White, T), 0.5f, 0.5f).X * 0.5f;
		// A short line on either side, out of the word
		const float Run = 30.f * F * T, Gap = (14.f + 8.f * T) * F;
		if (T > 0.02f)
		{
			P.Box(L + 2, FVector2f(X - W - Gap - Run, Y - F), FVector2f(Run, 2.f * F), Amber);
			P.Box(L + 2, FVector2f(X + W + Gap, Y - F), FVector2f(Run, 2.f * F), Amber);
		}
	}
	P.Alpha = Shown * Ease((Life - 0.2f) / 0.3f);
	P.Text(L + 3, FVector2f(X, Middle(All.Num() - 1, Size) + 76.f * F), HintOf(Chosen), Face(TEXT("Regular"), 12.f * F, 20), bAsked ? Amber : FLinearColor(0.82f, 0.80f, 0.77f, 0.9f), 0.5f, 0.5f);
	return L + 4;
}

// ---------------------------------------------------------------- leaving

void UReturnToMainMenu::LeaveMatch()
{
	UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] ReturnButtonClicked"));
	if (bLeaving)
	{
		return;
	}
	bLeaving = true;
	bDestroyIssued = false;

	// Offline bot match (T-0020): no session and no other players. Skip the leave/elim/destroy-session flow and go
	// straight back to the main menu.
	UGameInstance* GI = GetGameInstance();
	UBotMatchSubsystem* BotMatch = GI ? GI->GetSubsystem<UBotMatchSubsystem>() : nullptr;
	if (BotMatch && BotMatch->IsInBotMatch())
	{
		UE_LOG(LogTemp, Log, TEXT("[ReturnToMainMenu] Bot match - leaving without session"));
		bDestroyIssued = true;
		BotMatch->LeaveBotMatch();
		return;
	}

	UWorld* World = GetWorld();
	APlayerController* FirstPlayerController = World ? World->GetFirstPlayerController() : nullptr;
	AShooterCharacter* ShooterCharacter = FirstPlayerController ? Cast<AShooterCharacter>(FirstPlayerController->GetPawn()) : nullptr;
	if (ShooterCharacter)
	{
		// Bind once, before the RPC, so the broadcast can't be missed
		UnbindLeftGame();
		ShooterCharacter->OnLeftGame.AddDynamic(this, &UReturnToMainMenu::OnPlayerLeftGame);
		BoundCharacter = ShooterCharacter;
		UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] Calling ServerLeaveGame on character"));
		ShooterCharacter->ServerLeaveGame();

		// OnLeftGame is only broadcast once the elim timer finishes; if it never arrives, leave anyway.
		World->GetTimerManager().SetTimer(LeaveFallbackTimer, this, &UReturnToMainMenu::OnPlayerLeftGame, 5.f, false);
	}
	else
	{
		// Dead / no pawn: nothing to wait for, leave right away
		UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] No pawn - leaving directly"));
		OnPlayerLeftGame();
	}
}

void UReturnToMainMenu::OnPlayerLeftGame()
{
	if (bDestroyIssued)
	{
		return;
	}
	bDestroyIssued = true;
	bLeaving = true;
	UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] OnPlayerLeftGame fired - destroying session"));

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LeaveFallbackTimer);
	}
	UnbindLeftGame();

	if (Sessions)
	{
		// OnDestroySession travels to the main menu whether or not the destroy succeeds
		Sessions->DestroySession();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] No MultiplayerSessionsSubsystem - travelling directly"));
		bLeaving = false;
		TravelToMainMenu();
	}
}

void UReturnToMainMenu::OnDestroySession(bool bWasSuccessful)
{
	UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] OnDestroySession bWasSuccessful=%d"), bWasSuccessful);

	// Only react to the destroy we asked for, and leave the match even if the destroy failed
	// (the session may already be gone) so the player is never stuck in the match.
	if (!bLeaving)
	{
		return;
	}
	bLeaving = false;
	TravelToMainMenu();
}

void UReturnToMainMenu::TravelToMainMenu()
{
	UWorld* World = GetWorld();
	if (!World) return;

	// Host: kick everyone (RPC clients to leave) before we travel ourselves.
	AGameModeBase* GameMode = World->GetAuthGameMode<AGameModeBase>();
	if (GameMode)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] Host path: ReturnToMainMenuHost()"));
		GameMode->ReturnToMainMenuHost();
		// ReturnToMainMenuHost iterates PCs and calls ClientReturnToMainMenu on each,
		// which includes the host's local PC. That's enough for the host.
		return;
	}

	// Client path: instead of relying on ClientReturnToMainMenuWithTextReason
	// (which is fragile in packaged builds), travel directly to the main menu map.
	UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] Client path: OpenLevel(StartGameMap)"));
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/StartGameMap")));
}

void UReturnToMainMenu::UnbindLeftGame()
{
	if (AShooterCharacter* Character = BoundCharacter.Get())
	{
		Character->OnLeftGame.RemoveDynamic(this, &UReturnToMainMenu::OnPlayerLeftGame);
	}
	BoundCharacter.Reset();
}
