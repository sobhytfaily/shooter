// Fill out your copyright notice in the Description page of Project Settings.


#include "Menu.h"
#include "Components/Button.h"
#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystem.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetTree.h"
#include "HostSettings.h"
#include "Styling/CoreStyle.h"
#include "ServerListPanel.h"
#include "TimerManager.h"
#include "Engine/World.h"

TSubclassOf<UMenuScreen> UMenu::ScreenClass;

void UMenu::MenuSetup(int32 NumberOfPublicConnections, FString TypeOfMatch, FString LobbyPath)
{
	PathToLobby = FString::Printf(TEXT("%s?listen"), *LobbyPath);
	// The saved choice of the hosting page wins over the Blueprint's defaults
	NumPublicConnections = FHostSettings::Get().Players;
	MatchType = FHostSettings::ModeType(FHostSettings::Get().Mode);
	AddToViewport();
	SetVisibility(ESlateVisibility::Visible);
	SetIsFocusable(true);

	FocusScreen();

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

	if (ServerList) ServerList->SetResults(SessionResults, bWasSuccessful);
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
		PanelError(TEXT("COULD NOT JOIN THAT MATCH. TRY AGAIN"));
	}
}

void UMenu::OnDestroySession(bool bWasSuccessful)
{
}

void UMenu::OnStartSession(bool bWasSuccessful)
{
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

bool UMenu::IsListOpen() const
{
	return ServerList && ServerList->IsInViewport() && ServerList->GetVisibility() != ESlateVisibility::Collapsed;
}

void UMenu::OpenCreatePage()
{
	if (!Screen) return;
	if (ServerList) ServerList->SetVisibility(ESlateVisibility::Collapsed);
	Screen->OpenHostPage();
	FocusScreen();
}

bool UMenu::IsCreatePageOpen() const
{
	return Screen && Screen->IsHostPageOpen();
}

void UMenu::OnMultiplayerPanelClosed()
{
	// Whoever goes back does not want to follow the others any more, and the menu behind must take clicks again
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(MigrationTimer);
	if (MultiplayerSessionsSubsystem && MultiplayerSessionsSubsystem->IsMigrationPending()) MultiplayerSessionsSubsystem->ClearMigration();
	PanelStatus(false, FString());
	FocusScreen();
}

void UMenu::OnCreatePageClosed()
{
	if (ServerList && ServerList->IsInViewport())
	{
		ServerList->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		ServerList->Focus(GetPlayer());
	}
	else FocusScreen();
}

void UMenu::FocusScreen()
{
	if (APlayerController* PC = GetPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Screen ? Screen->TakeWidget() : TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
}

void UMenu::PanelStatus(bool bBusy, const FString& Message)
{
	if (Screen) Screen->SetBusy(bBusy, Message);
	if (ServerList) ServerList->SetBusy(bBusy, Message);
}

void UMenu::HostFromPanel(const FString& InMatchType, int32 InPlayers, const FString& Code)
{
	MatchType = InMatchType;
	NumPublicConnections = FMath::Clamp(InPlayers, FHostSettings::MinPlayers, FHostSettings::MostOn(FHostSettings::Get().Map));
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
	// Slim block letters, like the logo's
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("BoldCondensed", 20);
	Font.LetterSpacing = 60;
	return Font;
}

void UMenu::NativeConstruct()
{
	Super::NativeConstruct();
	UCanvasPanel* Root = WidgetTree ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
	if (Root == nullptr || Screen || !ScreenClass) return;
	// What the Blueprint holds is from before the menu was drawn in code
	for (int32 i = 0; i < Root->GetChildrenCount(); ++i) if (UWidget* Old = Root->GetChildAt(i)) Old->SetVisibility(ESlateVisibility::Collapsed);
	Screen = CreateWidget<UMenuScreen>(GetPlayer(), ScreenClass);
	if (!Screen) return;
	Screen->Menu = this;
	UCanvasPanelSlot* Place = Root->AddChildToCanvas(Screen);
	Place->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	Place->SetOffsets(FMargin(0.f));
	Place->SetZOrder(10);
}
