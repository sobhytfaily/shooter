// The leaderboard: held open with the scoreboard key during a match, and shown with the result when the match is over.

#pragma once

#include "CoreMinimal.h"
#include "Misc/App.h"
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
	/** The table at once, without waiting for the best player */
	void SkipMoment() { if (SettleAt <= 0.0) SettleAt = FApp::GetCurrentTime(); }
	/** The best player of the match has the screen now */
	static bool IsMoment();

	/** Everybody in the match, best first: the order of the rows */
	static TArray<const class AShooterPlayerState*> Sorted(const UWorld* World);

	/** "FREE FOR ALL", "TEAM DEATHMATCH", "CAPTURE THE FLAG" */
	static FString ModeName(const UObject* WorldContext);

	/** Where the open board ends on the right, 0 when none is on the screen. The kill feed keeps clear of it */
	static float RightEdge();
	/** How far the board is there, 0 to 1: marks in the world step back for it, its rows let them shine through */
	static float Presence();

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
	mutable double SettleAt = 0.0;   // Search and Destroy: the result goes up to its place and the table comes
	mutable TMap<TWeakObjectPtr<const class AShooterPlayerState>, float> DownShown;   // 1: the row lies dimmed with a skull
};
