// What is printed on the buttons of the controller in the player's hands. Through Steam every controller arrives as an Xbox one,
// so Steam is asked what it really is (Steam Input, "Gamepad Emulation - Best Practices").

#include "PadNames.h"
#include "HAL/PlatformTime.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"
#include "ShooterBindings.h"

#if SHOOTER_WITH_STEAM
#pragma push_macro("ARRAY_COUNT")
#undef ARRAY_COUNT
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#pragma pop_macro("ARRAY_COUNT")
#endif

namespace PadNames
{
	static bool AskSteam()
	{
#if SHOOTER_WITH_STEAM
		if (!IOnlineSubsystem::IsLoaded(STEAM_SUBSYSTEM) || SteamUser() == nullptr || SteamInput() == nullptr) return false;
		static const bool bReady = SteamInput()->Init(false);
		if (!bReady) return false;
		for (int32 Slot = 0; Slot < 4; ++Slot)
		{
			const InputHandle_t Pad = SteamInput()->GetControllerForGamepadIndex(Slot);
			if (Pad == 0) continue;
			const ESteamInputType Type = SteamInput()->GetInputTypeForHandle(Pad);
			return Type == k_ESteamInputType_PS3Controller || Type == k_ESteamInputType_PS4Controller || Type == k_ESteamInputType_PS5Controller;
		}
#endif
		return false;
	}

	bool IsPlayStation()
	{
		const int32 Wanted = FMath::RoundToInt(ShooterBindings::GetValue(TEXT("PadNames"), 0.f));
		if (Wanted > 0) return Wanted == 2;
		static bool bPlayStation = false;
		static double NextLook = 0.;
		if (const double Now = FPlatformTime::Seconds(); Now >= NextLook)
		{
			NextLook = Now + 2.;
			bPlayStation = AskSteam();
		}
		return bPlayStation;
	}

	const TCHAR* PlayStationName(const FKey& Key)
	{
		static const TMap<FKey, const TCHAR*> Names = {
			{ EKeys::Gamepad_FaceButton_Bottom, TEXT("CROSS") }, { EKeys::Gamepad_FaceButton_Right, TEXT("CIRCLE") }, { EKeys::Gamepad_FaceButton_Left, TEXT("SQUARE") }, { EKeys::Gamepad_FaceButton_Top, TEXT("TRIANGLE") },
			{ EKeys::Gamepad_LeftShoulder, TEXT("L1") }, { EKeys::Gamepad_RightShoulder, TEXT("R1") }, { EKeys::Gamepad_LeftTrigger, TEXT("L2") }, { EKeys::Gamepad_RightTrigger, TEXT("R2") },
			{ EKeys::Gamepad_Special_Left, TEXT("CREATE") }, { EKeys::Gamepad_Special_Right, TEXT("OPTIONS") } };
		const TCHAR* const* Found = Names.Find(Key);
		return Found ? *Found : nullptr;
	}
}
