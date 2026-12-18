// Settings screen, built entirely in code (no Widget Blueprint). Used by the in-game Esc menu (UReturnToMainMenu
// embeds it and adds Resume / Leave Match to the footer) and by the main menu's Settings button.
//
// Adding a setting = one AddSelectorRow(...) call in USettingsWidget::BuildSettings with a label, the option names,
// the current index and a lambda that applies + saves the choice.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "SettingsWidget.generated.h"

class UTextBlock;
class UButton;
class UBorder;
class UVerticalBox;
class UHorizontalBox;
class USlider;
class UScrollBox;

class USettingsDropdownRow;

// One clickable entry in a dropdown list
UCLASS()
class SHOOTER_API USettingsDropdownItem : public UUserWidget
{
	GENERATED_BODY()
public:
	void Setup(USettingsDropdownRow* InOwner, int32 InIndex, const FString& Text, const FSlateFontInfo& Font, bool bSelected);
protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;
private:
	TWeakObjectPtr<USettingsDropdownRow> Owner;
	int32 Index = 0;
	bool bIsSelected = false;
	UPROPERTY() TObjectPtr<UBorder> Background;
};

// "LABEL   [ VALUE  v ]" row that opens an inline list of all options
UCLASS()
class SHOOTER_API USettingsDropdownRow : public UUserWidget
{
	GENERATED_BODY()
public:
	void Setup(const FString& Label, const TArray<FString>& InOptions, int32 InIndex, TFunction<void(int32)> InOnChanged,
		const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont);
	void Select(int32 NewIndex);
protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;
private:
	void SetOpen(bool bOpen);
	void RebuildList();
	TArray<FString> Options;
	int32 Index = 0;
	bool bListOpen = false;
	FSlateFontInfo ItemFont;
	TFunction<void(int32)> OnChanged;
	UPROPERTY() TObjectPtr<UBorder> Header;
	UPROPERTY() TObjectPtr<UTextBlock> ValueText;
	UPROPERTY() TObjectPtr<UBorder> ListPanel;
	UPROPERTY() TObjectPtr<UVerticalBox> ListBox;
};

// One "LABEL   <  VALUE  >" row
UCLASS()
class SHOOTER_API USettingsSelectorRow : public UUserWidget
{
	GENERATED_BODY()
public:
	void Setup(const FString& Label, const TArray<FString>& InOptions, int32 InIndex, TFunction<void(int32)> InOnChanged,
		const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont);
	void SetIndex(int32 NewIndex);   // updates the display only (no callback)
	int32 GetIndex() const { return Index; }

protected:
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;

private:
	UFUNCTION() void OnPrev();
	UFUNCTION() void OnNext();
	void Step(int32 Dir);
	void Refresh();

	TArray<FString> Options;
	int32 Index = 0;
	TFunction<void(int32)> OnChanged;
	UPROPERTY() TObjectPtr<UBorder> Background;
	UPROPERTY() TObjectPtr<UTextBlock> ValueText;
	UPROPERTY() TObjectPtr<UButton> PrevButton;
	UPROPERTY() TObjectPtr<UButton> NextButton;
};

UCLASS()
class SHOOTER_API USettingsWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// Small amber line above the title ("PAUSED" in game, "OPTIONS" in the main menu)
	void SetKicker(const FString& Text);
	// Font for headings (the game's display font); labels/values use a clean sans
	void SetDisplayFont(const FSlateFontInfo& Font);
	// Adds a button to the footer (styled by the theme). Existing buttons (e.g. a bound Leave button) can be moved in.
	UButton* AddFooterButton(const FString& Label, bool bPrimary);
	void AddExistingFooterButton(UButton* Button, const FString& Label, bool bPrimary);
	// Flexible gap: buttons added after it sit at the right edge of the footer
	void AddFooterSpacer();

	// Opens the screen on top of the main menu with a Back button
	static USettingsWidget* OpenFromMainMenu(APlayerController* PC, const FSlateFontInfo& DisplayFont);

protected:
	virtual void NativeOnInitialized() override;

private:
	void BuildLayout();
	void BuildSettings(UVerticalBox* Body);
	void BuildUpscalingRows();
	void BuildControls(UVerticalBox* Column);
	void AddSection(UVerticalBox* Body, const FString& Title);
	USettingsSelectorRow* AddSelectorRow(UVerticalBox* Body, const FString& Label, const TArray<FString>& Options, int32 Index, TFunction<void(int32)> OnChanged);
	USettingsDropdownRow* AddDropdownRow(UVerticalBox* Body, const FString& Label, const TArray<FString>& Options, int32 Index, TFunction<void(int32)> OnChanged);
	UTextBlock* MakeText(const FString& Text, const FSlateFontInfo& Font, const FLinearColor& Color);
	FSlateFontInfo Display(int32 Size) const;
	static FSlateFontInfo Body(int32 Size, bool bBold = false);
	void StyleFooterButton(UButton* Button, const FString& Label, bool bPrimary);
	void RefreshScalabilityRows();

	UFUNCTION() void OnSensitivityChanged(float Value);
	UFUNCTION() void OnSensitivityCaptureEnd();
	UFUNCTION() void OnFovChanged(float Value);
	// Slider row in the settings style; returns the slider and its value label
	USlider* AddSliderRow(UVerticalBox* Box, const FString& Label, float Normalized, const FString& ValueText, UTextBlock*& OutValue);
	UFUNCTION() void OnBackClicked();

	FSlateFontInfo DisplayFont;
	bool bHasDisplayFont = false;

	UPROPERTY() TObjectPtr<UTextBlock> KickerText;
	UPROPERTY() TObjectPtr<UTextBlock> TitleText;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> HeadingTexts;
	UPROPERTY() TObjectPtr<UHorizontalBox> Footer;
	UPROPERTY() TObjectPtr<USlider> SensitivitySlider;
	UPROPERTY() TObjectPtr<UTextBlock> SensitivityValue;
	UPROPERTY() TObjectPtr<USlider> FovSlider;
	UPROPERTY() TObjectPtr<UTextBlock> FovValue;
	UPROPERTY() TArray<TObjectPtr<USettingsSelectorRow>> ScalabilityRows;   // per-feature quality rows, refreshed when Overall changes
	UPROPERTY() TObjectPtr<USettingsSelectorRow> OverallRow;
	UPROPERTY() TObjectPtr<UVerticalBox> UpscalingBox;
};
