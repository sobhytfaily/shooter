#include "SteamVoice.h"
#include "GameFramework/OnlineReplStructs.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"

#if SHOOTER_WITH_STEAM
#pragma push_macro("ARRAY_COUNT")
#undef ARRAY_COUNT
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#pragma pop_macro("ARRAY_COUNT")
#endif

namespace SteamVoice
{
	bool IsThere()
	{
#if SHOOTER_WITH_STEAM
		return IOnlineSubsystem::IsLoaded(STEAM_SUBSYSTEM) && SteamUser() != nullptr;
#else
		return false;
#endif
	}

	void Start()
	{
#if SHOOTER_WITH_STEAM
		if (!IsThere()) return;
		SteamUser()->StartVoiceRecording();
		// Steam's own voice chats do not hear it meanwhile
		if (SteamFriends()) SteamFriends()->SetInGameVoiceSpeaking(SteamUser()->GetSteamID(), true);
#endif
	}

	void Stop()
	{
#if SHOOTER_WITH_STEAM
		if (!IsThere()) return;
		SteamUser()->StopVoiceRecording();
		if (SteamFriends()) SteamFriends()->SetInGameVoiceSpeaking(SteamUser()->GetSteamID(), false);
#endif
	}

	bool Read(TArray<uint8>& Packed)
	{
		Packed.Reset();
#if SHOOTER_WITH_STEAM
		if (!IsThere()) return false;
		uint32 Size = 0;
		const EVoiceResult Waiting = SteamUser()->GetAvailableVoice(&Size);
		if (Waiting == k_EVoiceResultNoData) return true;
		if (Waiting != k_EVoiceResultOK) return false;
		Packed.SetNumUninitialized(FMath::Max<int32>(Size, 8192));
		uint32 Written = 0;
		const EVoiceResult Got = SteamUser()->GetVoice(true, Packed.GetData(), Packed.Num(), &Written);
		Packed.SetNum(Got == k_EVoiceResultOK ? FMath::Min<int32>(Written, Packed.Num()) : 0, EAllowShrinking::No);
		return Got == k_EVoiceResultOK || Got == k_EVoiceResultNoData;
#else
		return false;
#endif
	}

	bool Unpack(const TArray<uint8>& Packed, TArray<int16>& Sound)
	{
		Sound.Reset();
#if SHOOTER_WITH_STEAM
		if (!IsThere() || Packed.Num() == 0) return false;
		Sound.SetNumUninitialized(Rate);   // a whole second, one packet is far less
		uint32 Written = 0;
		const EVoiceResult Got = SteamUser()->DecompressVoice(Packed.GetData(), Packed.Num(), Sound.GetData(), Sound.Num() * sizeof(int16), &Written, Rate);
		Sound.SetNum(Got == k_EVoiceResultOK ? FMath::Min<int32>(Written / sizeof(int16), Sound.Num()) : 0, EAllowShrinking::No);
#endif
		return Sound.Num() > 0;
	}

	FString Filter(const FString& Text, const FUniqueNetIdRepl& From)
	{
#if SHOOTER_WITH_STEAM
		if (!IsThere() || SteamUtils() == nullptr || !From.IsValid()) return Text;
		static const bool bReady = SteamUtils()->InitFilterText();
		const FUniqueNetIdPtr Id = From.GetUniqueNetId();
		if (!bReady || !Id.IsValid() || Id->GetType() != STEAM_SUBSYSTEM || Id->GetSize() != sizeof(uint64)) return Text;
		uint64 Number = 0;
		FMemory::Memcpy(&Number, Id->GetBytes(), sizeof(Number));
		const FTCHARToUTF8 In(*Text);
		TArray<char> Out;
		Out.SetNumZeroed(In.Length() * 2 + 16);
		SteamUtils()->FilterText(k_ETextFilteringContextChat, CSteamID(Number), In.Get(), Out.GetData(), Out.Num());
		Out.Last() = 0;
		const FString Clean(UTF8_TO_TCHAR(Out.GetData()));
		return Clean.IsEmpty() ? Text : Clean;
#else
		return Text;
#endif
	}
}
