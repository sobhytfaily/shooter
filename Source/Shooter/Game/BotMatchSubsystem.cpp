// Offline "Play vs Bots" settings and launch (T-0020).

#include "BotMatchSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Menu.h"
#include "MultiplayerPanel.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "BotMatchSettingsWidget.h"
#include "Shooter/HUD/SettingsWidget.h"
#include "GameFramework/PlayerController.h"

const FString UBotMatchSubsystem::SaveSlotName = TEXT("BotMatchSettings");

void UBotMatchSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UBotMatchSaveGame* Saved = Cast<UBotMatchSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0)))
	{
		Settings = Saved->Settings;
	}
	SanitizeSettings(Settings);
	MenuHandle = UMenu::OnPlayVsBotsRequested.AddUObject(this, &UBotMatchSubsystem::OpenSettingsPanel);
	SettingsHandle = UMenu::OnSettingsRequested.AddLambda([this](UMenu* Menu)
	{
		APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
		USettingsWidget::OpenFromMainMenu(PC, Menu ? Menu->GetMenuFont() : FSlateFontInfo());
	});
}

void UBotMatchSubsystem::Deinitialize()
{
	UMenu::OnPlayVsBotsRequested.Remove(MenuHandle);
	UMenu::OnSettingsRequested.Remove(SettingsHandle);
	Super::Deinitialize();
}

void UBotMatchSubsystem::OpenSettingsPanel(UMenu* Menu)
{
	APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	if (!PC) return;
	UBotMatchSettingsWidget* Panel = CreateWidget<UBotMatchSettingsWidget>(PC, UBotMatchSettingsWidget::StaticClass());
	if (!Panel) return;
	if (Menu) Panel->SetBaseFont(Menu->GetMenuFont());
	Panel->Open(PC);
}

void UBotMatchSubsystem::SetSettings(const FBotMatchSettings& NewSettings)
{
	Settings = NewSettings;
	SanitizeSettings(Settings);
	SaveSettings();
}

TArray<FName> UBotMatchSubsystem::GetMapsForMode(EBotMatchMode Mode) const
{
	// One map per mode for now, the same pairing as online matches (LobbyGameMode)
	switch (Mode)
	{
	case EBotMatchMode::CaptureTheFlag:
		return { FName(TEXT("CaptureTheFlag")) };
	case EBotMatchMode::SearchAndDestroy:
		return { FName(TEXT("OilTown")) };
	case EBotMatchMode::Teams:
		return { FName(TEXT("Teams")) };
	case EBotMatchMode::FreeForAll:
	default:
		return { FName(TEXT("ShooterMap")) };
	}
}

void UBotMatchSubsystem::SanitizeSettings(FBotMatchSettings& InOut) const
{
	InOut.BotCount = FMath::Clamp(InOut.BotCount, MinBots, MaxBots);
	if (!IsModeOffered(InOut.Mode)) InOut.Mode = EBotMatchMode::Teams;
	const TArray<FName> Maps = GetMapsForMode(InOut.Mode);
	if (!Maps.Contains(InOut.Map) && Maps.Num() > 0)
	{
		InOut.Map = Maps[0];
	}
	InOut.PlayerTeam = ETeam::ET_NoTeam;   // chosen in the match; older settings may still hold one
}

void UBotMatchSubsystem::SaveSettings() const
{
	if (UBotMatchSaveGame* Save = Cast<UBotMatchSaveGame>(UGameplayStatics::CreateSaveGameObject(UBotMatchSaveGame::StaticClass())))
	{
		Save->Settings = Settings;
		UGameplayStatics::SaveGameToSlot(Save, SaveSlotName, 0);
	}
}

const FSoftClassPath& UBotMatchSubsystem::GetGameModeFor(EBotMatchMode Mode) const
{
	switch (Mode)
	{
	case EBotMatchMode::Teams: return TeamsGameMode;
	case EBotMatchMode::CaptureTheFlag: return CaptureTheFlagGameMode;
	case EBotMatchMode::SearchAndDestroy: return SearchGameMode;
	case EBotMatchMode::FreeForAll:
	default: return FreeForAllGameMode;
	}
}

bool UBotMatchSubsystem::StartBotMatch()
{
	SanitizeSettings(Settings);
	SaveSettings();

	const FSoftClassPath& GameModePath = GetGameModeFor(Settings.Mode);
	if (!GameModePath.IsValid() || Settings.Map.IsNone())
	{
		UE_LOG(LogTemp, Error, TEXT("[BotMatch] Can't start: game mode or map not set"));
		return false;
	}

	// Standalone: no "?listen", no online session. Bot settings ride along as URL options so the game mode can read
	// them even without this subsystem (e.g. a future dedicated test map); the subsystem stays the source of truth.
	const FString Options = FString::Printf(TEXT("game=%s?bots=%d?difficulty=%d?team=%d?fillteams=%d"),
		*GameModePath.ToString(),
		Settings.BotCount,
		static_cast<int32>(Settings.Difficulty),
		static_cast<int32>(Settings.PlayerTeam),
		Settings.bFillTeams ? 1 : 0);
	const FString MapPath = FString::Printf(TEXT("/Game/Maps/%s"), *Settings.Map.ToString());

	UE_LOG(LogTemp, Log, TEXT("[BotMatch] OpenLevel %s ?%s"), *MapPath, *Options);
	bBotMatchActive = true;
	UGameplayStatics::OpenLevel(this, FName(*MapPath), true, Options);
	return true;
}

bool UBotMatchSubsystem::IsInBotMatch() const
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
#if !UE_BUILD_SHIPPING
	if (World && World->GetNetMode() == NM_Standalone && FCString::Strifind(FCommandLine::Get(), TEXT("-PlaytestBots="))) return true;
#endif
	return bBotMatchActive && World && World->GetNetMode() == NM_Standalone;
}

bool UBotMatchSubsystem::ShouldFillOnline() const
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (World == nullptr || World->GetNetMode() != NM_ListenServer) return false;
#if !UE_BUILD_SHIPPING
	if (FCString::Strifind(FCommandLine::Get(), TEXT("-PlaytestBots="))) return true;
#endif
	return UMultiplayerPanel::LoadBotSkill() >= 0;
}

EBotDifficulty UBotMatchSubsystem::GetBotSkill() const
{
#if !UE_BUILD_SHIPPING
	// Filming and tests: -PlaytestSkill=0..3 (recruit, regular, veteran, elite)
	int32 Forced = -1;
	if (FParse::Value(FCommandLine::Get(), TEXT("-PlaytestSkill="), Forced) && Forced >= 0) return static_cast<EBotDifficulty>(FMath::Clamp(Forced, 0, 3));
#endif
	const int32 Online = ShouldFillOnline() ? UMultiplayerPanel::LoadBotSkill() : -1;
	return Online >= 0 ? static_cast<EBotDifficulty>(Online) : Settings.Difficulty;
}

int32 UBotMatchSubsystem::GetOnlineSize() const
{
	int32 Size = 0;
#if !UE_BUILD_SHIPPING
	if (FParse::Value(FCommandLine::Get(), TEXT("-PlaytestBots="), Size)) return Size;
#endif
	const UMultiplayerSessionsSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr;
	Size = Sessions ? Sessions->DesiredNumPublicConnections : 0;
	return FMath::Clamp(Size > 0 ? Size : 8, 2, MaxBots + 1);
}

void UBotMatchSubsystem::LeaveBotMatch()
{
	bBotMatchActive = false;
	UGameplayStatics::OpenLevel(this, FName(*MainMenuMap));
}
