// The leaderboard: held open with the scoreboard key during a match, and shown with the result when the match is over.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "MatchBoardWidget.generated.h"

UENUM()
enum class EMatchOutcome : uint8 { None, Won, Lost, Draw };

UCLASS()
class SHOOTER_API UMatchBoardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetBaseFont(const FSlateFontInfo& InFont) { BaseFont = InFont; bHasFont = true; }
	/** Plays the opening again */
	void Open();
	/** Turns the board into the end screen */
	void ShowResult(EMatchOutcome InOutcome, const FString& InWinner);
	bool IsResult() const { return bResult; }

	/** "FREE FOR ALL", "TEAM DEATHMATCH", "CAPTURE THE FLAG" */
	static FString ModeName(const UObject* WorldContext);

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FSlateFontInfo BaseFont;
	bool bHasFont = false;
	bool bResult = false;
	EMatchOutcome Outcome = EMatchOutcome::None;
	FString Winner;
	double OpenTime = 0.0;
};
