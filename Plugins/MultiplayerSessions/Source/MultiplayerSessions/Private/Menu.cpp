// Fill out your copyright notice in the Description page of Project Settings.


#include "Menu.h"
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

FOnMenuPlayVsBots UMenu::OnPlayVsBotsRequested;
FOnMenuSettings UMenu::OnSettingsRequested;

void UMenu::MenuSetup(int32 NumberOfPublicConnections, FString TypeOfMatch, FString LobbyPath)
{
	PathToLobby = FString::Printf(TEXT("%s?listen"), *LobbyPath);
	NumPublicConnections = NumberOfPublicConnections;
	MatchType = TypeOfMatch;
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
	}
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
		UButton* ExitButton = nullptr;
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
	}
}

void UMenu::OnFindSessions(const TArray<FOnlineSessionSearchResult>& SessionResults, bool bWasSuccessful)
{
	if (MultiplayerSessionsSubsystem == nullptr)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[MPMenu] OnFindSessions bWasSuccessful=%d NumResults=%d LookingForMatchType=%s"), bWasSuccessful, SessionResults.Num(), *MatchType);

	// Among all lobbies matching our MatchType, prefer the lowest ping (closest). Steam tends to
	// return worldwide results proximity-ordered, so when pings are equal/unknown (9999) the first
	// match - i.e. the nearest - naturally wins.
	const FOnlineSessionSearchResult* BestResult = nullptr;
	int32 BestPing = TNumericLimits<int32>::Max();
	for (const FOnlineSessionSearchResult& Result : SessionResults)
	{
		FString SettingsValue;
		Result.Session.SessionSettings.Get(FName("MatchType"), SettingsValue);
		UE_LOG(LogTemp, Warning, TEXT("[MPMenu]   Candidate Owner=%s MatchType=%s Ping=%d (want %s)"), *Result.Session.OwningUserName, *SettingsValue, Result.PingInMs, *MatchType);
		if (SettingsValue == MatchType && Result.PingInMs < BestPing)
		{
			BestPing = Result.PingInMs;
			BestResult = &Result;
		}
	}

	if (BestResult)
	{
		UE_LOG(LogTemp, Warning, TEXT("[MPMenu]   Joining lowest-ping match Owner=%s Ping=%d"), *BestResult->Session.OwningUserName, BestResult->PingInMs);
		MultiplayerSessionsSubsystem->JoinSession(*BestResult);
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[MPMenu] No joinable session found -> re-enabling Join button"));
	if (JoinButton)
	{
		JoinButton->SetIsEnabled(true);
	}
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
	if (HostButton)
	{
		HostButton->SetIsEnabled(false);
	}
	if (MultiplayerSessionsSubsystem)
	{
		MultiplayerSessionsSubsystem->CreateSession(NumPublicConnections, MatchType);
	}
}

void UMenu::JoinButtonClicked()
{
	if (JoinButton)
	{
		JoinButton->SetIsEnabled(false);
	}
	if (MultiplayerSessionsSubsystem)
	{
		MultiplayerSessionsSubsystem->FindSessions(10000);
	}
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
	if (MultiplayerSessionsSubsystem)
	{
		MultiplayerSessionsSubsystem->MultiplayerOnCreateSessionComplete.RemoveDynamic(this, &ThisClass::OnCreateSession);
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

	// Glass plate behind the play buttons
	TArray<UWidget*> PlayButtons;
	for (UWidget* W : TArray<UWidget*>{ PlayVsBotsButton, HostButton, JoinButton }) { if (W) PlayButtons.Add(W); }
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
