// Offline "Play vs Bots" settings and launch (T-0020).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameFramework/SaveGame.h"
#include "Shooter/Team.h"
#include "BotMatchSubsystem.generated.h"

UENUM(BlueprintType)
enum class EBotMatchMode : uint8
{
	FreeForAll UMETA(DisplayName = "Free For All"),
	Teams UMETA(DisplayName = "Team Deathmatch"),
	CaptureTheFlag UMETA(DisplayName = "Capture The Flag"),
	SearchAndDestroy UMETA(DisplayName = "Search And Destroy")
};

// Order matters: saved games store the index. Append new values at the end only.
UENUM(BlueprintType)
enum class EBotDifficulty : uint8
{
	Recruit,
	Regular,
	Veteran,
	Elite,
	// Not a level of its own: the bot manager gives every bot one of the four above
	Mixed
};

USTRUCT(BlueprintType)
struct FBotMatchSettings
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bot Match")
	EBotMatchMode Mode = EBotMatchMode::FreeForAll;

	// Map asset name under /Game/Maps (Airfield, BlackIce, CaptureTheFlag). The one that is played now or was last
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bot Match")
	FName Map = FName(TEXT("Airfield"));

	// The map picked in the menu. None: the maps of the mode come in turn
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bot Match")
	FName MapChoice;

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bot Match", meta = (ClampMin = "1", ClampMax = "19"))
	int32 BotCount = 5;

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bot Match")
	EBotDifficulty Difficulty = EBotDifficulty::Regular;

	// Team modes only. ET_NoTeam = let the game balance
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bot Match")
	ETeam PlayerTeam = ETeam::ET_NoTeam;

	// Team modes only: add bots until both teams have the same size
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bot Match")
	bool bFillTeams = true;

};

UCLASS()
class SHOOTER_API UBotMatchSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY(SaveGame)
	FBotMatchSettings Settings;
};

/**
 * Holds the bot-match settings for the whole game session (survives map travel), remembers them between launches in a
 * USaveGame, and starts a standalone match with no online session, so Steam being offline never blocks it.
 * The menu widget (Blueprint) reads and writes Settings through this subsystem; the bot spawner (T-0021) reads them on
 * the match map.
 */
UCLASS(Config = Game)
class SHOOTER_API UBotMatchSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintPure, Category = "Bot Match")
	FBotMatchSettings GetSettings() const { return Settings; }
	/** True from the moment the match is opened */
	bool IsStartingOrInBotMatch() const { return bBotMatchActive; }

	// Clamps and fixes the values (bot count, map valid for the mode), then saves them
	UFUNCTION(BlueprintCallable, Category = "Bot Match")
	void SetSettings(const FBotMatchSettings& NewSettings);

	// Maps that can host the mode (CTF needs flags, team modes need team starts)
	UFUNCTION(BlueprintPure, Category = "Bot Match")
	TArray<FName> GetMapsForMode(EBotMatchMode Mode) const { return MapsOf(Mode); }
	static const TArray<FName>& MapsOf(EBotMatchMode Mode);
	/** The name players see */
	static const TCHAR* NameOfMap(FName Map);
	// Until the renovation the airfield was two files, one for each mode. A choice saved back then still counts
	static FName NewNameOf(FName Map);
	/** The map for the next match: Choice if the mode has it, else the one after the last that was played in this mode, also after a restart of the game */
	static FName TakeNextMap(EBotMatchMode Mode, FName Choice);
	/** What the player of this machine picked for the mode, for a bot match or for hosting */
	FName GetMapChoice(EBotMatchMode Mode, bool bOnline) const;
	const FSoftClassPath& GetGameModeFor(EBotMatchMode Mode) const;
	// Capture the Flag is switched off for now; its code and map stay
	static bool IsModeOffered(EBotMatchMode Mode) { return Mode != EBotMatchMode::CaptureTheFlag; }

	// Opens the map standalone with the mode's game mode. Returns false if the settings can't be launched.
	UFUNCTION(BlueprintCallable, Category = "Bot Match")
	bool StartBotMatch();

	// True while a bot match started from this subsystem is running (standalone world)
	UFUNCTION(BlueprintPure, Category = "Bot Match")
	bool IsInBotMatch() const;

	// True on the host of an online match that is filled up with bots
	UFUNCTION(BlueprintPure, Category = "Bot Match")
	bool ShouldFillOnline() const;
	// Skill of the bots on the match map: the hosting page's choice online, the Play vs Bots choice offline
	EBotDifficulty GetBotSkill() const;
	// Players plus bots such a match has in total
	int32 GetOnlineSize() const;
	// And this many bots at most
	int32 GetOnlineBots() const;

	// The shooting range: alone and offline, no bots of the bot manager. Counts as a bot match only for the way back to the menu
	void StartRange();

	// Leaves the bot match and opens the main menu. Never touches online sessions.
	UFUNCTION(BlueprintCallable, Category = "Bot Match")
	void LeaveBotMatch();

	static constexpr int32 MinBots = 1;
	static constexpr int32 MaxBots = 19;
	/** Bots of a match on this map at most; none: the maps in turn */
	static int32 MostBotsOn(FName Map);

protected:
	// Game mode Blueprints per mode (Config so they can be changed in DefaultGame.ini without a rebuild)
	UPROPERTY(Config)
	FSoftClassPath FreeForAllGameMode = FSoftClassPath(TEXT("/Game/BluePrints/GameModes/BP_ShooterGameMode.BP_ShooterGameMode_C"));
	UPROPERTY(Config)
	FSoftClassPath TeamsGameMode = FSoftClassPath(TEXT("/Game/BluePrints/GameModes/BP_TeamsGameMode.BP_TeamsGameMode_C"));
	UPROPERTY(Config)
	FSoftClassPath CaptureTheFlagGameMode = FSoftClassPath(TEXT("/Game/BluePrints/GameModes/BP_CTFGameMode.BP_CTFGameMode_C"));
	UPROPERTY(Config)
	FSoftClassPath SearchGameMode = FSoftClassPath(TEXT("/Game/BluePrints/GameModes/BP_SearchGameMode.BP_SearchGameMode_C"));
	UPROPERTY(Config)
	FString MainMenuMap = TEXT("/Game/Maps/StartGameMap");

private:
	FBotMatchSettings Settings;
	bool bBotMatchActive = false;

	static const FString SaveSlotName;
	void SanitizeSettings(FBotMatchSettings& InOut) const;
	void SaveSettings() const;
};
