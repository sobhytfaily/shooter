#include "UpscalingSettings.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"

namespace ShooterUpscaling
{
	static const TCHAR* Section = TEXT("Shooter.Settings");

	// Console variables registered by NVIDIA's DLSS and Streamline plugins
	static const TCHAR* CVarDLSSEnable = TEXT("r.NGX.DLSS.Enable");
	static const TCHAR* CVarFrameGen = TEXT("r.Streamline.DLSSG.Enable");
	static const TCHAR* CVarReflex = TEXT("t.Streamline.Reflex.Enable");

	static IConsoleVariable* Find(const TCHAR* Name)
	{
		return IConsoleManager::Get().FindConsoleVariable(Name);
	}
	static void SetInt(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* V = Find(Name)) V->Set(Value, ECVF_SetByGameSetting);
	}

	bool IsDLSSAvailable() { return Find(CVarDLSSEnable) != nullptr; }
	bool IsFrameGenAvailable() { return Find(CVarFrameGen) != nullptr; }
	bool IsReflexAvailable() { return Find(CVarReflex) != nullptr; }

	TArray<FMode> GetModes()
	{
		TArray<FMode> Modes;
		Modes.Add({ TEXT("Native"), TEXT("OFF (NATIVE)"), 100.f, false });
		if (IsDLSSAvailable())
		{
			Modes.Add({ TEXT("DLAA"), TEXT("DLAA"), 100.f, true });
			Modes.Add({ TEXT("DLSSQuality"), TEXT("DLSS QUALITY"), 66.7f, true });
			Modes.Add({ TEXT("DLSSBalanced"), TEXT("DLSS BALANCED"), 58.f, true });
			Modes.Add({ TEXT("DLSSPerformance"), TEXT("DLSS PERFORMANCE"), 50.f, true });
			Modes.Add({ TEXT("DLSSUltra"), TEXT("DLSS ULTRA PERF"), 33.3f, true });
		}
		// Engine TSR works on every GPU (AMD / Intel players too)
		Modes.Add({ TEXT("TSRQuality"), TEXT("TSR QUALITY"), 66.7f, false });
		Modes.Add({ TEXT("TSRPerformance"), TEXT("TSR PERFORMANCE"), 50.f, false });
		return Modes;
	}

	FString GetSavedMode()
	{
		FString Mode = TEXT("Native");
		if (GConfig) GConfig->GetString(Section, TEXT("Upscaling"), Mode, GGameUserSettingsIni);
		return Mode;
	}
	bool GetSavedFrameGen()
	{
		bool b = false;
		if (GConfig) GConfig->GetBool(Section, TEXT("FrameGeneration"), b, GGameUserSettingsIni);
		return b;
	}
	bool GetSavedReflex()
	{
		bool b = true;
		if (GConfig) GConfig->GetBool(Section, TEXT("Reflex"), b, GGameUserSettingsIni);
		return b;
	}

	static void Save(const TCHAR* Key, const FString& Value)
	{
		if (!GConfig) return;
		GConfig->SetString(Section, Key, *Value, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	void SetMode(const FString& Key) { Save(TEXT("Upscaling"), Key); ApplySaved(); }
	void SetFrameGen(bool bOn) { Save(TEXT("FrameGeneration"), bOn ? TEXT("True") : TEXT("False")); ApplySaved(); }
	void SetReflex(bool bOn) { Save(TEXT("Reflex"), bOn ? TEXT("True") : TEXT("False")); ApplySaved(); }

	void ApplySaved()
	{
		const TArray<FMode> Modes = GetModes();
		const FString Saved = GetSavedMode();
		const FMode* Mode = Modes.FindByPredicate([&](const FMode& M) { return M.Key == Saved; });
		if (Mode == nullptr) Mode = &Modes[0];   // saved DLSS mode but plugin/GPU gone -> native

		SetInt(CVarDLSSEnable, Mode->bDLSS ? 1 : 0);
		if (UGameUserSettings* S = UGameUserSettings::GetGameUserSettings())
		{
			// Resolution scale drives r.ScreenPercentage, which DLSS / TSR upscale from
			S->SetResolutionScaleValueEx(Mode->ScreenPercentage);
			S->ApplyNonResolutionSettings();
			S->SaveSettings();
		}

		// Frame generation needs DLSS-capable hardware and Reflex to keep input latency down
		const bool bFrameGen = IsFrameGenAvailable() && GetSavedFrameGen();
		const bool bReflex = bFrameGen || GetSavedReflex();
		SetInt(CVarReflex, bReflex ? 1 : 0);
		SetInt(CVarFrameGen, bFrameGen ? 1 : 0);
	}
}

void UUpscalingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!IsRunningDedicatedServer())
	{
		ShooterUpscaling::ApplySaved();
	}
}
