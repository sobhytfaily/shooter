// Settings screen, built entirely in code (no Widget Blueprint). Opened by the menu of a match (UReturnToMainMenu)
// and by the main menu; it closes itself.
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
class USettingsWidget;

// What every row of the settings has: a ground that shows where the mouse is, and where a controller stands
UCLASS(Abstract)
class SHOOTER_API USettingsRow : public UUserWidget
{
	GENERATED_BODY()
public:
	void Mark(bool bNow) { bMarked = bNow; Paint(); }
protected:
	void Hover(bool bNow) { bUnderMouse = bNow; Paint(); }
	// The name at the left, with the gold dash that grows in front of it while the row is the one in question
	void AddLabel(class UHorizontalBox* Row, const FString& Label, const FSlateFontInfo& Font);
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	UPROPERTY() TObjectPtr<UBorder> Background;
private:
	void Paint();
	bool bMarked = false, bUnderMouse = false;
	float Lit = 0.f;
	UPROPERTY() TObjectPtr<class USizeBox> Dash;
	UPROPERTY() TObjectPtr<UTextBlock> Name;
};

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
class SHOOTER_API USettingsDropdownRow : public USettingsRow
{
	GENERATED_BODY()
public:
	void Setup(const FString& Label, const TArray<FString>& InOptions, int32 InIndex, TFunction<void(int32)> InOnChanged,
		const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont);
	void Select(int32 NewIndex);
protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void NativeOnFocusLost(const FFocusEvent& Event) override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;
private:
	void SetOpen(bool bOpen);
	void RebuildList();
	TArray<FString> Options;
	int32 Index = 0;
	int32 Marked = 0;   // where a controller or the arrow keys stand in the open list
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
class SHOOTER_API USettingsSelectorRow : public USettingsRow
{
	GENERATED_BODY()
public:
	void Setup(const FString& Label, const TArray<FString>& InOptions, int32 InIndex, TFunction<void(int32)> InOnChanged,
		const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont);
	void SetIndex(int32 NewIndex);   // updates the display only (no callback)
	void SetQuality(int32 Level);    // the same for a quality; below 0: the parts differ, so it is none of them
	int32 GetIndex() const { return Index; }
	UWidget* GetFocusTarget() const;

protected:
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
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
	UPROPERTY() TObjectPtr<UTextBlock> ValueText;
	UPROPERTY() TObjectPtr<UButton> PrevButton;
	UPROPERTY() TObjectPtr<UButton> NextButton;
};

// "LABEL   ----|----   VALUE" row
UCLASS()
class SHOOTER_API USettingsSliderRow : public USettingsRow
{
	GENERATED_BODY()
public:
	void Setup(const FString& Label, float Min, float Max, float Value, TFunction<FString(float)> InFormat, TFunction<void(float)> InOnChanged,
		const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont);
	UWidget* GetFocusTarget() const;
protected:
	virtual void NativeOnRemovedFromFocusPath(const FFocusEvent& Event) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;
private:
	UFUNCTION() void OnSlide(float Normalized);
	UFUNCTION() void OnDone();
	float Low = 0.f, High = 1.f;
	TFunction<FString(float)> Format;
	TFunction<void(float)> OnChanged;
	UPROPERTY() TObjectPtr<USlider> Slider;
	UPROPERTY() TObjectPtr<UTextBlock> ValueText;
};

// A tab of the settings screen
UCLASS()
class SHOOTER_API USettingsTab : public UUserWidget
{
	GENERATED_BODY()
public:
	void Setup(const FString& Label, const FSlateFontInfo& Font, TFunction<void()> InOnPicked);
	void SetActive(bool bNow);
protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;
private:
	void Refresh();
	bool bActive = false, bHovered = false;
	TFunction<void()> OnPicked;
	UPROPERTY() TObjectPtr<UTextBlock> Text;
	UPROPERTY() TObjectPtr<UBorder> Line;
};

// "ACTION   [ KEY ]" row: click it, then press the new key
UCLASS()
class SHOOTER_API USettingsKeyRow : public USettingsRow
{
	GENERATED_BODY()
public:
	void Setup(USettingsWidget* InOwner, int32 InBinding, bool bInGamepad, const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont);
	void Refresh();
protected:
	virtual FReply NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnFocusLost(const FFocusEvent& Event) override;
	virtual void NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& Event) override;
private:
	void Take(const FKey& Key);
	void Listen(bool bNow);
	int32 Binding = 0;
	bool bGamepad = false;
	bool bListening = false;
	TWeakObjectPtr<USettingsWidget> Owner;
	UPROPERTY() TObjectPtr<UBorder> Chip;
	UPROPERTY() TObjectPtr<UTextBlock> KeyText;
};

UCLASS()
class SHOOTER_API USettingsWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	// Adds a button to the footer
	UButton* AddFooterButton(const FString& Label, bool bPrimary);

	/** 0 video, 1 audio, 2 controls, 3 keyboard, 4 controller */
	void ShowTab(int32 Index);
	/** LB and RB go through the tabs. Unhandled for every other key */
	FReply TurnPage(const FKey& Key);
	/** A key changed: all rows show their keys again, with a word about a swap */
	void OnKeysChanged(const TCHAR* Traded);
	/** What the line above the footer says */
	void SetHint(const FString& Text);

	// Opens the screen on top of the main menu with a Back button
	static USettingsWidget* Open(APlayerController* PC);

protected:
	virtual void NativeOnInitialized() override;

private:
	TWeakObjectPtr<USettingsRow> MarkedRow;
	void BuildLayout();
	void BuildSettings(UVerticalBox* Body);
	void BuildAudio(UVerticalBox* Body);
	void BuildControlOptions(UVerticalBox* Body);
	void BuildKeys(UVerticalBox* Body, bool bGamepad);
	void BuildUpscalingRows();
	void BuildResolutionRow();
	void RefreshDisplay();
	UFUNCTION() void OnKeepClicked();
	/** What a controller stands on first after a change of tab */
	UWidget* GetFirstRow(int32 Tab) const;
	int32 ShownTab = 0;
	FIntPoint ShownSize = FIntPoint::ZeroValue;
	int32 ShownMode = INDEX_NONE;
	void AddSection(UVerticalBox* Body, const FString& Title);
	USettingsSelectorRow* AddSelectorRow(UVerticalBox* Body, const FString& Label, const TArray<FString>& Options, int32 Index, TFunction<void(int32)> OnChanged);
	USettingsDropdownRow* AddDropdownRow(UVerticalBox* Body, const FString& Label, const TArray<FString>& Options, int32 Index, TFunction<void(int32)> OnChanged);
	UTextBlock* MakeText(const FString& Text, const FSlateFontInfo& Font, const FLinearColor& Color);
	static FSlateFontInfo Display(int32 Size);
	static FSlateFontInfo Caps();
	static FSlateFontInfo Body(int32 Size, bool bBold = false);
	void StyleFooterButton(UButton* Button, const FString& Label, bool bPrimary);
	void RefreshScalabilityRows();

	USettingsSliderRow* AddSliderRow(UVerticalBox* Box, const FString& Label, float Min, float Max, float Value, TFunction<FString(float)> Format, TFunction<void(float)> OnChanged);
	void RefreshLook();
	UFUNCTION() void OnBackClicked();
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void NativeOnFocusChanging(const FWeakWidgetPath& Previous, const FWidgetPath& Path, const FFocusEvent& Event) override;


	UPROPERTY() TObjectPtr<UTextBlock> TitleText;
	UPROPERTY() TObjectPtr<UHorizontalBox> Footer;
	UPROPERTY() TArray<TObjectPtr<USettingsTab>> Tabs;
	UPROPERTY() TArray<TObjectPtr<UScrollBox>> Pages;
	UPROPERTY() TArray<TObjectPtr<USettingsKeyRow>> KeyRows;
	UPROPERTY() TObjectPtr<UTextBlock> HintText;
	UPROPERTY() TArray<TObjectPtr<USettingsSelectorRow>> ScalabilityRows;   // per-feature quality rows, refreshed when Overall changes
	UPROPERTY() TObjectPtr<USettingsSelectorRow> OverallRow;
	UPROPERTY() TObjectPtr<UVerticalBox> UpscalingBox;
	UPROPERTY() TObjectPtr<USettingsSelectorRow> ModeRow;
	UPROPERTY() TObjectPtr<UVerticalBox> ResolutionBox;
	UPROPERTY() TObjectPtr<UHorizontalBox> KeepRow;   // "keep this picture?", only after a change to exclusive full screen
	UPROPERTY() TObjectPtr<UTextBlock> KeepText;
};
