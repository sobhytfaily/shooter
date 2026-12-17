// Upscaling / DLSS / Frame Generation / Reflex settings.
// No compile-time dependency on the NVIDIA plugins: features are detected through their console variables, so the
// Settings rows simply don't appear when the DLSS / Streamline plugins are missing (or on builds without them).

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
		FString Label;    // shown in Settings
		float ScreenPercentage;
		bool bDLSS;
	};

	bool IsDLSSAvailable();
	bool IsFrameGenAvailable();
	bool IsReflexAvailable();

	// Modes valid on this machine (DLSS modes only when the plugin is loaded)
	TArray<FMode> GetModes();
	FString GetSavedMode();
	bool GetSavedFrameGen();
	bool GetSavedReflex();

	void SetMode(const FString& Key);
	void SetFrameGen(bool bOn);
	void SetReflex(bool bOn);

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
