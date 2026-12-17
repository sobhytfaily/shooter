// "Multiplayer" panel opened from the main menu's MULTIPLAYER button. Replaces the old mode checkboxes and the
// player-count text box with the same look as the Play vs Bots panel: a mode selector, a 2-12 player slider, and
// Host / Find Match buttons. Built entirely in code (no Widget Blueprint). The last choice is saved per user.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "MultiplayerPanel.generated.h"

class UMenu;
class UTextBlock;
class UButton;
class USlider;
class UVerticalBox;

UCLASS()
class MULTIPLAYERSESSIONS_API UMultiplayerPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	static constexpr int32 MinPlayers = 2;
	static constexpr int32 MaxPlayers = 12;

	void Init(UMenu* InMenu, const FSlateFontInfo& InFont);
	void Open(APlayerController* PC);

	// Called by the menu while hosting / searching and when that fails
	void SetBusy(bool bBusy, const FString& Status);

	// Saved choice (also used by the menu before the panel is first opened)
	static FString LoadMatchType();
	static int32 LoadPlayers();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void BuildTree();
	void Refresh();
	void Save() const;
	UTextBlock* MakeText(const FString& Text, int32 Size, const FLinearColor& Color);
	UButton* MakeButton(const FString& Label, int32 Size, bool bPrimary);

	TWeakObjectPtr<UMenu> Menu;
	FSlateFontInfo BaseFont;
	bool bHasBaseFont = false;

	int32 ModeIndex = 0;     // index into the mode table in the .cpp
	int32 Players = 8;

	UPROPERTY() TObjectPtr<UTextBlock> ModeValue;
	UPROPERTY() TObjectPtr<UTextBlock> ModeHint;
	UPROPERTY() TObjectPtr<UTextBlock> PlayersValue;
	UPROPERTY() TObjectPtr<UTextBlock> StatusText;
	UPROPERTY() TObjectPtr<USlider> PlayersSlider;
	UPROPERTY() TObjectPtr<UButton> ModePrev;
	UPROPERTY() TObjectPtr<UButton> ModeNext;
	UPROPERTY() TObjectPtr<UButton> HostButton;
	UPROPERTY() TObjectPtr<UButton> FindButton;
	UPROPERTY() TObjectPtr<UButton> BackButton;

	UFUNCTION() void OnModePrev();
	UFUNCTION() void OnModeNext();
	UFUNCTION() void OnPlayersChanged(float Value);
	UFUNCTION() void OnHost();
	UFUNCTION() void OnFind();
	UFUNCTION() void OnBack();
};
