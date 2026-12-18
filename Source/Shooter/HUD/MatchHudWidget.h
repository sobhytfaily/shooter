#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "MatchHudWidget.generated.h"

/**
 * Code-drawn match HUD layer (sits on top of the Blueprint CharacterOverlay, whose old ammo / grenade / kill texts
 * are hidden): a magazine that empties shot by shot, weapon name with slot bars, grenade pips, kill and death cards.
 * Everything is polled from the owning pawn while painting, so it needs no update calls from the controller.
 */
UCLASS()
class SHOOTER_API UMatchHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Font family to draw with (the overlay passes its own ammo text font) */
	void SetBaseFont(const FSlateFontInfo& InFont) { BaseFont = InFont; bHasFont = true; }

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FSlateFontInfo Font(int32 Size, bool bOutline = true) const;
	FVector2f Measure(const FString& Text, const FSlateFontInfo& InFont) const;

	FSlateFontInfo BaseFont;
	bool bHasFont = false;
	FSlateRoundedBoxBrush RoundBrush = FSlateRoundedBoxBrush(FLinearColor::White, 3.f);
	FSlateRoundedBoxBrush PillBrush = FSlateRoundedBoxBrush(FLinearColor::White, 6.f);

	// Animation state, updated while painting
	mutable int32 LastMag = -1;
	mutable int32 LastKills = -1;
	mutable double FiredFlashTime = -10.0;
	mutable int32 FiredSlot = -1;
	mutable double ReloadTime = -10.0;
	mutable int32 ReloadFrom = 0;
	mutable double KillPopTime = -10.0;
	mutable const void* LastWeapon = nullptr;
};
