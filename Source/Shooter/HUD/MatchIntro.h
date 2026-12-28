// The level from above, then a dive down to the player's soldier: while everyone loads in at the start of a match, and
// after every death until the respawn.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "Fonts/SlateFontInfo.h"
#include "MatchIntro.generated.h"

/** Drawn over the view from above */
UCLASS()
class SHOOTER_API UMatchIntroWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<const class AMatchIntroCamera> Camera;
	FSlateFontInfo BaseFont;
	bool bHasFont = false;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};

/** Lives only on the machine of the player it belongs to */
UCLASS()
class SHOOTER_API AMatchIntroCamera : public ACameraActor
{
	GENERATED_BODY()

public:
	AMatchIntroCamera();
	/** Shows the level from above until the player has a soldier. Null when there is nothing to show */
	static AMatchIntroCamera* Begin(class AShooterPlayerController* Player);

	/** After a death: a moment with the body, up over the town, and down again to the new soldier */
	static void BeginRespawn(class AShooterPlayerController* Player);

	virtual void Tick(float DeltaTime) override;

	bool IsRespawn() const { return bRespawn; }
	/** Right after a death: the view is still the soldier's own */
	bool IsWithBody() const { return bRespawn && !bWatching; }
	/** 0 with the body or the soldier, 1 high above the town */
	float GetHeightShare() const { return HeightShare; }
	/** Seconds until the next soldier */
	float GetRespawnLeft() const { return FMath::Max(0.f, RespawnSeconds - Age); }

	/** An enemy who fired: where about, and since when */
	struct FSpotted { float Start = -100.f; FVector At = FVector::ZeroVector; };
	const TMap<TWeakObjectPtr<class AShooterCharacter>, FSpotted>& GetSpotted() const { return Spotted; }

	bool IsDiving() const { return DiveTime >= 0.f; }
	float GetDive() const { return FMath::Clamp(DiveTime / DiveLength, 0.f, 1.f); }
	float GetAge() const { return Age; }

	static constexpr float DiveSeconds = 2.4f;
	static constexpr float RespawnDiveSeconds = 1.7f;
	static constexpr float RespawnSeconds = 3.f;    // AShooterCharacter::ElimDelay
	static constexpr float BodySeconds = 0.75f;
	static constexpr float RiseSeconds = 1.05f;
	static constexpr float WaveSeconds = 1.9f;

private:
	void StartDive(APawn* Pawn);
	void Finish();
	void FrameTown();
	void MakeScreen();
	void HideHud(bool bHide) const;
	void WatchFrom(float Seconds);                       // sets From: the slowly turning view from above
	void Fly(const struct FMinimalViewInfo& Low, float T);   // between From (0) and Low (1)
	void ChooseClass();   // weapon classes: which one the next life starts with
	void SpotEnemies();

	bool bRespawn = false;
	bool bWatching = false;      // has taken over the view
	float DiveLength = DiveSeconds;
	float HeightShare = 1.f;
	FMinimalViewInfo BodyView;
	TMap<TWeakObjectPtr<class AShooterCharacter>, FSpotted> Spotted;

	UPROPERTY()
	TObjectPtr<class AShooterPlayerController> Player;
	UPROPERTY()
	TObjectPtr<UMatchIntroWidget> Screen;
	TWeakObjectPtr<APawn> Soldier;
	/** The own body and guns, hidden from this view for the last metres of the dive */
	TArray<TWeakObjectPtr<AActor>> HiddenNear;
	FVector Middle = FVector::ZeroVector;
	float Distance = 0.f;
	float LookPitch = 0.f;
	float LookYaw = 0.f;
	FVector FromLocation = FVector::ZeroVector;
	FRotator FromRotation = FRotator::ZeroRotator;
	float FromFov = 60.f;
	float DiveTime = -1.f;
	float Age = 0.f;
	int32 LastBeep = 0;
};
