// "Unlocked" during a match: the silhouette of what a kill has just opened, on the upper left, out of the way of the sights.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "LevelSubsystem.h"
#include "UnlockNote.generated.h"

UCLASS()
class SHOOTER_API UUnlockNote : public UUserWidget
{
	GENERATED_BODY()
public:
	/** One after the other, if there are several */
	void Show(const FString& Gun, const FOpened& What, bool bBest = false);   // bBest: one of the last camos of a gun, it sounds deeper
	/** A task of the day is done. NewPacks: it was the last one */
	void ShowTask(const FString& Task, const FString& Gain);
	bool WantsScreen() const { return Waiting.Num() > 0 || Clock - Since < Seconds; }
	void Clear() { Waiting.Reset(); Heard = nullptr; Since = -100.; Asked = -1.; }
	/** The white picture of an attachment, or of the gun for a camo */
	static UTexture2D* PictureOf(const FString& Gun, const FOpened& What);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	static constexpr double Seconds = 5.6;
	static constexpr double After = 0.75;   // the kill message first: nobody looks to the side at that moment
	struct FNote { FString Gun; FOpened What; bool bBest = false; };   // no gun: a task, Id the small line and Name the big one
	TArray<FNote> Waiting;
	FString Word, Name;
	bool bTask = false;
	const TCHAR* Heard = nullptr;           // its sound, until it has been played
	double Asked = -1.;                     // since when the next one waits for a calm moment
	double Since = -100., Clock = 0.;   // Clock: seconds of the game while it is on the screen
	UPROPERTY(Transient)
	FSlateBrush Picture;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Sized;   // what gives the picture its shape
	bool bPainted = false;          // a gun wearing the camo, in its own colours
};
