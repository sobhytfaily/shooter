// What a player set for the matches they host. One copy for the whole game, remembered between launches.

#pragma once

#include "CoreMinimal.h"

struct MULTIPLAYERSESSIONS_API FHostSettings
{
	static constexpr int32 MinPlayers = 2;
	static constexpr int32 MaxPlayers = 12;       // on most maps
	static constexpr int32 MaxPlayersLarge = 20;  // ten a side, where there is the room for it
	/** The most that fit on a map. Empty (the maps in turn): what fits on every one of them */
	static int32 MostOn(const FString& Map);
	static constexpr int32 MinPassword = 3;
	static constexpr int32 MaxPassword = 12;

	int32 Mode = 0;           // index into the modes on offer
	FString Map;              // picked by the host; empty: the maps of the mode come in turn
	int32 Players = 8;        // the most that can be in the match
	bool bPrivate = false;
	FString Password;         // of a private match. Only while the game runs, never written to disk
	bool bBots = true;        // bots take empty places
	int32 Bots = 7;           // this many at most
	int32 BotSkill = 1;       // same order as EBotDifficulty in the game module

	static FHostSettings& Get();
	/** Puts everything into its limits, then remembers it */
	void Save();

	static int32 NumModes();
	static const TCHAR* ModeType(int32 Index);   // what the session and the lobby call it
	static const TCHAR* ModeName(int32 Index);
	static const TCHAR* ModeHint(int32 Index);
	static int32 IndexOf(const FString& MatchType);
	static FString NameOf(const FString& MatchType) { return ModeName(IndexOf(MatchType)); }
	static bool IsPasswordLetter(TCHAR Letter) { return (Letter >= 'A' && Letter <= 'Z') || (Letter >= '0' && Letter <= '9'); }
};
