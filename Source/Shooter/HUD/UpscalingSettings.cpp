#include "UpscalingSettings.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "RHI.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"
#include "Features/IModularFeatures.h"
#if PLATFORM_WINDOWS
#include "Windows/IDXGISwapchainProvider.h"
#endif

namespace ShooterUpscaling
{
	static const TCHAR* Section = TEXT("Shooter.Settings");

	// Console variables registered by NVIDIA's DLSS and Streamline plugins
	static const TCHAR* CVarDLSSEnable = TEXT("r.NGX.DLSS.Enable");
	static const TCHAR* CVarFrameGen = TEXT("r.Streamline.DLSSG.Enable");
	static const TCHAR* CVarReflex = TEXT("t.Streamline.Reflex.Enable");
	static const TCHAR* CVarPresentErrors = TEXT("r.Streamline.DLSSG.PresentErrors");   // ours, in Plugins/StreamlineCore: goes up when a picture could not be shown

	// AMD FSR Upscaling plugin (same names for FSR 3.1 and FSR 4)
	static const TCHAR* CVarFSREnable = TEXT("r.FidelityFX.FSR.Enabled");
	static const TCHAR* CVarFSRQuality = TEXT("r.FidelityFX.FSR.QualityMode");
	static const TCHAR* CVarFSRSharpness = TEXT("r.FidelityFX.FSR.Sharpness");
	static const TCHAR* CVarFSRFrameGen = TEXT("r.FidelityFX.FI.Enabled");

	static IConsoleVariable* Find(const TCHAR* Name)
	{
		return IConsoleManager::Get().FindConsoleVariable(Name);
	}
	static void SetInt(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* V = Find(Name)) V->Set(Value, ECVF_SetByGameSetting);
	}

	// Frame generation needs the window's swap chain, and the engine lets only one plugin have it.
	// NVIDIA's takes it on cards that can generate frames, otherwise it is AMD's (settled in Plugins/FSR, see docs/wave_0.5.0/fsr_window_fix.patch)
	static bool OwnsSwapChain(const TCHAR* Who)
	{
#if PLATFORM_WINDOWS
		for (const IDXGISwapchainProvider* P : IModularFeatures::Get().GetModularFeatureImplementations<IDXGISwapchainProvider>(IDXGISwapchainProvider::GetModularFeatureName()))
		{
			if (P->SupportsRHI(ERHIInterfaceType::D3D12)) return FCString::Stristr(P->GetProviderName(), Who) != nullptr;
		}
#endif
		return false;
	}

	// The NVIDIA plugins load on every card, but only do something on theirs
	bool IsDLSSAvailable() { return IsRHIDeviceNVIDIA() && Find(CVarDLSSEnable) != nullptr; }
	bool IsFSRAvailable() { return Find(CVarFSREnable) != nullptr; }
	bool IsFSRFrameGenAvailable() { return Find(CVarFSRFrameGen) != nullptr && OwnsSwapChain(TEXT("FSR")); }
	bool IsFrameGenAvailable() { return IsRHIDeviceNVIDIA() && Find(CVarFrameGen) != nullptr && OwnsSwapChain(TEXT("Streamline")); }
	bool IsReflexAvailable() { return IsRHIDeviceNVIDIA() && Find(CVarReflex) != nullptr; }

	TArray<FMode> GetModes()
	{
		TArray<FMode> Modes;
		Modes.Add({ TEXT("Native"), FString(), TEXT("OFF"), 100.f, false });
		if (IsDLSSAvailable())
		{
			Modes.Add({ TEXT("DLAA"), TEXT("NVIDIA DLSS"), TEXT("DLAA (NATIVE)"), 100.f, true });
			Modes.Add({ TEXT("DLSSQuality"), TEXT("NVIDIA DLSS"), TEXT("QUALITY"), 66.7f, true });
			Modes.Add({ TEXT("DLSSBalanced"), TEXT("NVIDIA DLSS"), TEXT("BALANCED"), 58.f, true });
			Modes.Add({ TEXT("DLSSPerformance"), TEXT("NVIDIA DLSS"), TEXT("PERFORMANCE"), 50.f, true });
			Modes.Add({ TEXT("DLSSUltra"), TEXT("NVIDIA DLSS"), TEXT("ULTRA PERFORMANCE"), 33.3f, true });
		}
		if (IsFSRAvailable())
		{
			Modes.Add({ TEXT("FSRNative"), TEXT("AMD FSR"), TEXT("NATIVE AA"), 100.f, false, 0 });
			Modes.Add({ TEXT("FSRQuality"), TEXT("AMD FSR"), TEXT("QUALITY"), 66.7f, false, 1 });
			Modes.Add({ TEXT("FSRBalanced"), TEXT("AMD FSR"), TEXT("BALANCED"), 58.8f, false, 2 });
			Modes.Add({ TEXT("FSRPerformance"), TEXT("AMD FSR"), TEXT("PERFORMANCE"), 50.f, false, 3 });
			Modes.Add({ TEXT("FSRUltra"), TEXT("AMD FSR"), TEXT("ULTRA PERFORMANCE"), 33.3f, false, 4 });
		}
		// Engine TSR works on every GPU (AMD / Intel players too)
		Modes.Add({ TEXT("TSRQuality"), TEXT("TSR"), TEXT("QUALITY"), 66.7f, false });
		Modes.Add({ TEXT("TSRPerformance"), TEXT("TSR"), TEXT("PERFORMANCE"), 50.f, false });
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

	int32 GetSavedSharpness()
	{
		int32 Level = 1;
		if (GConfig) GConfig->GetInt(Section, TEXT("FSRSharpness"), Level, GGameUserSettingsIni);
		return FMath::Clamp(Level, 0, 3);
	}

	static void Save(const TCHAR* Key, const FString& Value)
	{
		if (!GConfig) return;
		GConfig->SetString(Section, Key, *Value, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	void SetMode(const FString& Key) { Save(TEXT("Upscaling"), Key); ApplySaved(); }

	// ---- frame generation takes a rest
	static double RestUntil = 0.;
	static bool bResting = false;
	static double LastStumble = -100.;
	static int32 Stumbles = 0;   // times it failed to show a picture since the game started
	static FTSTicker::FDelegateHandle RestTicker;

	static bool IsWindowCalm()
	{
		if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().IsActive() || !FApp::HasFocus()) return false;
		const TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
		return !Window.IsValid() || !Window->IsWindowMinimized();
	}

	/** NVIDIA's with everything else, AMD's with an FSR mode; never both */
	static void PushFrameGen()
	{
		const FString Saved = GetSavedMode();
		const TArray<FMode> Modes = GetModes();
		const FMode* Mode = Modes.FindByPredicate([&](const FMode& M) { return M.Key == Saved; });
		const bool bFSR = Mode && Mode->FSRQuality >= 0;
		const bool bOn = GetSavedFrameGen() && !bResting && Stumbles < 3;   // three times in one evening: this machine is better off without
		SetInt(CVarFSRFrameGen, bOn && bFSR && IsFSRFrameGenAvailable() ? 1 : 0);
		SetInt(CVarFrameGen, bOn && !bFSR && IsFrameGenAvailable() ? 1 : 0);
	}

	bool RestFrameGen(float Seconds)
	{
		if (!GetSavedFrameGen() || !(IsFrameGenAvailable() || IsFSRFrameGenAvailable())) return false;
		const bool bWasOn = !bResting && Stumbles < 3;
		RestUntil = FMath::Max(RestUntil, FPlatformTime::Seconds() + Seconds);
		bResting = true;
		PushFrameGen();
		if (bWasOn) UE_LOG(LogTemp, Log, TEXT("[Upscaling] frame generation rests"));
		if (!RestTicker.IsValid())
		{
			RestTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
			{
				if (FPlatformTime::Seconds() < RestUntil || !IsWindowCalm()) return true;
				RestTicker.Reset();
				bResting = false;
				PushFrameGen();
				if (Stumbles < 3) UE_LOG(LogTemp, Log, TEXT("[Upscaling] frame generation is back"));
				return false;
			}), 0.25f);
		}
		return bWasOn;
	}

	void SetFrameGen(bool bOn) { Stumbles = 0; Save(TEXT("FrameGeneration"), bOn ? TEXT("True") : TEXT("False")); ApplySaved(); }
	void SetReflex(bool bOn) { Save(TEXT("Reflex"), bOn ? TEXT("True") : TEXT("False")); ApplySaved(); }

	void SetSharpness(int32 Level) { Save(TEXT("FSRSharpness"), FString::FromInt(Level)); ApplySaved(); }

	void ApplySaved()
	{
		const TArray<FMode> Modes = GetModes();
		const FString Saved = GetSavedMode();
		const FMode* Mode = Modes.FindByPredicate([&](const FMode& M) { return M.Key == Saved; });
		if (Mode == nullptr) Mode = &Modes[0];   // saved DLSS mode but plugin/GPU gone -> native

		// Only one upscaler at a time: whichever is not chosen goes off first
		const bool bFSR = Mode->FSRQuality >= 0;
		if (!bFSR) SetInt(CVarFSREnable, 0);
		SetInt(CVarDLSSEnable, Mode->bDLSS ? 1 : 0);
		if (bFSR)
		{
			SetInt(CVarFSRQuality, Mode->FSRQuality);
			if (IConsoleVariable* V = Find(CVarFSRSharpness)) V->Set(GetSavedSharpness() * 0.3f, ECVF_SetByGameSetting);
			SetInt(CVarFSREnable, 1);
		}
		if (UGameUserSettings* S = UGameUserSettings::GetGameUserSettings())
		{
			// Resolution scale drives r.ScreenPercentage, which DLSS / TSR upscale from
			S->SetResolutionScaleValueEx(Mode->ScreenPercentage);
			S->ApplyNonResolutionSettings();
			S->SaveSettings();
		}

		// Frame generation needs DLSS-capable hardware and Reflex to keep input latency down
		const bool bFrameGen = !bFSR && IsFrameGenAvailable() && GetSavedFrameGen();
		const bool bReflex = bFrameGen || GetSavedReflex();
		SetInt(CVarReflex, bReflex ? 1 : 0);
		PushFrameGen();
		UE_LOG(LogTemp, Log, TEXT("[Upscaling] %s, frame generation %s (AMD's possible %d, NVIDIA's %d)"), *Mode->Key, bFrameGen ? TEXT("NVIDIA") : bFSR && IsFSRFrameGenAvailable() && GetSavedFrameGen() ? TEXT("AMD") : TEXT("off"), IsFSRFrameGenAvailable(), IsFrameGenAvailable());
	}
}

void UUpscalingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!IsRunningDedicatedServer())
	{
		ShooterUpscaling::ApplySaved();
		// NVIDIA's frame generation and Reflex only start after this, so their switches are not there yet: once more when everything is up
		FCoreDelegates::OnFEngineLoopInitComplete.AddWeakLambda(this, [this]
		{
			ShooterUpscaling::ApplySaved();
			if (!ShooterUpscaling::IsWindowCalm()) ShooterUpscaling::RestFrameGen(1.5f);   // started behind another window
			if (IConsoleVariable* Counter = ShooterUpscaling::Find(ShooterUpscaling::CVarPresentErrors)) Counter->OnChangedDelegate().AddUObject(this, &UUpscalingSubsystem::OnPresentError);
		});
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().OnApplicationActivationStateChanged().AddUObject(this, &UUpscalingSubsystem::OnActivation);
		FCoreDelegates::OnSystemResolutionChanged.AddUObject(this, &UUpscalingSubsystem::OnResolution);   // comes before the window changes
		FViewport::ViewportResizedEvent.AddUObject(this, &UUpscalingSubsystem::OnResized);
	}
}

void UUpscalingSubsystem::Deinitialize()
{
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().OnApplicationActivationStateChanged().RemoveAll(this);
	FCoreDelegates::OnFEngineLoopInitComplete.RemoveAll(this);
	FCoreDelegates::OnSystemResolutionChanged.RemoveAll(this);
	FViewport::ViewportResizedEvent.RemoveAll(this);
	if (IConsoleVariable* Counter = ShooterUpscaling::Find(ShooterUpscaling::CVarPresentErrors)) Counter->OnChangedDelegate().RemoveAll(this);
	Super::Deinitialize();
}

void UUpscalingSubsystem::OnActivation(const bool bActive) { ShooterUpscaling::RestFrameGen(1.5f); }
void UUpscalingSubsystem::OnResolution(uint32 X, uint32 Y) { ShooterUpscaling::RestFrameGen(1.5f); }
void UUpscalingSubsystem::OnResized(FViewport* Viewport, uint32 Unused) { ShooterUpscaling::RestFrameGen(1.5f); }

void UUpscalingSubsystem::OnPresentError(IConsoleVariable* Counter)
{
	using namespace ShooterUpscaling;
	const double Now = FPlatformTime::Seconds();
	if (Now - LastStumble > 5.) ++Stumbles;   // several lost pictures in a row are one stumble
	LastStumble = Now;
	RestFrameGen(5.f);
	UE_LOG(LogTemp, Log, TEXT("[Upscaling] frame generation could not show a picture (%d so far), it %s"), Stumbles, Stumbles < 3 ? TEXT("takes a rest") : TEXT("stays off until it is switched on again"));
}
