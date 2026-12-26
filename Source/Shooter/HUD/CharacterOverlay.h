// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CharacterOverlay.generated.h"

// Forward declarations
class UTextBlock;
class UImage;
class UWidgetAnimation;

/**
 * 
 */
UCLASS()
class SHOOTER_API UCharacterOverlay : public UUserWidget
{
	GENERATED_BODY()
	

public:

	UPROPERTY(meta = (BindWidget))
		class UImage* LowHealth;

	UPROPERTY(meta = (BindWidget))
		 UTextBlock* ScoreAmount;

	UPROPERTY(meta = (BindWidget))
		UTextBlock* GreenTeamScore;

	UPROPERTY(meta = (BindWidget))
		UTextBlock* GreyTeamScore;

	UPROPERTY(meta = (BindWidget))
		UTextBlock* DeathAmount;

	UPROPERTY(meta = (BindWidget))
		UTextBlock* ScoreSpacerText;

	UPROPERTY(meta = (BindWidget))
		UTextBlock* WeaponAmmoAmount;
	UPROPERTY(meta = (BindWidget))
		UTextBlock* CarriedWeaponAmmount;

	UPROPERTY(meta = (BindWidget))
		UTextBlock* MatchCountDownText;

	UPROPERTY(meta = (BindWidget))
		UTextBlock* GernadeText;

	UPROPERTY(meta = (BindWidget))
		UTextBlock* SmokeGernadeText;

	UPROPERTY(meta = (BindWidget))
		 UImage* HighPingImage;

	UPROPERTY(meta = (BindWidgetAnim), Transient)
		UWidgetAnimation* HighPingAnimation;

	UPROPERTY(meta = (BindWidget))
		 UImage* DamageIndicator;
private:
	// Code-drawn magazine / weapon / grenades / kills-deaths layer (replaces the old readouts above)
	UPROPERTY(Transient)
	TObjectPtr<class UMatchHudWidget> MatchHud;
	UPROPERTY()
	TObjectPtr<class UBloodOverlay> Blood;

public:
	void ToggleMap();
	const class UMatchHudWidget* GetMatchHud() const { return MatchHud; }
	// On screens wider than 21:9 the corner readouts move in by this much, so they stay in sight
	static float SideInset(const FVector2D& Size) { return FMath::Max(0.f, float(Size.X - Size.Y * 2.4) * 0.5f); }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};
