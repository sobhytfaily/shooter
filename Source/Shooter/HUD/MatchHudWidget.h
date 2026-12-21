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
	/** The minimap comes out of its corner and shows the whole level, or goes back */
	void ToggleMap();

	// Top right corner: the map, the player's numbers under it, then the kill feed
	static constexpr float Margin = 28.f;
	static constexpr float Edge = 224.f;
	static constexpr float StatsH = 34.f;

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

	/** Tube sight: darker outside it, shaded glass, etched lines and a lit reticle. MatchHudOptic.cpp */
	void PaintOptic(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Base, FVector2f Glass, float R, float Roll, float Alpha, const FString& Label) const;

	/** The machine gun's magazine: its box with the count, and the belt running out of it into the gun. MatchHudBelt.cpp */
	void PaintBeltBox(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, FVector2f Pos, const class AWeapon* Weapon, int32 Rounds, int32 Cap, bool bLow, float SinceShot) const;

	// MatchHudTop.cpp
	void LoadMap();
	void PaintMinimap(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const;
	void PaintStats(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const;
	void PaintScore(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const;
	// MatchHudSearch.cpp
	void PaintSearch(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const;
	void PaintSearchMap(const struct FHudPaint& P, int32 Layer, TFunctionRef<FVector2f(const FVector&)> ToMap, double Now, float Mark) const;
	mutable int32 AliveShown[2] = { 0, 0 };
	mutable double AlivePop[2] = { -10.0, -10.0 };
	void PaintKill(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const;
	UPROPERTY(Transient)
	FVector2D MapCenter = FVector2D::ZeroVector;   // world place in the middle of the picture, and how much it shows
	float MapSize = 1.f;
	FSlateBrush MapBrush;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> MapLook;
	struct FShotWave { FVector2D At = FVector2D::ZeroVector; float Start = -100.f; };
	mutable TMap<TWeakObjectPtr<const AActor>, FShotWave> ShotWaves;   // enemy gunfire on the minimap
	mutable int32 StatKills = -1;
	mutable double StatPop = -10.0;
	mutable FVector2D MapAt = FVector2D::ZeroVector;   // stays where the player died
	mutable float MapRange = 4200.f;
	mutable double MapTime = 0.0;
	// The big map: a spring carries it between the corner (0) and the middle (1); then its details come in
	mutable bool bMapOpen = false;
	mutable float MapOpen = 0.f;
	mutable float MapPush = 0.f;
	mutable float MapShow = 0.f;
	mutable float MapOpenedAt = 0.f;
	FString MapTitle;
	mutable int32 TeamShown[2] = { -1, -1 };
	mutable double TeamPop[2] = { -10.0, -10.0 };
	mutable float TeamShare[2] = { 0.f, 0.f };   // of the leader's score
	UPROPERTY()
	TObjectPtr<class UTexture2D> TeamPictures[2];
	FSlateBrush TeamFaces[2];

	FSlateFontInfo BaseFont;
	bool bHasFont = false;
	FSlateRoundedBoxBrush RoundBrush = FSlateRoundedBoxBrush(FLinearColor::White, 3.f);
	FSlateRoundedBoxBrush PillBrush = FSlateRoundedBoxBrush(FLinearColor::White, 6.f);

	// Animation state, updated while painting
	mutable int32 LastMag = -1;
	mutable float CrosshairAlpha = 0.f;   // fades in and out instead of popping
	mutable float ScopeShown = 0.f;
	mutable float CrosshairOpen = 1.f;    // 1 = full shape, 0 = dot only
	mutable double CrosshairTime = 0.0;
	mutable float CrosshairBusy = 0.f;    // 1 while reloading / throwing / swapping
	mutable float CrosshairStep = 0.f;    // walk cycle phase
	mutable float CrosshairMove = 0.f;
	mutable FVector2f CrosshairLag = FVector2f::ZeroVector;
	mutable FRotator CrosshairView = FRotator::ZeroRotator;
	mutable double FiredFlashTime = -10.0;
	mutable int32 FiredSlot = -1;
	mutable double ReloadTime = -10.0;
	mutable int32 ReloadFrom = 0;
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
	mutable FString PickHeldName;
	UTexture2D* IconFor(const class AWeapon* Weapon) const;
	mutable uint8 PickHeldType = 255;   // what was in hand while the card was up
	mutable bool bPickReplaces = false;
	mutable FVector4f PickHeldStats = FVector4f(0.f, 0.f, 0.f, 0.f);
};
