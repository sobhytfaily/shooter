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
}

/** Applies the saved upscaling settings once when the game starts. */
UCLASS()
class SHOOTER_API UUpscalingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
};
