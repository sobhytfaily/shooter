// A few small words on the upper left, in the look of the unlock note: a new team, or that nobody seems to be at the keys.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "QuietNote.generated.h"

UCLASS()
class SHOOTER_API UQuietNote : public UUserWidget
{
	GENERATED_BODY()
public:
	/** Stays for a few seconds */
	void Say(const FString& InWord, const FString& InLine);
	/** The seconds run at the end of the line until it is taken away. bAside: right of an open pause menu */
	void CountDown(const FString& InWord, const FString& InLine, float ForSeconds, bool bInAside);
	/** Leaves softly */
	void Clear();

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	FString Word, Line;
	double Since = -100.0;
	double Until = -100.0;     // begins to leave then
	double Left = 0.0;         // of a countdown: when it is over
	float Whole = 0.f;         // how long it runs; 0 = no countdown
	bool bAside = false;
};
