// The hosting page, opened with CREATE MATCH in the server list: mode, player count, public or private (with a code to
// hand out) and bots for the empty places. Built entirely in code (no Widget Blueprint). The last choice is saved per user.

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
	static bool LoadPrivate();
	// Skill of the bots that fill the empty places of a match I host, -1 = no bots
	static int32 LoadBotSkill();

	static FString GetModeName(const FString& MatchType);
	static FString GetModeType(int32 Index);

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
	bool bPrivate = false;
	int32 BotSkill = -1;
	FString Code;
	void AddPicker(class UVerticalBox* Column, const FString& Label, TObjectPtr<UTextBlock>& Value, TObjectPtr<UButton>& Prev, TObjectPtr<UButton>& Next, TObjectPtr<UTextBlock>& Hint);

	UPROPERTY() TObjectPtr<UTextBlock> ModeValue;
	UPROPERTY() TObjectPtr<UTextBlock> ModeHint;
	UPROPERTY() TObjectPtr<UTextBlock> PlayersValue;
	UPROPERTY() TObjectPtr<UTextBlock> StatusText;
	UPROPERTY() TObjectPtr<USlider> PlayersSlider;
	UPROPERTY() TObjectPtr<UButton> ModePrev;
	UPROPERTY() TObjectPtr<UButton> ModeNext;
	UPROPERTY() TObjectPtr<UButton> HostButton;
	UPROPERTY() TObjectPtr<UTextBlock> AccessValue;
	UPROPERTY() TObjectPtr<UTextBlock> AccessHint;
	UPROPERTY() TObjectPtr<UButton> AccessPrev;
	UPROPERTY() TObjectPtr<UButton> AccessNext;
	UPROPERTY() TObjectPtr<UTextBlock> BotsValue;
	UPROPERTY() TObjectPtr<UTextBlock> BotsHint;
	UPROPERTY() TObjectPtr<UButton> BotsPrev;
	UPROPERTY() TObjectPtr<UButton> BotsNext;
	UPROPERTY() TObjectPtr<UButton> BackButton;

	UFUNCTION() void OnModePrev();
	UFUNCTION() void OnModeNext();
	UFUNCTION() void OnPlayersChanged(float Value);
	UFUNCTION() void OnHost();
	UFUNCTION() void OnAccess();
	UFUNCTION() void OnBotsPrev() { StepBots(-1); }
	UFUNCTION() void OnBotsNext() { StepBots(1); }
	void StepBots(int32 Step);
	UFUNCTION() void OnBack();
};
