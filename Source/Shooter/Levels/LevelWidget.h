// The level on the screen: small in the corner of the main menu, and what a match brought on its end screen.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LevelSubsystem.h"
#include "LevelWidget.generated.h"

UCLASS()
class SHOOTER_API ULevelWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetInMenu(bool bNow, const FMyLevel& Level);
	void ShowEarned(const FMyLevel& From, const FMyLevel& To, int32 Earned, const FString& Why, const TArray<FGunNews>& Guns, int32 NewPacks, const TArray<FDayTask>& Finished = {});
	bool WantsScreen() const { return bMenu || bFresh || FPlatformTime::Seconds() - ShownAt < Seconds; }

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	static constexpr double Seconds = 7.;
	bool bMenu = false;
	mutable bool bFresh = false;        // not on the screen yet: the next match may still be loading
	mutable double ShownAt = -100.;
	double MenuSince = 0.;
	FMyLevel Old, New;
	int32 Gain = 0, Packs = 0;
	FString Reason;
	TArray<FDayTask> Tasks;   // of the day, done in this match
	TArray<FGunNews> Lines;   // guns that went up or opened something, the most used first
	UPROPERTY(Transient)
	TArray<FSlateBrush> Pictures;   // two for each line
};
