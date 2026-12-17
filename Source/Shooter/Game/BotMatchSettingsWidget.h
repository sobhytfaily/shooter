// "Play vs Bots" settings panel (T-0020). Built entirely in code, so it needs no Widget Blueprint and can be edited on
// any machine. Opened by UBotMatchSubsystem when the main menu's Play vs Bots button is clicked.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "BotMatchSubsystem.h"
#include "BotMatchSettingsWidget.generated.h"

class UTextBlock;
class UButton;
class UVerticalBox;
class UHorizontalBox;

UCLASS()
class SHOOTER_API UBotMatchSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// Optional: font to match the menu that opened the panel
	void SetBaseFont(const FSlateFontInfo& InFont) { BaseFont = InFont; bHasBaseFont = BaseFont.HasValidFont(); }

	// Shows the panel on top of everything and gives it mouse focus
	void Open(APlayerController* PC);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void BuildTree();
	void Refresh();
	UTextBlock* MakeText(const FString& Text, int32 Size, const FLinearColor& Color);
	UButton* MakeButton(const FString& Label, int32 Size, const FLinearColor& Fill);
	UHorizontalBox* AddRow(UVerticalBox* Parent, const FString& Label, UTextBlock*& OutValue, UButton*& OutPrev, UButton*& OutNext);

	FBotMatchSettings Settings;
	FSlateFontInfo BaseFont;
	bool bHasBaseFont = false;

	UPROPERTY() TObjectPtr<UTextBlock> ModeValue;
	UPROPERTY() TObjectPtr<UTextBlock> MapValue;
	UPROPERTY() TObjectPtr<UTextBlock> BotsValue;
	UPROPERTY() TObjectPtr<UTextBlock> DifficultyValue;
	UPROPERTY() TObjectPtr<UTextBlock> TeamValue;
	UPROPERTY() TObjectPtr<UTextBlock> FillValue;
	UPROPERTY() TObjectPtr<UHorizontalBox> TeamRow;
	UPROPERTY() TObjectPtr<UHorizontalBox> FillRow;

	UPROPERTY() TObjectPtr<UButton> ModePrev;
	UPROPERTY() TObjectPtr<UButton> ModeNext;
	UPROPERTY() TObjectPtr<UButton> MapPrev;
	UPROPERTY() TObjectPtr<UButton> MapNext;
	UPROPERTY() TObjectPtr<UButton> BotsPrev;
	UPROPERTY() TObjectPtr<UButton> BotsNext;
	UPROPERTY() TObjectPtr<UButton> DiffPrev;
	UPROPERTY() TObjectPtr<UButton> DiffNext;
	UPROPERTY() TObjectPtr<UButton> TeamPrev;
	UPROPERTY() TObjectPtr<UButton> TeamNext;
	UPROPERTY() TObjectPtr<UButton> FillPrev;
	UPROPERTY() TObjectPtr<UButton> FillNext;
	UPROPERTY() TObjectPtr<UButton> StartButton;
	UPROPERTY() TObjectPtr<UButton> BackButton;

	UFUNCTION() void OnModePrev();
	UFUNCTION() void OnModeNext();
	UFUNCTION() void OnMapPrev();
	UFUNCTION() void OnMapNext();
	UFUNCTION() void OnBotsPrev();
	UFUNCTION() void OnBotsNext();
	UFUNCTION() void OnDiffPrev();
	UFUNCTION() void OnDiffNext();
	UFUNCTION() void OnTeamCycle();
	UFUNCTION() void OnFillToggle();
	UFUNCTION() void OnStart();
	UFUNCTION() void OnBack();

	void StepMode(int32 Dir);
	void StepMap(int32 Dir);
	void StepDifficulty(int32 Dir);
	void Apply();
	class UBotMatchSubsystem* GetSubsystem() const;
};
