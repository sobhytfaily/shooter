// Fill out your copyright notice in the Description page of Project Settings.


#include "Menu.h"
#include "Misc/CommandLine.h"
#include "Components/Button.h"
#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "Components/TextBlock.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Blueprint/WidgetTree.h"
#include "ShooterUITheme.h"
#include "GeneralProjectSettings.h"
#include "MultiplayerPanel.h"
#include "ServerListPanel.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "Components/ButtonSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "TimerManager.h"
#include "Engine/World.h"

FOnMenuPlayVsBots UMenu::OnPlayVsBotsRequested;
FOnMenuSettings UMenu::OnSettingsRequested;

void UMenu::MenuSetup(int32 NumberOfPublicConnections, FString TypeOfMatch, FString LobbyPath)
{
	PathToLobby = FString::Printf(TEXT("%s?listen"), *LobbyPath);
	// The MULTIPLAYER panel's saved choice wins over the Blueprint's defaults
	NumPublicConnections = UMultiplayerPanel::LoadPlayers();
	MatchType = UMultiplayerPanel::LoadMatchType();
	AddToViewport();
	SetVisibility(ESlateVisibility::Visible);
	SetIsFocusable(true);

	UWorld* World = GetWorld();
	if (World)
	{
		APlayerController* PlayerController = World->GetFirstPlayerController();
		if (PlayerController)
		{
			FInputModeUIOnly InputModeData;
			InputModeData.SetWidgetToFocus(TakeWidget());
			InputModeData.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PlayerController->SetInputMode(InputModeData);
			PlayerController->SetShowMouseCursor(true);
		}
	}

	UGameInstance* GameInstance = GetGameInstance();
	if (GameInstance)
	{
		MultiplayerSessionsSubsystem = GameInstance->GetSubsystem<UMultiplayerSessionsSubsystem>();
	}

	if (MultiplayerSessionsSubsystem)
	{
		// Unbind first so a repeated MenuSetup can never double-bind
		MultiplayerSessionsSubsystem->MultiplayerOnCreateSessionComplete.RemoveDynamic(this, &ThisClass::OnCreateSession);
		MultiplayerSessionsSubsystem->MultiplayerOnFindSessionsComplete.RemoveAll(this);
		MultiplayerSessionsSubsystem->MultiplayerOnJoinSessionComplete.RemoveAll(this);
		MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.RemoveDynamic(this, &ThisClass::OnDestroySession);
		MultiplayerSessionsSubsystem->MultiplayerOnStartSessionComplete.RemoveDynamic(this, &ThisClass::OnStartSession);

		MultiplayerSessionsSubsystem->MultiplayerOnCreateSessionComplete.AddDynamic(this, &ThisClass::OnCreateSession);
		MultiplayerSessionsSubsystem->MultiplayerOnFindSessionsComplete.AddUObject(this, &ThisClass::OnFindSessions);
		MultiplayerSessionsSubsystem->MultiplayerOnJoinSessionComplete.AddUObject(this, &ThisClass::OnJoinSession);
		MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.AddDynamic(this, &ThisClass::OnDestroySession);
		MultiplayerSessionsSubsystem->MultiplayerOnStartSessionComplete.AddDynamic(this, &ThisClass::OnStartSession);

		MultiplayerSessionsSubsystem->OnInviteReady.RemoveAll(this);
		MultiplayerSessionsSubsystem->OnInviteReady.AddUObject(this, &ThisClass::TakeInvite);

		if (MultiplayerSessionsSubsystem->IsMigrationPending())
		{
			StartHostMigration();
		}
		else
		{
			TakeInvite();
		}
	}
}

void UMenu::StartHostMigration()
{
	if (!MultiplayerSessionsSubsystem) return;
	MatchType = MultiplayerSessionsSubsystem->GetMigrationMatchType().IsEmpty() ? MatchType : MultiplayerSessionsSubsystem->GetMigrationMatchType();
	NumPublicConnections = MultiplayerSessionsSubsystem->GetMigrationNumConnections();
	// A private match stays private, with the code everybody in it already has
	MultiplayerSessionsSubsystem->bDesiredPrivate = MultiplayerSessionsSubsystem->IsMigrationPrivate();
	MultiplayerSessionsSubsystem->DesiredCode = MultiplayerSessionsSubsystem->JoinCode;
	OpenServerList();
	if (MultiplayerSessionsSubsystem->IsLocalPlayerNewHost())
	{
		UE_LOG(LogTemp, Warning, TEXT("[HostMigration] Hosting the new lobby"));
		PanelStatus(true, TEXT("HOST LEFT. YOU ARE THE NEW HOST..."));
		MultiplayerSessionsSubsystem->ClearMigration();
		MultiplayerSessionsSubsystem->CreateSession(NumPublicConnections, MatchType);
		return;
	}
	const FString HostName = MultiplayerSessionsSubsystem->GetMigrationHostName();
	PanelStatus(true, FString::Printf(TEXT("HOST LEFT. REJOINING %s..."), *HostName.ToUpper()));
	MigrationAttempts = 0;
	// Give the new host a head start to create the lobby
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(MigrationTimer, this, &UMenu::MigrationFindTick, 6.f, false);
	}
}

void UMenu::MigrationFindTick()
{
	if (!MultiplayerSessionsSubsystem || !MultiplayerSessionsSubsystem->IsMigrationPending()) return;
	++MigrationAttempts;
	UE_LOG(LogTemp, Warning, TEXT("[HostMigration] Searching for new host's lobby (attempt %d)"), MigrationAttempts);
	MultiplayerSessionsSubsystem->FindSessions(10000);
}

bool UMenu::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}

	if (HostButton)
	{
		HostButton->OnClicked.AddDynamic(this, &ThisClass::HostButtonClicked);
	}
	if (JoinButton)
	{
		JoinButton->OnClicked.AddDynamic(this, &ThisClass::JoinButtonClicked);
	}
	// No PlayVsBotsButton in the widget Blueprint: build one in the Host button's panel, styled like Host
	if (!PlayVsBotsButton && HostButton && WidgetTree)
	{
		if (UPanelWidget* Parent = HostButton->GetParent())
		{
			PlayVsBotsButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("PlayVsBotsButton"));
			PlayVsBotsButton->SetStyle(HostButton->GetStyle());
			PlayVsBotsButton->SetBackgroundColor(HostButton->GetBackgroundColor());
			UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Label->SetText(FText::FromString(TEXT("PLAY VS BOTS")));
			if (UTextBlock* HostLabel = Cast<UTextBlock>(HostButton->GetContent()))
			{
				Label->SetFont(HostLabel->GetFont());
				Label->SetColorAndOpacity(HostLabel->GetColorAndOpacity());
			}
			PlayVsBotsButton->AddChild(Label);
			UPanelSlot* NewSlot = Parent->AddChild(PlayVsBotsButton);
			UCanvasPanelSlot* HostSlot = Cast<UCanvasPanelSlot>(HostButton->Slot);
			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(NewSlot))
			{
				if (HostSlot)
				{
					// Same anchors as Host, one row above it
					CanvasSlot->SetAnchors(HostSlot->GetAnchors());
					CanvasSlot->SetAlignment(HostSlot->GetAlignment());
					FVector2D Pos = HostSlot->GetPosition();
					Pos.Y -= FMath::Max(HostSlot->GetSize().Y, 40.f) + 20.f;
					CanvasSlot->SetPosition(Pos);
					CanvasSlot->SetAutoSize(true);
				}
			}
		}
	}
	if (PlayVsBotsButton)
	{
		PlayVsBotsButton->OnClicked.AddDynamic(this, &ThisClass::PlayVsBotsButtonClicked);
	}

	// Settings button: placed next to the Blueprint's EXIT button (same anchors), or under Host if there is none
	if (!SettingsButton && WidgetTree)
	{
		UButton* ExitButton = FindExitButton();
		UButton* Anchor = ExitButton ? ExitButton : HostButton;
		UCanvasPanelSlot* AnchorSlot = Anchor ? Cast<UCanvasPanelSlot>(Anchor->Slot) : nullptr;
		UCanvasPanel* Canvas = AnchorSlot ? Cast<UCanvasPanel>(AnchorSlot->Parent) : nullptr;
		if (Canvas)
		{
			SettingsButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SettingsButton"));
			UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			Label->SetText(FText::FromString(TEXT("SETTINGS")));
			if (const UTextBlock* AnchorLabel = Cast<UTextBlock>(Anchor->GetContent()))
			{
				Label->SetFont(AnchorLabel->GetFont());
			}
			SettingsButton->AddChild(Label);
			UCanvasPanelSlot* S = Canvas->AddChildToCanvas(SettingsButton);
			S->SetAnchors(AnchorSlot->GetAnchors());
			S->SetAlignment(AnchorSlot->GetAlignment());
			S->SetAutoSize(true);
			S->SetZOrder(AnchorSlot->GetZOrder());
			FVector2D Pos = AnchorSlot->GetPosition();
			if (ExitButton)
			{
				Anchor->ForceLayoutPrepass();
				const float W = AnchorSlot->GetAutoSize() ? Anchor->GetDesiredSize().X : AnchorSlot->GetSize().X;
				Pos.X += FMath::Max(W, 80.f) + 16.f;
			}
			else
			{
				Pos.Y += FMath::Max(AnchorSlot->GetSize().Y, 40.f) + 20.f;
			}
			S->SetPosition(Pos);
			SettingsButton->OnClicked.AddDynamic(this, &ThisClass::SettingsButtonClicked);
		}
	}

	return true;
}

void UMenu::OnCreateSession(bool bWasSuccessful)
{
	if (bWasSuccessful)
	{
		UWorld* World = GetWorld();
		if (World)
		{
			World->ServerTravel(PathToLobby);
		}
	}
	else
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(
				-1,
				15.f,
				FColor::Red,
				FString(TEXT("Failed to create session!"))
			);
		}
		if (HostButton)
		{
			HostButton->SetIsEnabled(true);
		}
		PanelError(TEXT("COULD NOT CREATE LOBBY. TRY AGAIN"));
	}
}

void UMenu::OnFindSessions(const TArray<FOnlineSessionSearchResult>& SessionResults, bool bWasSuccessful)
{
	if (MultiplayerSessionsSubsystem == nullptr)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[MPMenu] OnFindSessions bWasSuccessful=%d NumResults=%d LookingForMatchType=%s"), bWasSuccessful, SessionResults.Num(), *MatchType);

	// Host migration: only the new host's lobby will do; retry for about a minute
	if (MultiplayerSessionsSubsystem->IsMigrationPending())
	{
		const FString& WantId = MultiplayerSessionsSubsystem->GetMigrationHostId();
		for (const FOnlineSessionSearchResult& Result : SessionResults)
		{
			if (Result.Session.OwningUserId.IsValid() && Result.Session.OwningUserId->ToString() == WantId)
			{
				UE_LOG(LogTemp, Warning, TEXT("[HostMigration] Found the new host's lobby, joining"));
				MultiplayerSessionsSubsystem->ClearMigration();
				MultiplayerSessionsSubsystem->JoinSession(Result);
				return;
			}
		}
		if (MigrationAttempts < 12 && GetWorld())
		{
			GetWorld()->GetTimerManager().SetTimer(MigrationTimer, this, &UMenu::MigrationFindTick, 5.f, false);
		}
		else
		{
			MultiplayerSessionsSubsystem->ClearMigration();
			PanelError(TEXT("COULD NOT REACH THE NEW HOST. FIND OR HOST A MATCH"));
		}
		return;
	}

	if (ServerList) ServerList->SetResults(SessionResults);
}

void UMenu::OnJoinSession(EOnJoinSessionCompleteResult::Type Result)
{
	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(
				-1,
				15.f,
				FColor::Red,
				FString(TEXT("Failed to join session!"))
			);
		}
		if (JoinButton)
		{
			JoinButton->SetIsEnabled(true);
		}
		PanelError(TEXT("COULD NOT JOIN THAT MATCH. TRY AGAIN"));
		return;
	}

	bool bTravelled = false;
	IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get();
	if (Subsystem)
	{
		IOnlineSessionPtr SessionInterface = Subsystem->GetSessionInterface();
		if (SessionInterface.IsValid())
		{
			FString Address;
			const bool bResolved = SessionInterface->GetResolvedConnectString(NAME_GameSession, Address);
			UE_LOG(LogTemp, Warning, TEXT("[MPMenu] OnJoinSession ResolvedAddress=%s"), *Address);

			UGameInstance* GameInstance = GetGameInstance();
			APlayerController* PlayerController = GameInstance ? GameInstance->GetFirstLocalPlayerController() : nullptr;
			if (bResolved && PlayerController)
			{
				UE_LOG(LogTemp, Warning, TEXT("[MPMenu] ClientTravel -> %s"), *Address);
				// A private match lets nobody in without its code
				if (MultiplayerSessionsSubsystem && !MultiplayerSessionsSubsystem->JoinCode.IsEmpty()) Address += TEXT("?code=") + MultiplayerSessionsSubsystem->JoinCode;
				PlayerController->ClientTravel(Address, ETravelType::TRAVEL_Absolute);
				bTravelled = true;
			}
			else if (!PlayerController)
			{
				UE_LOG(LogTemp, Error, TEXT("[MPMenu] OnJoinSession: no PlayerController"));
			}
		}
	}

	if (!bTravelled)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 15.f, FColor::Red, FString(TEXT("Failed to join session!")));
		}
		if (JoinButton)
		{
			JoinButton->SetIsEnabled(true);
		}
		PanelError(TEXT("COULD NOT JOIN THAT MATCH. TRY AGAIN"));
	}
}

void UMenu::OnDestroySession(bool bWasSuccessful)
{
}

void UMenu::OnStartSession(bool bWasSuccessful)
{
}

void UMenu::HostButtonClicked()
{
	// The Host button is now the MULTIPLAYER button: it opens the server list
	OpenServerList();
}

APlayerController* UMenu::GetPlayer() const
{
	// The menu Blueprint may be created without an owning player, so fall back to the first local one
	APlayerController* PC = GetOwningPlayer();
	return PC || !GetWorld() ? PC : GetWorld()->GetFirstPlayerController();
}

void UMenu::OpenServerList()
{
	APlayerController* PC = GetPlayer();
	if (!PC) return;
	if (!ServerList)
	{
		ServerList = CreateWidget<UServerListPanel>(PC, UServerListPanel::StaticClass());
		if (!ServerList) return;
		ServerList->Init(this, GetMenuFont());
	}
	if (!ServerList->IsInViewport()) ServerList->Open(PC);
}

void UMenu::OpenCreatePage()
{
	APlayerController* PC = GetPlayer();
	if (!PC) return;
	if (!MultiplayerPanel)
	{
		MultiplayerPanel = CreateWidget<UMultiplayerPanel>(PC, UMultiplayerPanel::StaticClass());
		if (!MultiplayerPanel) return;
		MultiplayerPanel->Init(this, GetMenuFont());
	}
	if (!MultiplayerPanel->IsInViewport()) MultiplayerPanel->Open(PC);
	MultiplayerPanel->SetBusy(false, FString());
	if (ServerList) ServerList->SetVisibility(ESlateVisibility::Collapsed);
}

bool UMenu::IsCreatePageOpen() const
{
	return MultiplayerPanel && MultiplayerPanel->IsInViewport();
}

void UMenu::OnCreatePageClosed()
{
	if (ServerList && ServerList->IsInViewport())
	{
		ServerList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		ServerList->Focus(GetPlayer());
	}
	else OnMultiplayerPanelClosed();
}

void UMenu::OnMultiplayerPanelClosed()
{
	// Give keyboard / mouse focus back to the main menu
	if (APlayerController* PC = GetPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
}

void UMenu::PanelStatus(bool bBusy, const FString& Message)
{
	if (MultiplayerPanel) MultiplayerPanel->SetBusy(bBusy, Message);
	if (ServerList) ServerList->SetBusy(bBusy, Message);
}

void UMenu::HostFromPanel(const FString& InMatchType, int32 InPlayers, const FString& Code)
{
	MatchType = InMatchType;
	NumPublicConnections = FMath::Clamp(InPlayers, UMultiplayerPanel::MinPlayers, UMultiplayerPanel::MaxPlayers);
	if (!MultiplayerSessionsSubsystem)
	{
		PanelError(TEXT("ONLINE SERVICES UNAVAILABLE"));
		return;
	}
	MultiplayerSessionsSubsystem->bDesiredPrivate = !Code.IsEmpty();
	MultiplayerSessionsSubsystem->DesiredCode = Code;
	MultiplayerSessionsSubsystem->CreateSession(NumPublicConnections, MatchType);
}

void UMenu::FindFromPanel()
{
	if (MultiplayerSessionsSubsystem) MultiplayerSessionsSubsystem->FindSessions(500);
	else PanelError(TEXT("ONLINE SERVICES UNAVAILABLE"));
}

void UMenu::JoinFromPanel(const FOnlineSessionSearchResult& Result, const FString& Code)
{
	if (!MultiplayerSessionsSubsystem)
	{
		PanelError(TEXT("ONLINE SERVICES UNAVAILABLE"));
		return;
	}
	MultiplayerSessionsSubsystem->JoinCode = Code;
	MultiplayerSessionsSubsystem->JoinSession(Result);
}

void UMenu::TakeInvite()
{
	FOnlineSessionSearchResult Invite;
	if (!MultiplayerSessionsSubsystem || !MultiplayerSessionsSubsystem->TakeInvite(Invite)) return;
	OpenServerList();
	if (ServerList) ServerList->JoinThis(Invite);
}

void UMenu::JoinButtonClicked()
{
	OpenServerList();
}

void UMenu::PlayVsBotsButtonClicked()
{
	OnPlayVsBotsClicked();
	OnPlayVsBotsRequested.Broadcast(this);
}

void UMenu::MenuTearDown()
{
	RemoveFromParent();
	UWorld* World = GetWorld();
	if (World)
	{
		APlayerController* PlayerController = World->GetFirstPlayerController();
		if (PlayerController)
		{
			FInputModeGameOnly InputModeData;
			PlayerController->SetInputMode(InputModeData);
			PlayerController->SetShowMouseCursor(false);
		}
	}
}

void UMenu::NativeDestruct()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(MigrationTimer);
	if (MultiplayerSessionsSubsystem)
	{
		MultiplayerSessionsSubsystem->MultiplayerOnCreateSessionComplete.RemoveDynamic(this, &ThisClass::OnCreateSession);
		MultiplayerSessionsSubsystem->OnInviteReady.RemoveAll(this);
		MultiplayerSessionsSubsystem->MultiplayerOnFindSessionsComplete.RemoveAll(this);
		MultiplayerSessionsSubsystem->MultiplayerOnJoinSessionComplete.RemoveAll(this);
		MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.RemoveDynamic(this, &ThisClass::OnDestroySession);
		MultiplayerSessionsSubsystem->MultiplayerOnStartSessionComplete.RemoveDynamic(this, &ThisClass::OnStartSession);
	}

	MenuTearDown();

	Super::NativeDestruct();
}
FSlateFontInfo UMenu::GetMenuFont() const
{
	if (HostButton)
	{
		if (const UTextBlock* HostLabel = Cast<UTextBlock>(HostButton->GetContent()))
		{
			return HostLabel->GetFont();
		}
	}
	return FSlateFontInfo();
}

void UMenu::NativeConstruct()
{
	Super::NativeConstruct();
	if (!WidgetTree) return;

	FShooterUITheme::ApplyToTree(this);
	FShooterUITheme::StyleButton(PlayVsBotsButton, true);   // the offline mode is the headline action

	// Host becomes MULTIPLAYER (opens the panel, which also has Find Match), so Join and the old controls go
	HideLegacyMatchControls();
	if (HostButton)
	{
		if (UTextBlock* HostLabel = Cast<UTextBlock>(HostButton->GetContent()))
		{
			HostLabel->SetText(FText::FromString(TEXT("MULTIPLAYER")));
		}
	}
	if (JoinButton)
	{
		JoinButton->SetVisibility(ESlateVisibility::Collapsed);
	}
	// -EnableBots on the command line unlocks the button even when it is marked COMING SOON
	if (bBotsComingSoon && !FParse::Param(FCommandLine::Get(), TEXT("EnableBots")))
	{
		ApplyBotsComingSoon();
	}
	LayoutPlayButtons();

	// Glass plate behind the play buttons
	TArray<UWidget*> PlayButtons;
	for (UWidget* W : TArray<UWidget*>{ PlayVsBotsButton, HostButton, SettingsButton, FindExitButton() }) { if (W) PlayButtons.Add(W); }
	FShooterUITheme::AddFadeBehind(this, PlayButtons, FMargin(160.f, 26.f, 60.f, 26.f), EUIFade::FromRight, true);

	// Game title + version, bottom-left
	UCanvasPanel* Root = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (Root && !WidgetTree->FindWidget(TEXT("UATitle")))
	{
		const FSlateFontInfo BaseFont = GetMenuFont();
		auto AddText = [&](FName Name, const FString& Str, int32 Size, const FLinearColor& Color, const FVector2D& Pos)
		{
			UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
			T->SetText(FText::FromString(Str));
			FSlateFontInfo Font = BaseFont.HasValidFont() ? BaseFont : T->GetFont();
			Font.Size = Size;
			T->SetFont(Font);
			T->SetColorAndOpacity(FSlateColor(Color));
			FShooterUITheme::StyleText(T, 2);
			T->SetVisibility(ESlateVisibility::HitTestInvisible);
			UCanvasPanelSlot* S = Root->AddChildToCanvas(T);
			S->SetAnchors(FAnchors(0.f, 1.f));
			S->SetAlignment(FVector2D(0.f, 1.f));
			S->SetAutoSize(true);
			S->SetPosition(Pos);
			S->SetZOrder(10);
		};
		AddText(TEXT("UAKicker"), TEXT("TACTICAL ARENA SHOOTER"), 16, FShooterUITheme::Accent, FVector2D(64.f, -150.f));
		AddText(TEXT("UATitle"), TEXT("URBAN ASSAULT"), 72, FShooterUITheme::Text, FVector2D(60.f, -62.f));
		const FString Version = GetDefault<UGeneralProjectSettings>()->ProjectVersion;
		AddText(TEXT("UAVersion"), FString::Printf(TEXT("v%s"), *Version), 14, FShooterUITheme::TextMuted, FVector2D(66.f, -36.f));
	}
}

void UMenu::SettingsButtonClicked()
{
	OnSettingsRequested.Broadcast(this);
}

void UMenu::HideLegacyMatchControls()
{
	if (!WidgetTree) return;

	static const TCHAR* LegacyLabels[] = { TEXT("Free For All"), TEXT("Team Death Match"), TEXT("Capture the Flag"), TEXT("Number Of Players"), TEXT("Match Type"), TEXT("Players") };
	TArray<UWidget*> Hidden;
	WidgetTree->ForEachWidget([&Hidden](UWidget* W)
	{
		bool bHide = Cast<UCheckBox>(W) != nullptr || Cast<UEditableTextBox>(W) != nullptr;
		if (const UTextBlock* T = Cast<UTextBlock>(W))
		{
			const FString Str = T->GetText().ToString().TrimStartAndEnd();
			for (const TCHAR* L : LegacyLabels)
			{
				if (Str.Equals(L, ESearchCase::IgnoreCase)) { bHide = true; break; }
			}
		}
		if (bHide)
		{
			W->SetVisibility(ESlateVisibility::Collapsed);
			Hidden.Add(W);
		}
	});

	// Collapse containers (rows / boxes) left with nothing visible, but never the root
	for (UWidget* W : Hidden)
	{
		UPanelWidget* Parent = W ? W->GetParent() : nullptr;
		while (Parent && Parent != WidgetTree->RootWidget)
		{
			bool bAnyVisible = false;
			for (int32 i = 0; i < Parent->GetChildrenCount(); ++i)
			{
				const UWidget* C = Parent->GetChildAt(i);
				if (C && C->GetVisibility() != ESlateVisibility::Collapsed && C->GetVisibility() != ESlateVisibility::Hidden) { bAnyVisible = true; break; }
			}
			if (bAnyVisible) break;
			Parent->SetVisibility(ESlateVisibility::Collapsed);
			Parent = Parent->GetParent();
		}
	}
}

UButton* UMenu::FindExitButton() const
{
	UButton* ExitButton = nullptr;
	if (!WidgetTree) return nullptr;
	WidgetTree->ForEachWidget([&ExitButton](UWidget* W)
	{
		if (UButton* B = Cast<UButton>(W))
		{
			if (const UTextBlock* L = Cast<UTextBlock>(B->GetContent()))
			{
				if (L->GetText().ToString().TrimStartAndEnd().Equals(TEXT("EXIT"), ESearchCase::IgnoreCase)) ExitButton = B;
			}
		}
	});
	return ExitButton;
}

void UMenu::LayoutSecondaryButtons(const FVector2D& StackSize, float Gap)
{
	// SETTINGS | EXIT side by side under MULTIPLAYER: half the stack width each, a bit shorter, quieter style.
	// They used to sit as two mismatched tabs in the top-left corner, far from everything else.
	UCanvasPanelSlot* HostSlot = HostButton ? Cast<UCanvasPanelSlot>(HostButton->Slot) : nullptr;
	UCanvasPanel* Canvas = HostSlot ? Cast<UCanvasPanel>(HostSlot->Parent) : nullptr;
	UButton* ExitButton = FindExitButton();
	if (!Canvas) return;

	TArray<UButton*> Pair;
	if (SettingsButton) Pair.Add(SettingsButton);
	if (ExitButton) Pair.Add(ExitButton);
	if (Pair.Num() == 0) return;

	const float W = (StackSize.X - Gap * (Pair.Num() - 1)) / Pair.Num();
	const float H = FMath::RoundToFloat(StackSize.Y * 0.78f);
	const FVector2D Align = HostSlot->GetAlignment();
	const FVector2D HostPos = HostSlot->GetPosition();
	const float Left = HostPos.X - Align.X * StackSize.X;
	const float Top = HostPos.Y - Align.Y * StackSize.Y + StackSize.Y + Gap;

	FSlateFontInfo Font;
	if (const UTextBlock* HostLabel = Cast<UTextBlock>(HostButton->GetContent())) Font = HostLabel->GetFont();

	for (int32 i = 0; i < Pair.Num(); ++i)
	{
		UButton* B = Pair[i];
		if (B->GetParent() != Canvas)
		{
			B->RemoveFromParent();
			Canvas->AddChildToCanvas(B);
		}
		UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(B->Slot);
		if (!S) continue;
		S->SetAnchors(HostSlot->GetAnchors());
		S->SetAlignment(Align);
		S->SetAutoSize(false);
		S->SetSize(FVector2D(W, H));
		S->SetZOrder(HostSlot->GetZOrder());
		S->SetPosition(FVector2D(Left + i * (W + Gap) + Align.X * W, Top + Align.Y * H));

		FShooterUITheme::StyleButton(B, false);
		B->SetClipping(EWidgetClipping::ClipToBounds);
		B->SetVisibility(ESlateVisibility::Visible);
		if (UButtonSlot* LabelSlot = Cast<UButtonSlot>(B->GetContent() ? B->GetContent()->Slot : nullptr))
		{
			LabelSlot->SetHorizontalAlignment(HAlign_Center);
			LabelSlot->SetVerticalAlignment(VAlign_Center);
			LabelSlot->SetPadding(FMargin(0.f));
		}
		if (UTextBlock* Label = Cast<UTextBlock>(B->GetContent()))
		{
			if (Font.HasValidFont())
			{
				FSlateFontInfo Small = Font;
				Small.Size = FMath::Max(12, FMath::RoundToInt(Font.Size * 0.74f));
				Label->SetFont(Small);
			}
			Label->SetJustification(ETextJustify::Center);
			Label->SetColorAndOpacity(FSlateColor(FShooterUITheme::Text));
			FShooterUITheme::StyleText(Label, 1);
		}
	}
}

void UMenu::LayoutPlayButtons()
{
	// PLAY VS BOTS and MULTIPLAYER as one stack: same size (fits the longer label), same edge, even gap.
	// The Blueprint sized the Host slot for "HOST", so the longer MULTIPLAYER label overflowed it.
	if (!HostButton || !PlayVsBotsButton) return;
	UCanvasPanelSlot* HostSlot = Cast<UCanvasPanelSlot>(HostButton->Slot);
	UCanvasPanelSlot* BotsSlot = Cast<UCanvasPanelSlot>(PlayVsBotsButton->Slot);
	if (!HostSlot || !BotsSlot) return;

	for (UButton* B : { HostButton, PlayVsBotsButton })
	{
		B->SetVisibility(ESlateVisibility::Visible);
		B->SetClipping(EWidgetClipping::ClipToBounds);
		B->ForceLayoutPrepass();
	}
	const FVector2D HostDesired = HostButton->GetDesiredSize();
	const FVector2D BotsDesired = PlayVsBotsButton->GetDesiredSize();
	const FVector2D Size(FMath::Max3<double>(HostDesired.X, BotsDesired.X, 260.0) + 36.0, FMath::Max3<double>(HostDesired.Y, BotsDesired.Y, 52.0));
	const float Gap = 14.f;

	BotsSlot->SetAnchors(HostSlot->GetAnchors());
	BotsSlot->SetAlignment(HostSlot->GetAlignment());
	for (UCanvasPanelSlot* S : { HostSlot, BotsSlot })
	{
		S->SetAutoSize(false);
		S->SetSize(Size);
	}
	const FVector2D HostPos = HostSlot->GetPosition();
	BotsSlot->SetPosition(FVector2D(HostPos.X, HostPos.Y - Size.Y - Gap));

	// Centre both labels in their buttons
	for (UButton* B : { HostButton, PlayVsBotsButton })
	{
		if (UButtonSlot* LabelSlot = Cast<UButtonSlot>(B->GetContent() ? B->GetContent()->Slot : nullptr))
		{
			LabelSlot->SetHorizontalAlignment(HAlign_Center);
			LabelSlot->SetVerticalAlignment(VAlign_Center);
		}
		if (UTextBlock* Label = Cast<UTextBlock>(B->GetContent()))
		{
			Label->SetJustification(ETextJustify::Center);
		}
	}

	LayoutSecondaryButtons(Size, Gap);
}

void UMenu::ApplyBotsComingSoon()
{
	// Bot mode isn't finished: keep the button visible (so players know it's on the way) but greyed out and
	// unclickable, with a COMING SOON tag. MULTIPLAYER becomes the headline (amber) button meanwhile.
	if (!PlayVsBotsButton || !WidgetTree) return;

	UTextBlock* OldLabel = Cast<UTextBlock>(PlayVsBotsButton->GetContent());
	FSlateFontInfo Font = OldLabel ? OldLabel->GetFont() : FSlateFontInfo();

	UVerticalBox* Stack = WidgetTree->ConstructWidget<UVerticalBox>();
	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>();
	Title->SetText(FText::FromString(TEXT("PLAY VS BOTS")));
	Title->SetFont(Font);
	Title->SetColorAndOpacity(FSlateColor(FLinearColor(0.55f, 0.55f, 0.52f, 1.f)));
	Title->SetJustification(ETextJustify::Center);
	FShooterUITheme::StyleText(Title, 1);
	UTextBlock* Tag = WidgetTree->ConstructWidget<UTextBlock>();
	Tag->SetText(FText::FromString(TEXT("COMING SOON")));
	FSlateFontInfo TagFont = Font;
	TagFont.Size = FMath::Max(10, FMath::RoundToInt(Font.Size * 0.45f));
	Tag->SetFont(TagFont);
	Tag->SetColorAndOpacity(FSlateColor(FShooterUITheme::Accent));
	Tag->SetJustification(ETextJustify::Center);
	FShooterUITheme::StyleText(Tag, 1);
	UVerticalBoxSlot* TitleSlot = Stack->AddChildToVerticalBox(Title);
	TitleSlot->SetHorizontalAlignment(HAlign_Center);
	UVerticalBoxSlot* TagSlot = Stack->AddChildToVerticalBox(Tag);
	TagSlot->SetHorizontalAlignment(HAlign_Center);
	TagSlot->SetPadding(FMargin(0.f, -2.f, 0.f, 0.f));

	PlayVsBotsButton->ClearChildren();
	PlayVsBotsButton->AddChild(Stack);
	FShooterUITheme::StyleButton(PlayVsBotsButton, false);
	PlayVsBotsButton->SetIsEnabled(false);
	PlayVsBotsButton->SetToolTipText(FText::FromString(TEXT("Offline matches against bots are coming in a future update")));

	FShooterUITheme::StyleButton(HostButton, true);
}
