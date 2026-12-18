// Fill out your copyright notice in the Description page of Project Settings.


#include "ReturnToMainMenu.h"
#include "ShooterUITheme.h"
#include "SettingsWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "Shooter/ShooterCharacter.h"
#include "Components/Button.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UReturnToMainMenu::MenuSetup()
{
	AddToViewport(100);  // High Z-order to ensure it's on top
	SetVisibility(ESlateVisibility::Visible);
	SetIsFocusable(true);

	UWorld* World = GetWorld();
	if (World)
	{
		PlayerController = PlayerController == nullptr ? World->GetFirstPlayerController() : PlayerController;
		if (PlayerController)
		{
			FInputModeGameAndUI InputModeData;
			InputModeData.SetWidgetToFocus(TakeWidget());
			InputModeData.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			InputModeData.SetHideCursorDuringCapture(false);
			PlayerController->SetInputMode(InputModeData);
			PlayerController->SetShowMouseCursor(true);

			// Force focus to the widget
			SetKeyboardFocus();
		}
	}

	if (ReturnButton && !ReturnButton->OnClicked.IsBound())
	{
		ReturnButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::ReturnButtonClicked);
	}

	if (SensitivitySlider)
	{
		// Always show the saved value (SetValue does not fire OnValueChanged)
		LoadSensitivity();
		if (!SensitivitySlider->OnValueChanged.IsBound())
		{
			SensitivitySlider->OnValueChanged.AddDynamic(this, &UReturnToMainMenu::OnSensitivityChanged);
		}
	}

	bLeaving = false;
	bDestroyIssued = false;
	if (ReturnButton)
	{
		ReturnButton->SetIsEnabled(true);
	}

	// Bind resolution buttons
	if (Resolution1080pButton && !Resolution1080pButton->OnClicked.IsBound())
	{
		Resolution1080pButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::On1080pButtonClicked);
	}
	if (Resolution1440pButton && !Resolution1440pButton->OnClicked.IsBound())
	{
		Resolution1440pButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::On1440pButtonClicked);
	}
	if (Resolution4KButton && !Resolution4KButton->OnClicked.IsBound())
	{
		Resolution4KButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::On4KButtonClicked);
	}

	// Update resolution display
	UpdateResolutionText();
	HighlightCurrentResolution();

	// Bind graphics quality buttons
	if (LowQualityButton && !LowQualityButton->OnClicked.IsBound())
	{
		LowQualityButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::OnLowQualityButtonClicked);
	}
	if (MediumQualityButton && !MediumQualityButton->OnClicked.IsBound())
	{
		MediumQualityButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::OnMediumQualityButtonClicked);
	}
	if (HighQualityButton && !HighQualityButton->OnClicked.IsBound())
	{
		HighQualityButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::OnHighQualityButtonClicked);
	}

	// Load current graphics quality
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (Settings)
	{
		CurrentGraphicsQuality = Settings->GetOverallScalabilityLevel();
		// If it returns -1 or invalid, default to Medium
		if (CurrentGraphicsQuality < 0 || CurrentGraphicsQuality > 3)
		{
			CurrentGraphicsQuality = 1; // Medium
		}
	}

	// Update graphics quality display
	UpdateGraphicsQualityText();
	HighlightCurrentGraphicsQuality();


	UGameInstance* GameInstance = GetGameInstance();
	if (GameInstance)
	{
		MultiplayerSessionsSubsystem = GameInstance->GetSubsystem<UMultiplayerSessionsSubsystem>();
		if (MultiplayerSessionsSubsystem)
		{
			MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.RemoveDynamic(this, &UReturnToMainMenu::OnDestroySession);
			MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.AddDynamic(this, &UReturnToMainMenu::OnDestroySession);
		}
	}
}

bool UReturnToMainMenu::Initialize()
{
	if (!Super::Initialize())
	{
		return false;
	}
	BuildLayout();
	return true;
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


void UReturnToMainMenu::MenuTearDown()
{
	// A leave is in progress (server already eliminated us): keep the menu and its callbacks alive so the leave
	// completes; otherwise the player would be stuck dead in the match.
	if (bLeaving) return;
	RemoveFromParent();
	UWorld* World = GetWorld();
	if (World)
	{
		PlayerController = PlayerController == nullptr ? World->GetFirstPlayerController() : PlayerController;
		if (PlayerController)
		{
			FInputModeGameOnly InputModData;
			PlayerController->SetInputMode(InputModData);
			PlayerController->SetShowMouseCursor(false);
		}
	}
	if (ReturnButton && ReturnButton->OnClicked.IsBound())
	{
		ReturnButton->OnClicked.RemoveDynamic(this, &UReturnToMainMenu::ReturnButtonClicked);
	}
	if (SensitivitySlider && SensitivitySlider->OnValueChanged.IsBound())
	{
		SensitivitySlider->OnValueChanged.RemoveDynamic(this, &UReturnToMainMenu::OnSensitivityChanged);
	}
	if (Resolution1080pButton && Resolution1080pButton->OnClicked.IsBound())
	{
		Resolution1080pButton->OnClicked.RemoveDynamic(this, &UReturnToMainMenu::On1080pButtonClicked);
	}
	if (Resolution1440pButton && Resolution1440pButton->OnClicked.IsBound())
	{
		Resolution1440pButton->OnClicked.RemoveDynamic(this, &UReturnToMainMenu::On1440pButtonClicked);
	}
	if (Resolution4KButton && Resolution4KButton->OnClicked.IsBound())
	{
		Resolution4KButton->OnClicked.RemoveDynamic(this, &UReturnToMainMenu::On4KButtonClicked);
	}
	if (LowQualityButton && LowQualityButton->OnClicked.IsBound())
	{
		LowQualityButton->OnClicked.RemoveDynamic(this, &UReturnToMainMenu::OnLowQualityButtonClicked);
	}
	if (MediumQualityButton && MediumQualityButton->OnClicked.IsBound())
	{
		MediumQualityButton->OnClicked.RemoveDynamic(this, &UReturnToMainMenu::OnMediumQualityButtonClicked);
	}
	if (HighQualityButton && HighQualityButton->OnClicked.IsBound())
	{
		HighQualityButton->OnClicked.RemoveDynamic(this, &UReturnToMainMenu::OnHighQualityButtonClicked);
	}
	if (MultiplayerSessionsSubsystem && MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.IsBound())
	{
		MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.RemoveDynamic(this, &UReturnToMainMenu::OnDestroySession);
	}

	UnbindLeftGame();
	if (UWorld* TimerWorld = GetWorld())
	{
		TimerWorld->GetTimerManager().ClearTimer(LeaveFallbackTimer);
	}

	// Persist the sensitivity once on teardown instead of on every slider tick (BUG-076)
	if (GConfig)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void UReturnToMainMenu::ReturnButtonClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] ReturnButtonClicked"));
	if (bLeaving)
	{
		return;
	}
	bLeaving = true;
	bDestroyIssued = false;
	if (ReturnButton)
	{
		ReturnButton->SetIsEnabled(false);
	}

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

	if (MultiplayerSessionsSubsystem)
	{
		// OnDestroySession travels to the main menu whether or not the destroy succeeds
		MultiplayerSessionsSubsystem->DestroySession();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[ReturnToMainMenu] No MultiplayerSessionsSubsystem - travelling directly"));
		bLeaving = false;
		TravelToMainMenu();
	}
}

void UReturnToMainMenu::OnSensitivityChanged(float Value)
{
	// Slider range 0.0 to 1.0, map to sensitivity range 0.1 to 3.0
	float Sensitivity = FMath::Lerp(0.1f, 3.0f, Value);

	// Update the text display - show slider value (0-1) not internal value
	if (SensitivityText)
	{
		FString SensitivityString = FString::Printf(TEXT("%.2f"), Value);
		SensitivityText->SetText(FText::FromString(SensitivityString));
	}

	// Save to config
	SaveSensitivity(Sensitivity);
}

void UReturnToMainMenu::LoadSensitivity()
{
	if (GConfig)
	{
		float Sensitivity = 1.0f; // Default sensitivity
		GConfig->GetFloat(TEXT("Shooter.Settings"), TEXT("MouseSensitivity"), Sensitivity, GGameUserSettingsIni);

		// Set slider value (map from 0.1-3.0 to 0.0-1.0)
		float SliderValue = FMath::GetMappedRangeValueClamped(FVector2D(0.1f, 3.0f), FVector2D(0.0f, 1.0f), Sensitivity);
		if (SensitivitySlider)
		{
			SensitivitySlider->SetValue(SliderValue);
		}

		// Update text with slider value (0-1), not internal sensitivity value
		if (SensitivityText)
		{
			FString SensitivityString = FString::Printf(TEXT("%.2f"), SliderValue);
			SensitivityText->SetText(FText::FromString(SensitivityString));
		}
	}
}

void UReturnToMainMenu::SaveSensitivity(float Sensitivity)
{
	if (GConfig)
	{
		// Flushed to disk in MenuTearDown, not per slider tick
		GConfig->SetFloat(TEXT("Shooter.Settings"), TEXT("MouseSensitivity"), Sensitivity, GGameUserSettingsIni);
	}

	// Apply immediately to the local character (it caches the value)
	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (AShooterCharacter* ShooterChar = Cast<AShooterCharacter>(PC->GetPawn()))
		{
			ShooterChar->RefreshMouseSensitivity();
		}
	}
}

void UReturnToMainMenu::UpdateSensitivityText(float Value)
{
	if (SensitivityText)
	{
		FString SensitivityString = FString::Printf(TEXT("%.2f"), Value);
		SensitivityText->SetText(FText::FromString(SensitivityString));
	}
}

// ==================== RESOLUTION FUNCTIONS ====================

void UReturnToMainMenu::On1080pButtonClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("1080p Button Clicked!"));
	SetResolution(1920, 1080);
}

void UReturnToMainMenu::On1440pButtonClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("1440p Button Clicked!"));
	SetResolution(2560, 1440);
}

void UReturnToMainMenu::On4KButtonClicked()
{
	UE_LOG(LogTemp, Warning, TEXT("4K Button Clicked!"));
	SetResolution(3840, 2160);
}

void UReturnToMainMenu::SetResolution(int32 Width, int32 Height)
{
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (Settings)
	{
		// Clamp to the desktop resolution so a too-large preset can't produce an invalid mode (BUG-075)
		const FIntPoint Desktop = Settings->GetDesktopResolution();
		if (Desktop.X > 0 && Desktop.Y > 0)
		{
			Width = FMath::Min(Width, Desktop.X);
			Height = FMath::Min(Height, Desktop.Y);
		}
		Settings->SetScreenResolution(FIntPoint(Width, Height));

		// Keep the player's current window mode (no longer forced to Fullscreen)
		Settings->SetFullscreenMode(Settings->GetFullscreenMode());

		// Apply and save settings
		Settings->ApplySettings(false);
		Settings->SaveSettings();

		// Update UI
		UpdateResolutionText();
		HighlightCurrentResolution();
	}
}

void UReturnToMainMenu::UpdateResolutionText()
{
	if (CurrentResolutionText)
	{
		UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
		if (Settings)
		{
			FIntPoint Resolution = Settings->GetScreenResolution();
			FString ResolutionString = FString::Printf(TEXT("Current: %dx%d"), Resolution.X, Resolution.Y);
			CurrentResolutionText->SetText(FText::FromString(ResolutionString));
		}
	}
}

void UReturnToMainMenu::HighlightCurrentResolution()
{
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (!Settings) return;

	FIntPoint CurrentRes = Settings->GetScreenResolution();

	// Reset all button colors to normal
	if (Resolution1080pButton)
	{
		FShooterUITheme::StyleButton(Resolution1080pButton, false);
	}
	if (Resolution1440pButton)
	{
		FShooterUITheme::StyleButton(Resolution1440pButton, false);
	}
	if (Resolution4KButton)
	{
		FShooterUITheme::StyleButton(Resolution4KButton, false);
	}

	// Highlight the current resolution button
	if (CurrentRes.X == 1920 && CurrentRes.Y == 1080 && Resolution1080pButton)
	{
		FShooterUITheme::StyleButton(Resolution1080pButton, true); // selected
	}
	else if (CurrentRes.X == 2560 && CurrentRes.Y == 1440 && Resolution1440pButton)
	{
		FShooterUITheme::StyleButton(Resolution1440pButton, true); // selected
	}
	else if (CurrentRes.X == 3840 && CurrentRes.Y == 2160 && Resolution4KButton)
	{
		FShooterUITheme::StyleButton(Resolution4KButton, true); // selected
	}
}

// ==================== GRAPHICS QUALITY FUNCTIONS ====================

void UReturnToMainMenu::OnLowQualityButtonClicked()
{
	SetGraphicsQuality(0); // Low
}

void UReturnToMainMenu::OnMediumQualityButtonClicked()
{
	SetGraphicsQuality(1); // Medium
}

void UReturnToMainMenu::OnHighQualityButtonClicked()
{
	SetGraphicsQuality(2); // High
}

void UReturnToMainMenu::SetGraphicsQuality(int32 QualityLevel)
{
	UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
	if (Settings)
	{
		// Store the quality level
		CurrentGraphicsQuality = QualityLevel;

		// Set overall scalability quality
		// 0 = Low, 1 = Medium, 2 = High, 3 = Epic
		Settings->SetOverallScalabilityLevel(QualityLevel);

		// Apply and save settings
		Settings->ApplySettings(false);
		Settings->SaveSettings();

		// Update UI
		UpdateGraphicsQualityText();
		HighlightCurrentGraphicsQuality();
	}
}																				

void UReturnToMainMenu::UpdateGraphicsQualityText()
{
	if (CurrentQualityText)
	{
		FString QualityString;

		switch (CurrentGraphicsQuality)
		{
		case 0:
			QualityString = TEXT("Current: Low");
			break;
		case 1:
			QualityString = TEXT("Current: Medium");
			break;
		case 2:
			QualityString = TEXT("Current: High");
			break;
		case 3:
			QualityString = TEXT("Current: Epic");
			break;
		default:
			QualityString = TEXT("Current: Medium");
			break;
		}

		CurrentQualityText->SetText(FText::FromString(QualityString));
	}
}

void UReturnToMainMenu::HighlightCurrentGraphicsQuality()
{
	// Reset all button colors to normal
	if (LowQualityButton)
	{
		FShooterUITheme::StyleButton(LowQualityButton, false);
	}
	if (MediumQualityButton)
	{
		FShooterUITheme::StyleButton(MediumQualityButton, false);
	}
	if (HighQualityButton)
	{
		FShooterUITheme::StyleButton(HighQualityButton, false);
	}

	// Highlight the current quality button
	if (CurrentGraphicsQuality == 0 && LowQualityButton)
	{
		FShooterUITheme::StyleButton(LowQualityButton, true); // selected
	}
	else if (CurrentGraphicsQuality == 1 && MediumQualityButton)
	{
		FShooterUITheme::StyleButton(MediumQualityButton, true); // selected
	}
	else if (CurrentGraphicsQuality == 2 && HighQualityButton)
	{
		FShooterUITheme::StyleButton(HighQualityButton, true); // selected
	}
}

void UReturnToMainMenu::NativeConstruct()
{
	Super::NativeConstruct();
}

// ==================== THEMED LAYOUT ====================

void UReturnToMainMenu::OnResumeClicked()
{
	MenuTearDown();
}

void UReturnToMainMenu::OnRespawnClicked()
{
	APlayerController* PC = GetOwningPlayer();
	if (!PC && GetWorld()) PC = GetWorld()->GetFirstPlayerController();
	AShooterCharacter* Character = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	if (Character && !Character->IsElimed())
	{
		Character->ServerSelfRespawn();
	}
	MenuTearDown();
}

void UReturnToMainMenu::BuildLayout()
{
	if (bLayoutBuilt || !WidgetTree || !ReturnButton) return;
	bLayoutBuilt = true;

	// The Blueprint layout is replaced by the shared code-built settings screen. The old bound widgets
	// (resolution/quality buttons, slider) stay alive but detached, so the legacy functions remain harmless.
	USettingsWidget* Settings = CreateWidget<USettingsWidget>(this, USettingsWidget::StaticClass());
	if (!Settings) return;
	if (CurrentResolutionText) Settings->SetDisplayFont(CurrentResolutionText->GetFont());
	Settings->SetKicker(TEXT("PAUSED"));
	// LEAVE MATCH on the left, away from the everyday actions; RESPAWN and RESUME (primary, far right) on the right
	Settings->AddExistingFooterButton(ReturnButton, TEXT("LEAVE MATCH"), false);
	Settings->AddFooterSpacer();
	RespawnButton = Settings->AddFooterButton(TEXT("RESPAWN"), false);
	RespawnButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::OnRespawnClicked);
	ResumeButton = Settings->AddFooterButton(TEXT("RESUME"), true);
	ResumeButton->OnClicked.AddDynamic(this, &UReturnToMainMenu::OnResumeClicked);
	WidgetTree->RootWidget = Settings;
}
