// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ElimAnnouncement.generated.h"

enum class EFeedSide : uint8 { None, Friend, Enemy };

/**
 * One kill-feed row. The Blueprint's text block only sizes / positions the row; the row itself is drawn in NativePaint:
 * [killer]  [marker]  [victim] on a dark strip, flush right, sliding in and fading out.
 */
UCLASS()
class SHOOTER_API UElimAnnouncement : public UUserWidget
{
	GENERATED_BODY()
public:

	void SetElimAnnouncementText(FString AttackerName, FString VictimName);
	void SetHeadShot(bool bIn) { bHeadShot = bIn; }
	/** What did it (AShooterCharacter::LastDamageCause): a knife gets its own mark */
	void SetCause(uint8 Cause);
	/** Team modes: friends are written in blue, enemies in red */
	void SetSides(EFeedSide InKiller, EFeedSide InVictim) { KillerSide = InKiller; VictimSide = InVictim; }
	void SetMessageText(const FString& Message);   // free text (join / leave messages)
	void SetLifetime(float Seconds) { Lifetime = Seconds; }

	UPROPERTY(meta = (BindWidget))
	class UHorizontalBox* AnnouncementBox;

	// Kill feed layout: under the minimap and the numbers (UMatchHudWidget)
	static constexpr float FeedTop = 28.f + 224.f + 8.f + 34.f + 32.f;   // "+1 ELIMINATION" sits in between
	static constexpr float FeedRightMargin = 28.f;
	static constexpr float FeedRowStep = 26.f;

	UPROPERTY(meta = (BindWidget))
	class UTextBlock* AnnouncementText;
protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FString Killer;
	FString Victim;
	FString FreeText;
	bool bIsKill = false;
	bool bHeadShot = false;
	bool bKnife = false;
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> KnifePicture;
	EFeedSide KillerSide = EFeedSide::None;
	EFeedSide VictimSide = EFeedSide::None;
	bool bLocalKiller = false;
	bool bLocalVictim = false;
	double SpawnTime = 0.0;
	float Lifetime = 4.f;
	FSlateFontInfo RowFont;
};
