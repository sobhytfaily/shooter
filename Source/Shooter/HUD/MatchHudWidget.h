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

	// Weapon silhouettes rendered from the real weapon meshes (/Game/BluePrints/HUD/WeaponIcons)
	UPROPERTY(Transient)
	TMap<uint8, TObjectPtr<class UTexture2D>> WeaponIcons;
	class UTexture2D* IconFor(uint8 WeaponType) const;

	FSlateFontInfo BaseFont;
	bool bHasFont = false;
	FSlateRoundedBoxBrush RoundBrush = FSlateRoundedBoxBrush(FLinearColor::White, 3.f);
	FSlateRoundedBoxBrush PillBrush = FSlateRoundedBoxBrush(FLinearColor::White, 6.f);

	// Animation state, updated while painting
	mutable int32 LastMag = -1;
	mutable float CrosshairAlpha = 0.f;   // fades in and out instead of popping
	mutable float CrosshairOpen = 1.f;    // 1 = full shape, 0 = dot only
	mutable double CrosshairTime = 0.0;
	mutable float CrosshairBusy = 0.f;    // 1 while reloading / throwing / swapping
	mutable float CrosshairStep = 0.f;    // walk cycle phase
	mutable float CrosshairMove = 0.f;
	mutable FVector2f CrosshairLag = FVector2f::ZeroVector;
	mutable FRotator CrosshairView = FRotator::ZeroRotator;
	mutable int32 LastKills = -1;
	mutable double FiredFlashTime = -10.0;
	mutable int32 FiredSlot = -1;
	mutable double ReloadTime = -10.0;
	mutable int32 ReloadFrom = 0;
	mutable double KillPopTime = -10.0;
	mutable const void* LastWeapon = nullptr;
	mutable const void* LastPrimary = nullptr;
	mutable const void* LastSecondary = nullptr;
	mutable double SwapTime = -10.0;

	// Pickup card: the gun at the player's feet, compared with the one in hand
	void PaintPickup(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const;
	mutable TWeakObjectPtr<class AWeapon> PickGun;
	mutable float PickAlpha = 0.f;
	mutable double PickTime = 0.0;
	mutable double PickTakenTime = -10.0;
	mutable uint8 PickHeldType = 255;   // what was in hand while the card was up
	mutable bool bPickReplaces = false;
	mutable FVector4f PickHeldStats = FVector4f(0.f, 0.f, 0.f, 0.f);
};
