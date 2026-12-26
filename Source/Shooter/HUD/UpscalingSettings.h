// Upscaling / DLSS / FSR / Frame Generation / Reflex settings.
// No compile-time dependency on the NVIDIA and AMD plugins: features are detected through their console variables, so the
// Settings rows simply don't appear when the DLSS / Streamline / FSR plugins are missing (or on builds without them).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UpscalingSettings.generated.h"

namespace ShooterUpscaling
{
	// Saved in GameUserSettings.ini [Shooter.Settings]
	struct FMode
	{
		FString Key;      // saved value
		FString Family;   // upscaler name shown in Settings, empty = off
		FString Label;    // quality level shown in Settings
		float ScreenPercentage;
		bool bDLSS;
		int32 FSRQuality = -1;   // r.FidelityFX.FSR.QualityMode; -1 = not an FSR mode
	};

	bool IsDLSSAvailable();
	bool IsFSRAvailable();
	bool IsFSRFrameGenAvailable();   // AMD's, on every card where NVIDIA's cannot run
	bool IsFrameGenAvailable();
	bool IsReflexAvailable();

	// Modes valid on this machine (DLSS modes only when the plugin is loaded)
	TArray<FMode> GetModes();
	FString GetSavedMode();
	bool GetSavedFrameGen();
	bool GetSavedReflex();
	int32 GetSavedSharpness();   // FSR only: 0 off to 3 high

	void SetMode(const FString& Key);
	void SetFrameGen(bool bOn);
	void SetReflex(bool bOn);
	void SetSharpness(int32 Level);

	// Push the saved values to the renderer (startup + after every change)
	void ApplySaved();

	/** Frame generation shows its pictures from a thread of its own, and must not do that while the window changes size or mode or loses
	    the screen: that was the crash in docs/release/frame_generation_crash.md. It rests for at least this long, and until the window is in
	    front again. True = it was running, so whoever is about to change the window should give it a few frames to stop */
	bool RestFrameGen(float Seconds);
}

/** Applies the saved upscaling settings once when the game starts, and lets frame generation rest whenever the window is busy. */
UCLASS()
class SHOOTER_API UUpscalingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
private:
	void OnActivation(const bool bActive);
	void OnResolution(uint32 X, uint32 Y);
	void OnResized(class FViewport* Viewport, uint32 Unused);
	void OnPresentError(class IConsoleVariable* Counter);
};
