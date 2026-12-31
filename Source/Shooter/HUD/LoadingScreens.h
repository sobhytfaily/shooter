// What is seen while the game starts and while levels load: the opening with the logo, then a picture, the mode, a tip and a bar.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LoadingScreens.generated.h"

enum class ELoading : uint8 { Opening, Match, Menu };

/**
 * Two stages that look like one: while a level loads the game thread stands still and the movie player draws; afterwards the same
 * screen lies over the view until the match can really be seen (textures and shaders in), then fades out.
 */
UCLASS()
class SHOOTER_API ULoadingScreens : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	ULoadingScreens();
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Something covers the view */
	bool IsShowing() const { return Overlay.IsValid(); }
	/** Nothing of the match can be seen: a menu or the chat opened now would take the keys without anybody knowing */
	static bool IsCovering(const UObject* Context);

	// Read by the screen while it draws, from whatever thread that happens on
	struct FLook
	{
		ELoading Kind = ELoading::Opening;
		double Start = 0.;
		double Loaded = 0.;        // the level is there; 0 before
		double Leave = 0.;         // fading out since
		FString Title, Line;
		int32 Tip = 0;
	};
	const FLook& GetLook() const { return Look; }
	FSlateBrush Key, Text, Emblem, Picture;   // Picture: of the map that comes
	FSlateFontInfo Letters;

	static constexpr float OpeningSeconds = 5.2f;
	static constexpr float LeaveSeconds = 0.45f;

private:
	void Begin(const FString& Map, const FString& Options);
	/** Only the one that is needed is in memory */
	void TakePicture(const FString& Name);
	void OnPreLoadMap(const FString& Map);
	void OnPostLoadMap(UWorld* World);
	void OnSeamlessTravel(UWorld* World, const FString& Map);
	bool Tick(float DeltaTime);
	bool IsReady() const;
	void ShowOverlay();
	void HideOverlay();

	FLook Look;
	bool bOpened = false;
	bool bSkip = false;
	TSharedPtr<class SWidget> Overlay;
	TSharedPtr<class IInputProcessor> Keys;
	FTSTicker::FDelegateHandle Ticker;

	UPROPERTY()
	TObjectPtr<class UTexture2D> KeyArt;
	UPROPERTY()
	TObjectPtr<UTexture2D> LogoText;
	UPROPERTY()
	TObjectPtr<UTexture2D> LogoEmblem;
	UPROPERTY()
	TObjectPtr<UTexture2D> Photo;
	UPROPERTY()
	TObjectPtr<UObject> Font;

	friend class FLoadingKeys;
};
