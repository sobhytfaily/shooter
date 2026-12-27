#include "HostSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace HostUI
{
	struct FMode { const TCHAR* Type; const TCHAR* Name; const TCHAR* Hint; };
	// The types must match what the lobby and the game modes read from the session settings
	static const FMode Modes[] = {
		{ TEXT("FreeForAll"), TEXT("FREE FOR ALL"), TEXT("Most kills wins") },
		{ TEXT("Teams"), TEXT("TEAM DEATHMATCH"), TEXT("Most kills wins") },
		// Switched off for now (2026-12-19). To bring it back: this line, the filter in ServerListPanel.cpp and IsModeOffered in BotMatchSubsystem.h
		// { TEXT("CaptureTheFlag"), TEXT("CAPTURE THE FLAG"), TEXT("Steal the enemy flag, bring it home") },
		{ TEXT("SearchAndDestroy"), TEXT("SEARCH AND DESTROY"), TEXT("First to 6. One life per round. First person") },
	};
	static constexpr int32 Count = UE_ARRAY_COUNT(Modes);
	static const TCHAR* Section = TEXT("Shooter.Multiplayer");
	const FMode& At(int32 Index) { return Modes[FMath::Clamp(Index, 0, Count - 1)]; }
}

int32 FHostSettings::NumModes() { return HostUI::Count; }
const TCHAR* FHostSettings::ModeType(int32 Index) { return HostUI::At(Index).Type; }
const TCHAR* FHostSettings::ModeName(int32 Index) { return HostUI::At(Index).Name; }
const TCHAR* FHostSettings::ModeHint(int32 Index) { return HostUI::At(Index).Hint; }

int32 FHostSettings::IndexOf(const FString& MatchType)
{
	for (int32 i = 0; i < HostUI::Count; ++i) if (MatchType == HostUI::Modes[i].Type) return i;
	return 0;
}

int32 FHostSettings::MostOn(const FString& Map) { return Map == TEXT("LaunchSite") ? MaxPlayersLarge : MaxPlayers; }

FHostSettings& FHostSettings::Get()
{
	static FHostSettings Mine = []
	{
		FHostSettings New;
		if (GConfig)
		{
			FString Type;
			GConfig->GetString(HostUI::Section, TEXT("MatchType"), Type, GGameUserSettingsIni);
			New.Mode = IndexOf(Type);
			GConfig->GetString(HostUI::Section, TEXT("Map"), New.Map, GGameUserSettingsIni);
			GConfig->GetInt(HostUI::Section, TEXT("Players"), New.Players, GGameUserSettingsIni);
			GConfig->GetBool(HostUI::Section, TEXT("Private"), New.bPrivate, GGameUserSettingsIni);
			GConfig->GetInt(HostUI::Section, TEXT("BotSkill"), New.BotSkill, GGameUserSettingsIni);
			// Up to 0.8.0 a skill of -1 was how bots were switched off
			if (New.BotSkill < 0) { New.bBots = false; New.BotSkill = 1; }
			GConfig->GetBool(HostUI::Section, TEXT("FillWithBots"), New.bBots, GGameUserSettingsIni);
			New.Bots = New.Players - 1;
			GConfig->GetInt(HostUI::Section, TEXT("BotCount"), New.Bots, GGameUserSettingsIni);
		}
#if !UE_BUILD_SHIPPING
		FParse::Value(FCommandLine::Get(), TEXT("-MatchCode="), New.Password);   // tests
		New.Password.ToUpperInline();
#endif
		New.Players = FMath::Clamp(New.Players, MinPlayers, MostOn(New.Map));
		New.Bots = FMath::Clamp(New.Bots, 1, New.Players - 1);
		New.BotSkill = FMath::Clamp(New.BotSkill, 0, 4);
		return New;
	}();
	return Mine;
}

void FHostSettings::Save()
{
	Mode = FMath::Clamp(Mode, 0, HostUI::Count - 1);
	Players = FMath::Clamp(Players, MinPlayers, MostOn(Map));
	Bots = FMath::Clamp(Bots, 1, Players - 1);
	BotSkill = FMath::Clamp(BotSkill, 0, 4);
	if (!GConfig) return;
	GConfig->SetString(HostUI::Section, TEXT("MatchType"), ModeType(Mode), GGameUserSettingsIni);
	GConfig->SetString(HostUI::Section, TEXT("Map"), *Map, GGameUserSettingsIni);
	GConfig->SetInt(HostUI::Section, TEXT("Players"), Players, GGameUserSettingsIni);
	GConfig->SetBool(HostUI::Section, TEXT("Private"), bPrivate, GGameUserSettingsIni);
	GConfig->SetBool(HostUI::Section, TEXT("FillWithBots"), bBots, GGameUserSettingsIni);
	GConfig->SetInt(HostUI::Section, TEXT("BotCount"), Bots, GGameUserSettingsIni);
	GConfig->SetInt(HostUI::Section, TEXT("BotSkill"), BotSkill, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
