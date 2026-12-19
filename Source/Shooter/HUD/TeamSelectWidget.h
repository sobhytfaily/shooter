// Before a team match starts: pick a side, over the view of the town from above.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "Shooter/Team.h"
#include "TeamSelectWidget.generated.h"

/** Lives from the moment the level is up until the match starts. Mouse, keys 1 and 2, or the pad's left and right */
UCLASS()
class SHOOTER_API UTeamSelectWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Null when there is nothing to choose: no teams, or already playing */
	static UTeamSelectWidget* Begin(class AShooterPlayerController* Player);
	/** From the owner, every frame: keys, pad, and the end of it */
	bool Update();
	void Close();

	/** The sides have names here only; everywhere else the teams stay green and grey */
	static const TCHAR* SideName(ETeam Team) { return Team == ETeam::ET_GreenTeam ? TEXT("OIL ATTACKERS") : TEXT("OIL DEFENDERS"); }

protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	static ETeam SideOf(int32 Card) { return Card == 0 ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam; }
	/** A point of a panel: U across, V down, both 0 to 1. The panels lean like the lettering */
	FVector2f PanelPoint(const FVector2f& Screen, int32 Card, float U, float V) const;
	static float Fit(const FVector2f& Screen);
	float Shown() const;   // 0 outside the screen, 1 in place
	int32 CardAt(const FGeometry& Geometry, const FVector2D& ScreenPos) const;
	void Pick(int32 Card);

	UPROPERTY()
	TObjectPtr<class AShooterPlayerController> Player;
	UPROPERTY()
	TObjectPtr<class UTexture2D> Pictures[2];
	FSlateBrush Brushes[2];
	FSlateFontInfo BaseFont;
	bool bHasFont = false;
	int32 Hovered = INDEX_NONE;
	float Hover[2] = { 0.f, 0.f };
	float Chosen[2] = { 0.f, 0.f };
	double Opened = 0.0;
	double PickedAt = -100.0;
	bool bLate = false;       // the match is running already
	double CloseAt = 0.0;
};
