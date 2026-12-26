// How the game sits on the screen: full screen without a border (the default for new players), exclusive full screen, or a window.
// Every mode remembers its own size, a new exclusive picture has to be confirmed, and ALT+ENTER / F11 go the same way as the settings page.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GenericPlatform/GenericWindow.h"
#include "DisplaySettings.generated.h"

namespace ShooterDisplay
{
	/** In the order of the settings row: FULLSCREEN (borderless), EXCLUSIVE, WINDOWED */
	const TArray<EWindowMode::Type>& GetModes();
	EWindowMode::Type GetMode();
	void SetMode(EWindowMode::Type Mode);

	/** Sizes to choose from in this mode. Without a border it is always the desktop's */
	TArray<FIntPoint> GetResolutions();
	FIntPoint GetResolution();
	void SetResolution(const FIntPoint& Size);

	/** Window or full screen, whichever it is not */
	void Toggle();

	/** Seconds left to say that a new exclusive picture is fine, then the old one comes back. 0 = no question open */
	int32 GetTrialLeft();
	void KeepPicture();

	/** Mode, size or the open question changed */
	FSimpleMulticastDelegate& OnChanged();
}

UCLASS()
class SHOOTER_API UDisplaySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
private:
	TSharedPtr<class IInputProcessor> Keys;
};
