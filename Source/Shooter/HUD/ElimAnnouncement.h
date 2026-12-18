// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ElimAnnouncement.generated.h"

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
	void SetMessageText(const FString& Message);   // free text (join / leave messages)
	void SetLifetime(float Seconds) { Lifetime = Seconds; }

	UPROPERTY(meta = (BindWidget))
	class UHorizontalBox* AnnouncementBox;

	// Kill feed layout (match HUD cards end at 28 + 50, the "+1 ELIMINATION" pop sits right under them)
	static constexpr float FeedTop = 104.f;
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
	bool bLocalKiller = false;
	bool bLocalVictim = false;
	double SpawnTime = 0.0;
	float Lifetime = 4.f;
	FSlateFontInfo RowFont;
};
