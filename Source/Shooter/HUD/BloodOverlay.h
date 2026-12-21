// The blood on the screen: a ragged red edge that grows as health runs low, flares on a hit and beats like a heart near death.
// A bullet flying close past darkens the rim for a moment, heaviest on the side it went by.
// Drawn in code from a picture made once at start.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "BloodOverlay.generated.h"

class UTexture2D;

UCLASS()
class SHOOTER_API UBloodOverlay : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Below this share of health the heart beats in the red edge */
	UPROPERTY(EditAnywhere, Category = "Blood") float LowHealth = 0.35f;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Reset();

	float LastHealth = -1.f;
	float Shown = 0.f;      // the red edge, eased
	float Flash = 0.f;      // the edge jumps on a hit
	float Beat = 0.f;       // heartbeat clock
	float Hidden = 0.f;     // 1: someone else's view while spectating
	float Close = 0.f;      // a bullet just went close past
	FVector2f CloseSide = FVector2f::ZeroVector;
	TWeakObjectPtr<APawn> Owner;

	FSlateBrush EdgeBrush;
};
