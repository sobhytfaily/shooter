// Offline "Play vs Bots" settings and launch (T-0020).

#include "BotMatchSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Menu.h"
#include "HostSettings.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "Shooter/HUD/MainMenuWidget.h"

const FString UBotMatchSubsystem::SaveSlotName = TEXT("BotMatchSettings");

void UBotMatchSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UBotMatchSaveGame* Saved = Cast<UBotMatchSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0)))
	{
		Settings = Saved->Settings;
	}
	SanitizeSettings(Settings);
	UMenu::ScreenClass = UMainMenuWidget::StaticClass();
}

void UBotMatchSubsystem::SetSettings(const FBotMatchSettings& NewSettings)
{
	Settings = NewSettings;
	SanitizeSettings(Settings);
	SaveSettings();
}

const TArray<FName>& UBotMatchSubsystem::MapsOf(EBotMatchMode Mode)
{
	// The first one is also the first after an update that brings a second one
	// Launch Site only in a build that has it: a release may be packed without it
	auto WithLaunch = [](TArray<FName> Maps)
	{
		if (FPackageName::DoesPackageExist(TEXT("/Game/Maps/LaunchSite"))) Maps.Insert(FName(TEXT("LaunchSite")), 0);
		return Maps;
	};
	static const TArray<FName> Free = WithLaunch({ FName(TEXT("BlackIce")), FName(TEXT("Airfield")) });
	static const TArray<FName> Teams = WithLaunch({ FName(TEXT("BlackIce")), FName(TEXT("Airfield")) });
	static const TArray<FName> Search = { FName(TEXT("BlackIce")), FName(TEXT("OilTown")) };
	static const TArray<FName> Flags = { FName(TEXT("CaptureTheFlag")) };
	return Mode == EBotMatchMode::Teams ? Teams : Mode == EBotMatchMode::SearchAndDestroy ? Search : Mode == EBotMatchMode::CaptureTheFlag ? Flags : Free;
}

FName UBotMatchSubsystem::NewNameOf(FName Map)
{
	return Map == TEXT("ShooterMap") || Map == TEXT("Teams") ? FName(TEXT("Airfield")) : Map;
}

const TCHAR* UBotMatchSubsystem::NameOfMap(FName Map)
{
	return Map == TEXT("OilTown") ? TEXT("OIL TOWN") : Map == TEXT("BlackIce") ? TEXT("BLACK ICE") : Map == TEXT("LaunchSite") ? TEXT("LAUNCH SITE") : TEXT("AIRFIELD");
}

int32 UBotMatchSubsystem::MostBotsOn(FName Map)
{
	const int32 Large = FHostSettings::MostOn(Map.IsNone() ? FString() : Map.ToString());
	return Large > FHostSettings::MaxPlayers ? FMath::Min(Large - 1, MaxBots) : 15;
}

FName UBotMatchSubsystem::TakeNextMap(EBotMatchMode Mode, FName Choice)
{
	const TCHAR* Section = TEXT("UrbanAssault.Maps");
	const FString Key = TEXT("Last") + StaticEnum<EBotMatchMode>()->GetNameStringByValue((int64)Mode);
	const TArray<FName>& Maps = MapsOf(Mode);
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("-PlaytestMap="), Choice);   // tests: as if picked in the menu
#endif
	FString Last;
	GConfig->GetString(Section, *Key, Last, GGameUserSettingsIni);
	Choice = NewNameOf(Choice);
	const FName Next = Maps.Contains(Choice) ? Choice : Maps[(Maps.IndexOfByKey(NewNameOf(FName(*Last))) + 1) % Maps.Num()];   // never played: the first one
	GConfig->SetString(Section, *Key, *Next.ToString(), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	return Next;
}

FName UBotMatchSubsystem::GetMapChoice(EBotMatchMode Mode, bool bOnline) const
{
	return bOnline ? FName(*FHostSettings::Get().Map) : Settings.Mode == Mode ? Settings.MapChoice : NAME_None;
}

void UBotMatchSubsystem::SanitizeSettings(FBotMatchSettings& InOut) const
{
	if (!IsModeOffered(InOut.Mode)) InOut.Mode = EBotMatchMode::Teams;
	const TArray<FName> Maps = GetMapsForMode(InOut.Mode);
	InOut.Map = NewNameOf(InOut.Map);
	InOut.MapChoice = NewNameOf(InOut.MapChoice);
	if (!Maps.Contains(InOut.Map) && Maps.Num() > 0)
	{
		InOut.Map = Maps[0];
	}
	if (!Maps.Contains(InOut.MapChoice)) InOut.MapChoice = NAME_None;
	InOut.BotCount = FMath::Clamp(InOut.BotCount, MinBots, MostBotsOn(InOut.MapChoice));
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
	Settings.Map = TakeNextMap(Settings.Mode, Settings.MapChoice);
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

void UBotMatchSubsystem::StartRange()
{
	bBotMatchActive = true;
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/ShootingRange")), true, TEXT("game=/Script/Shooter.RangeGameMode"));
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
	return FHostSettings::Get().bBots;
}

EBotDifficulty UBotMatchSubsystem::GetBotSkill() const
{
#if !UE_BUILD_SHIPPING
	// Filming and tests: -PlaytestSkill=0..3 (recruit, regular, veteran, elite)
	int32 Forced = -1;
	if (FParse::Value(FCommandLine::Get(), TEXT("-PlaytestSkill="), Forced) && Forced >= 0) return static_cast<EBotDifficulty>(FMath::Clamp(Forced, 0, 3));
#endif
	const int32 Online = ShouldFillOnline() ? FHostSettings::Get().BotSkill : -1;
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
	// The place left by a host who quit may be larger than the map that comes now
	return FMath::Clamp(Size > 0 ? Size : 8, 2, FHostSettings::MostOn(UGameplayStatics::GetCurrentLevelName(this, true)));
}

void UBotMatchSubsystem::LeaveBotMatch()
{
	bBotMatchActive = false;
	UGameplayStatics::OpenLevel(this, FName(*MainMenuMap));
}

int32 UBotMatchSubsystem::GetOnlineBots() const
{
#if !UE_BUILD_SHIPPING
	if (FCString::Strifind(FCommandLine::Get(), TEXT("-PlaytestBots="))) return MaxBots;
#endif
	return FHostSettings::Get().Bots;
}
