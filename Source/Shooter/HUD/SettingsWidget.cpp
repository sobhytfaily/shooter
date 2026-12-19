#include "SettingsWidget.h"
#include "ShooterUITheme.h"
#include "UpscalingSettings.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"

namespace SettingsUI
{
	const FLinearColor Label(0.62f, 0.62f, 0.6f, 1.f);
	const TArray<FString> Quality = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC") };
	const TArray<FString> OffOn = { TEXT("OFF"), TEXT("ON") };

	FButtonStyle ArrowStyle()
	{
		FButtonStyle S;
		S.SetNormal(FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.05f), 2.f));
		S.SetHovered(FShooterUITheme::MakePanelBrush(FShooterUITheme::AccentSoft, 2.f, 1.f, FShooterUITheme::Accent));
		S.SetPressed(FShooterUITheme::MakePanelBrush(FShooterUITheme::Accent, 2.f));
		S.SetNormalPadding(FMargin(10.f, 2.f));
		S.SetPressedPadding(FMargin(10.f, 3.f, 10.f, 1.f));
		return S;
	}

	UGameUserSettings* GUS() { return UGameUserSettings::GetGameUserSettings(); }
	void ApplyAndSave(bool bResolution)
	{
		if (UGameUserSettings* S = GUS())
		{
			if (bResolution) S->ApplyResolutionSettings(false);
			S->ApplyNonResolutionSettings();
			S->SaveSettings();
		}
		// Scalability changes reset the resolution scale: re-apply the chosen upscaling mode on top
		ShooterUpscaling::ApplySaved();
	}
}

// ============================================================ Selector row

void USettingsSelectorRow::Setup(const FString& Label, const TArray<FString>& InOptions, int32 InIndex, TFunction<void(int32)> InOnChanged,
	const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont)
{
	Options = InOptions;
	Index = FMath::Clamp(InIndex, 0, FMath::Max(0, Options.Num() - 1));
	OnChanged = MoveTemp(InOnChanged);
	if (!WidgetTree) return;

	Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
	Background->SetPadding(FMargin(14.f, 5.f, 6.f, 5.f));
	WidgetTree->RootWidget = Background;

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Background->SetContent(Row);

	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>();
	LabelText->SetText(FText::FromString(Label));
	LabelText->SetFont(LabelFont);
	LabelText->SetColorAndOpacity(FSlateColor(SettingsUI::Label));
	UHorizontalBoxSlot* LS = Row->AddChildToHorizontalBox(LabelText);
	LS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LS->SetVerticalAlignment(VAlign_Center);

	auto MakeArrow = [&](const TCHAR* Glyph)
	{
		UButton* B = WidgetTree->ConstructWidget<UButton>();
		B->SetStyle(SettingsUI::ArrowStyle());
		UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
		T->SetText(FText::FromString(Glyph));
		T->SetFont(ValueFont);
		T->SetColorAndOpacity(FSlateColor(FShooterUITheme::Text));
		B->AddChild(T);
		return B;
	};
	PrevButton = MakeArrow(TEXT("<"));
	Row->AddChildToHorizontalBox(PrevButton)->SetVerticalAlignment(VAlign_Center);

	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
	ValueBox->SetWidthOverride(230.f);
	ValueText = WidgetTree->ConstructWidget<UTextBlock>();
	ValueText->SetFont(ValueFont);
	ValueText->SetColorAndOpacity(FSlateColor(FShooterUITheme::Text));
	ValueText->SetJustification(ETextJustify::Center);
	ValueBox->AddChild(ValueText);
	Row->AddChildToHorizontalBox(ValueBox)->SetVerticalAlignment(VAlign_Center);

	NextButton = MakeArrow(TEXT(">"));
	Row->AddChildToHorizontalBox(NextButton)->SetVerticalAlignment(VAlign_Center);

	PrevButton->OnClicked.AddDynamic(this, &USettingsSelectorRow::OnPrev);
	NextButton->OnClicked.AddDynamic(this, &USettingsSelectorRow::OnNext);
	Refresh();
}

void USettingsSelectorRow::Refresh()
{
	if (ValueText && Options.IsValidIndex(Index)) ValueText->SetText(FText::FromString(Options[Index]));
}

void USettingsSelectorRow::SetIndex(int32 NewIndex)
{
	Index = FMath::Clamp(NewIndex, 0, FMath::Max(0, Options.Num() - 1));
	Refresh();
}

void USettingsSelectorRow::Step(int32 Dir)
{
	if (Options.Num() == 0) return;
	Index = (Index + Dir + Options.Num()) % Options.Num();
	Refresh();
	if (OnChanged) OnChanged(Index);
}

void USettingsSelectorRow::OnPrev() { Step(-1); }
void USettingsSelectorRow::OnNext() { Step(1); }

void USettingsSelectorRow::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	if (Background) Background->SetBrush(FShooterUITheme::MakeButtonStyle(false).Normal);
}

void USettingsSelectorRow::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	if (Background) Background->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
}

// ============================================================ Dropdown row

void USettingsDropdownItem::Setup(USettingsDropdownRow* InOwner, int32 InIndex, const FString& Text, const FSlateFontInfo& Font, bool bSelected)
{
	Owner = InOwner; Index = InIndex; bIsSelected = bSelected;
	if (!WidgetTree) return;
	Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrush(FShooterUITheme::MakePanelBrush(bSelected ? FShooterUITheme::AccentSoft : FLinearColor::Transparent, 0.f));
	Background->SetPadding(FMargin(12.f, 4.f));
	WidgetTree->RootWidget = Background;
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
	T->SetText(FText::FromString(Text));
	T->SetFont(Font);
	T->SetColorAndOpacity(FSlateColor(bSelected ? FShooterUITheme::Accent : FShooterUITheme::Text));
	T->SetJustification(ETextJustify::Center);
	Background->SetContent(T);
}

FReply USettingsDropdownItem::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton && Owner.IsValid())
	{
		Owner->Select(Index);
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(Geometry, Event);
}

void USettingsDropdownItem::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	if (Background) Background->SetBrush(FShooterUITheme::MakeButtonStyle(false).Normal);
}

void USettingsDropdownItem::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	if (Background) Background->SetBrush(FShooterUITheme::MakePanelBrush(bIsSelected ? FShooterUITheme::AccentSoft : FLinearColor::Transparent, 0.f));
}

void USettingsDropdownRow::Setup(const FString& Label, const TArray<FString>& InOptions, int32 InIndex, TFunction<void(int32)> InOnChanged,
	const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont)
{
	Options = InOptions;
	Index = FMath::Clamp(InIndex, 0, FMath::Max(0, Options.Num() - 1));
	OnChanged = MoveTemp(InOnChanged);
	ItemFont = LabelFont;
	if (!WidgetTree) return;

	UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();
	WidgetTree->RootWidget = Root;

	Header = WidgetTree->ConstructWidget<UBorder>();
	Header->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
	Header->SetPadding(FMargin(14.f, 5.f, 6.f, 5.f));
	Root->AddChildToVerticalBox(Header);

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Header->SetContent(Row);
	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>();
	LabelText->SetText(FText::FromString(Label));
	LabelText->SetFont(LabelFont);
	LabelText->SetColorAndOpacity(FSlateColor(SettingsUI::Label));
	UHorizontalBoxSlot* LS = Row->AddChildToHorizontalBox(LabelText);
	LS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LS->SetVerticalAlignment(VAlign_Center);

	// Value box, same width as a selector row's "<  VALUE  >"
	USizeBox* ValueSize = WidgetTree->ConstructWidget<USizeBox>();
	ValueSize->SetWidthOverride(290.f);
	UBorder* ValueFrame = WidgetTree->ConstructWidget<UBorder>();
	ValueFrame->SetBrush(FShooterUITheme::MakePanelBrush(FShooterUITheme::Glass, 2.f, 1.f, FShooterUITheme::GlassLight));
	ValueFrame->SetPadding(FMargin(12.f, 3.f));
	ValueSize->AddChild(ValueFrame);
	UHorizontalBox* ValueRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	ValueFrame->SetContent(ValueRow);
	ValueText = WidgetTree->ConstructWidget<UTextBlock>();
	ValueText->SetFont(ValueFont);
	ValueText->SetColorAndOpacity(FSlateColor(FShooterUITheme::Text));
	ValueText->SetJustification(ETextJustify::Center);
	UHorizontalBoxSlot* VS = ValueRow->AddChildToHorizontalBox(ValueText);
	VS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	VS->SetVerticalAlignment(VAlign_Center);
	UTextBlock* Caret = WidgetTree->ConstructWidget<UTextBlock>();
	Caret->SetText(FText::FromString(TEXT("v")));
	Caret->SetFont(ValueFont);
	Caret->SetColorAndOpacity(FSlateColor(FShooterUITheme::Accent));
	ValueRow->AddChildToHorizontalBox(Caret)->SetVerticalAlignment(VAlign_Center);
	Row->AddChildToHorizontalBox(ValueSize)->SetVerticalAlignment(VAlign_Center);

	// Inline list, right-aligned under the value box
	ListPanel = WidgetTree->ConstructWidget<UBorder>();
	ListPanel->SetBrush(FShooterUITheme::MakePanelBrush(FShooterUITheme::Glass, 2.f, 1.f, FShooterUITheme::AccentSoft));
	ListPanel->SetPadding(FMargin(2.f));
	ListPanel->SetVisibility(ESlateVisibility::Collapsed);
	USizeBox* ListSize = WidgetTree->ConstructWidget<USizeBox>();
	ListSize->SetWidthOverride(290.f);
	ListSize->SetMaxDesiredHeight(260.f);
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	ListBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Scroll->AddChild(ListBox);
	ListSize->AddChild(Scroll);
	ListPanel->SetContent(ListSize);
	UVerticalBoxSlot* LPS = Root->AddChildToVerticalBox(ListPanel);
	LPS->SetHorizontalAlignment(HAlign_Right);
	LPS->SetPadding(FMargin(0.f, 0.f, 6.f, 4.f));

	if (Options.IsValidIndex(Index)) ValueText->SetText(FText::FromString(Options[Index]));
}

void USettingsDropdownRow::RebuildList()
{
	if (!ListBox) return;
	ListBox->ClearChildren();
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		USettingsDropdownItem* Item = CreateWidget<USettingsDropdownItem>(this, USettingsDropdownItem::StaticClass());
		if (!Item) continue;
		Item->Setup(this, i, Options[i], ItemFont, i == Index);
		ListBox->AddChildToVerticalBox(Item);
	}
}

void USettingsDropdownRow::SetOpen(bool bOpen)
{
	bListOpen = bOpen;
	if (bOpen) RebuildList();
	if (ListPanel) ListPanel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void USettingsDropdownRow::Select(int32 NewIndex)
{
	SetOpen(false);
	if (!Options.IsValidIndex(NewIndex)) return;
	const bool bChanged = NewIndex != Index;
	Index = NewIndex;
	if (ValueText) ValueText->SetText(FText::FromString(Options[Index]));
	if (bChanged && OnChanged) OnChanged(Index);
}

FReply USettingsDropdownRow::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		SetOpen(!bListOpen);
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(Geometry, Event);
}

void USettingsDropdownRow::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	if (Header) Header->SetBrush(FShooterUITheme::MakeButtonStyle(false).Normal);
}

void USettingsDropdownRow::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	if (Header) Header->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
}

// ============================================================ Slider row

void USettingsSliderRow::Setup(const FString& Label, float Min, float Max, float Value, TFunction<FString(float)> InFormat, TFunction<void(float)> InOnChanged,
	const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont)
{
	Low = Min; High = Max;
	Format = MoveTemp(InFormat);
	OnChanged = MoveTemp(InOnChanged);
	if (!WidgetTree) return;
	Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
	Background->SetPadding(FMargin(14.f, 8.f, 6.f, 8.f));
	WidgetTree->RootWidget = Background;
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Background->SetContent(Row);
	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>();
	LabelText->SetText(FText::FromString(Label));
	LabelText->SetFont(LabelFont);
	LabelText->SetColorAndOpacity(FSlateColor(SettingsUI::Label));
	UHorizontalBoxSlot* LS = Row->AddChildToHorizontalBox(LabelText);
	LS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LS->SetVerticalAlignment(VAlign_Center);

	Slider = WidgetTree->ConstructWidget<USlider>();
	Slider->SetValue(FMath::GetMappedRangeValueClamped(FVector2D(Low, High), FVector2D(0.f, 1.f), Value));
	Slider->SetStepSize(0.01f);
	FSliderStyle Style = Slider->GetWidgetStyle();
	FSlateBrush Bar = FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.18f), 1.f);
	Bar.ImageSize = FVector2D(4.f, 3.f);
	Style.SetNormalBarImage(Bar);
	Style.SetHoveredBarImage(Bar);
	FSlateBrush Thumb = FShooterUITheme::MakePanelBrush(FShooterUITheme::Accent, 1.f);
	Thumb.ImageSize = FVector2D(8.f, 20.f);
	Style.SetNormalThumbImage(Thumb);
	Style.SetHoveredThumbImage(Thumb);
	Slider->SetWidgetStyle(Style);
	USizeBox* SliderBox = WidgetTree->ConstructWidget<USizeBox>();
	SliderBox->SetWidthOverride(230.f);
	SliderBox->AddChild(Slider);
	Row->AddChildToHorizontalBox(SliderBox)->SetVerticalAlignment(VAlign_Center);

	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
	ValueBox->SetWidthOverride(70.f);
	ValueText = WidgetTree->ConstructWidget<UTextBlock>();
	ValueText->SetText(FText::FromString(Format(Value)));
	ValueText->SetFont(ValueFont);
	ValueText->SetColorAndOpacity(FSlateColor(FShooterUITheme::Accent));
	ValueText->SetJustification(ETextJustify::Right);
	ValueBox->AddChild(ValueText);
	Row->AddChildToHorizontalBox(ValueBox)->SetVerticalAlignment(VAlign_Center);
	Slider->OnValueChanged.AddDynamic(this, &USettingsSliderRow::OnSlide);
	Slider->OnMouseCaptureEnd.AddDynamic(this, &USettingsSliderRow::OnDone);
	Slider->OnControllerCaptureEnd.AddDynamic(this, &USettingsSliderRow::OnDone);
}

void USettingsSliderRow::OnSlide(float Normalized)
{
	const float Value = FMath::Lerp(Low, High, Normalized);
	if (ValueText) ValueText->SetText(FText::FromString(Format(Value)));
	if (OnChanged) OnChanged(Value);
}

void USettingsSliderRow::OnDone()
{
	// Written to disk once the drag ends, not on every step
	if (GConfig) GConfig->Flush(false, GGameUserSettingsIni);
}

void USettingsSliderRow::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	if (Background) Background->SetBrush(FShooterUITheme::MakeButtonStyle(false).Normal);
}

void USettingsSliderRow::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	if (Background) Background->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
}

// ============================================================ Tab

void USettingsTab::Setup(const FString& Label, const FSlateFontInfo& Font, TFunction<void()> InOnPicked)
{
	OnPicked = MoveTemp(InOnPicked);
	if (!WidgetTree) return;
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
	Root->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.01f), 0.f));
	Root->SetPadding(FMargin(0.f, 2.f, 26.f, 0.f));
	WidgetTree->RootWidget = Root;
	UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
	Root->SetContent(Col);
	Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetText(FText::FromString(Label));
	Text->SetFont(Font);
	Col->AddChildToVerticalBox(Text);
	USizeBox* LineBox = WidgetTree->ConstructWidget<USizeBox>();
	LineBox->SetHeightOverride(3.f);
	Line = WidgetTree->ConstructWidget<UBorder>();
	LineBox->AddChild(Line);
	Col->AddChildToVerticalBox(LineBox)->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));
	Refresh();
}

void USettingsTab::SetTabFont(const FSlateFontInfo& Font) { if (Text) Text->SetFont(Font); }
void USettingsTab::SetActive(bool bNow) { bActive = bNow; Refresh(); }

void USettingsTab::Refresh()
{
	if (Text) Text->SetColorAndOpacity(FSlateColor(bActive ? FShooterUITheme::Accent : bHovered ? FShooterUITheme::Text : SettingsUI::Label));
	if (Line) Line->SetBrushColor(bActive ? FShooterUITheme::Accent : bHovered ? FLinearColor(1.f, 1.f, 1.f, 0.35f) : FLinearColor::Transparent);
}

FReply USettingsTab::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return Super::NativeOnMouseButtonDown(Geometry, Event);
	if (OnPicked) OnPicked();
	return FReply::Handled();
}

void USettingsTab::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event) { Super::NativeOnMouseEnter(Geometry, Event); bHovered = true; Refresh(); }
void USettingsTab::NativeOnMouseLeave(const FPointerEvent& Event) { Super::NativeOnMouseLeave(Event); bHovered = false; Refresh(); }

// ============================================================ Key row

void USettingsKeyRow::Setup(USettingsWidget* InOwner, int32 InBinding, bool bInGamepad, const FSlateFontInfo& LabelFont, const FSlateFontInfo& ValueFont)
{
	Owner = InOwner; Binding = InBinding; bGamepad = bInGamepad;
	SetIsFocusable(true);
	if (!WidgetTree) return;
	Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
	Background->SetPadding(FMargin(14.f, 3.f, 6.f, 3.f));
	WidgetTree->RootWidget = Background;
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Background->SetContent(Row);
	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>();
	LabelText->SetText(FText::FromString(ShooterBindings::GetAll()[Binding].Label));
	LabelText->SetFont(LabelFont);
	LabelText->SetColorAndOpacity(FSlateColor(SettingsUI::Label));
	UHorizontalBoxSlot* LS = Row->AddChildToHorizontalBox(LabelText);
	LS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LS->SetVerticalAlignment(VAlign_Center);
	USizeBox* ChipBox = WidgetTree->ConstructWidget<USizeBox>();
	ChipBox->SetWidthOverride(210.f);
	Chip = WidgetTree->ConstructWidget<UBorder>();
	Chip->SetPadding(FMargin(10.f, 4.f));
	ChipBox->AddChild(Chip);
	KeyText = WidgetTree->ConstructWidget<UTextBlock>();
	KeyText->SetFont(ValueFont);
	KeyText->SetJustification(ETextJustify::Center);
	Chip->SetContent(KeyText);
	Row->AddChildToHorizontalBox(ChipBox)->SetVerticalAlignment(VAlign_Center);
	Refresh();
}

void USettingsKeyRow::Refresh()
{
	if (!KeyText || !Chip) return;
	const FKey Key = ShooterBindings::GetKey(ShooterBindings::GetAll()[Binding], bGamepad);
	const FString Shown = !bListening ? ShooterBindings::KeyName(Key) : bGamepad ? FString(TEXT("PRESS A BUTTON")) : FString(TEXT("PRESS A KEY"));
	KeyText->SetText(FText::FromString(Shown));
	KeyText->SetColorAndOpacity(FSlateColor(bListening ? FLinearColor(0.04f, 0.03f, 0.02f, 1.f) : Key.IsValid() ? FShooterUITheme::Text : FLinearColor(1.f, 1.f, 1.f, 0.3f)));
	Chip->SetBrush(bListening ? FShooterUITheme::MakePanelBrush(FShooterUITheme::Accent, 2.f)
		: FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.06f), 2.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.18f)));
}

void USettingsKeyRow::Listen(bool bNow)
{
	if (bListening == bNow) return;
	bListening = bNow;
	if (Owner.IsValid()) Owner->SetHint(bNow ? TEXT("ESC  cancel      DEL  clear") : TEXT(""));
	Refresh();
}

void USettingsKeyRow::Take(const FKey& Key)
{
	const bool bClear = Key == EKeys::Delete || Key == EKeys::BackSpace;
	if (!bClear && !ShooterBindings::IsReserved(Key) && Key.IsGamepadKey() != bGamepad) return;   // the other device: keep waiting
	Listen(false);
	if (ShooterBindings::IsReserved(Key)) return;
	const TCHAR* Traded = ShooterBindings::SetKey(ShooterBindings::GetAll()[Binding], bGamepad, bClear ? FKey() : Key);
	if (Owner.IsValid()) Owner->OnKeysChanged(Traded);
}

FReply USettingsKeyRow::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bListening) return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
	if (bGamepad) Listen(false); else Take(Event.GetEffectingButton());
	return FReply::Handled();
}

FReply USettingsKeyRow::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return Super::NativeOnMouseButtonDown(Geometry, Event);
	Listen(true);
	return FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
}

FReply USettingsKeyRow::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bListening || bGamepad) return Super::NativeOnMouseWheel(Geometry, Event);
	Take(Event.GetWheelDelta() > 0.f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown);
	return FReply::Handled();
}

FReply USettingsKeyRow::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (bListening)
	{
		Take(Event.GetKey());
		return FReply::Handled();
	}
	if (Event.GetKey() == EKeys::Enter || Event.GetKey() == EKeys::Gamepad_FaceButton_Bottom)
	{
		Listen(true);
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void USettingsKeyRow::NativeOnFocusLost(const FFocusEvent& Event)
{
	Super::NativeOnFocusLost(Event);
	Listen(false);
}

void USettingsKeyRow::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	if (Background) Background->SetBrush(FShooterUITheme::MakeButtonStyle(false).Normal);
}

void USettingsKeyRow::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	if (Background) Background->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
}

// ============================================================ Settings screen

FSlateFontInfo USettingsWidget::Body(int32 Size, bool bBold)
{
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

FSlateFontInfo USettingsWidget::Display(int32 Size) const
{
	FSlateFontInfo F = bHasDisplayFont ? DisplayFont : FCoreStyle::GetDefaultFontStyle("Bold", Size);
	F.Size = Size;
	F.OutlineSettings.OutlineSize = 0;
	return F;
}

UTextBlock* USettingsWidget::MakeText(const FString& Text, const FSlateFontInfo& Font, const FLinearColor& Color)
{
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
	T->SetText(FText::FromString(Text));
	T->SetFont(Font);
	T->SetColorAndOpacity(FSlateColor(Color));
	return T;
}

void USettingsWidget::SetKicker(const FString& Text)
{
	if (KickerText) KickerText->SetText(FText::FromString(Text));
}

void USettingsWidget::SetDisplayFont(const FSlateFontInfo& Font)
{
	if (!Font.HasValidFont()) return;
	DisplayFont = Font;
	bHasDisplayFont = true;
	if (TitleText) TitleText->SetFont(Display(64));
	if (KickerText) KickerText->SetFont(Display(18));
	for (UTextBlock* H : HeadingTexts) { if (H) H->SetFont(Display(20)); }
	for (USettingsTab* Tab : Tabs) { if (Tab) Tab->SetTabFont(Display(22)); }
}

void USettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (WidgetTree && !WidgetTree->RootWidget) BuildLayout();
}

void USettingsWidget::BuildLayout()
{
	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("SettingsRoot"));
	WidgetTree->RootWidget = Root;

	UBorder* Dim = WidgetTree->ConstructWidget<UBorder>();
	Dim->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.72f));   // hides the menu/game behind the screen
	UOverlaySlot* DimSlot = Root->AddChildToOverlay(Dim);
	DimSlot->SetHorizontalAlignment(HAlign_Fill);
	DimSlot->SetVerticalAlignment(VAlign_Fill);

	// ---- Left column: title, scrolling settings, footer
	UBorder* Left = WidgetTree->ConstructWidget<UBorder>();
	Left->SetBrush(FShooterUITheme::MakeFadeBrush(EUIFade::FromLeft, FLinearColor(1.f, 1.f, 1.f, 0.96f)));
	Left->SetPadding(FMargin(90.f, 64.f, 220.f, 56.f));
	USizeBox* LeftSize = WidgetTree->ConstructWidget<USizeBox>();
	LeftSize->SetWidthOverride(940.f);
	LeftSize->AddChild(Left);
	UOverlaySlot* LeftSlot = Root->AddChildToOverlay(LeftSize);
	LeftSlot->SetHorizontalAlignment(HAlign_Left);
	LeftSlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
	Left->SetContent(Col);
	KickerText = MakeText(TEXT("OPTIONS"), Display(18), FShooterUITheme::Accent);
	Col->AddChildToVerticalBox(KickerText);
	TitleText = MakeText(TEXT("SETTINGS"), Display(64), FShooterUITheme::Text);
	TitleText->SetShadowOffset(FVector2D(0.f, 3.f));
	TitleText->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.5f));
	Col->AddChildToVerticalBox(TitleText)->SetPadding(FMargin(0.f, -6.f, 0.f, 4.f));
	{
		UBorder* Rule = WidgetTree->ConstructWidget<UBorder>();
		Rule->SetBrushColor(FShooterUITheme::Accent);
		USizeBox* RuleBox = WidgetTree->ConstructWidget<USizeBox>();
		RuleBox->SetWidthOverride(120.f);
		RuleBox->SetHeightOverride(3.f);
		RuleBox->AddChild(Rule);
		UVerticalBoxSlot* S = Col->AddChildToVerticalBox(RuleBox);
		S->SetHorizontalAlignment(HAlign_Left);
		S->SetPadding(FMargin(0.f, 0.f, 0.f, 18.f));
	}

	UHorizontalBox* TabRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Col->AddChildToVerticalBox(TabRow);
	const TCHAR* Names[] = { TEXT("VIDEO"), TEXT("AUDIO"), TEXT("CONTROLS"), TEXT("KEYBOARD"), TEXT("CONTROLLER") };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
	{
		USettingsTab* Tab = CreateWidget<USettingsTab>(this, USettingsTab::StaticClass());
		Tab->Setup(Names[i], Display(22), [this, i]() { ShowTab(i); });
		TabRow->AddChildToHorizontalBox(Tab);
		Tabs.Add(Tab);

		UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
		Scroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
		Col->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Pages.Add(Scroll);
		UVerticalBox* BodyBox = WidgetTree->ConstructWidget<UVerticalBox>();
		Scroll->AddChild(BodyBox);
		if (i == 0) BuildSettings(BodyBox);
		else if (i == 1) BuildAudio(BodyBox);
		else if (i == 2) BuildControlOptions(BodyBox);
		else BuildKeys(BodyBox, i == 4);
	}
	HintText = MakeText(TEXT(""), Body(13), FShooterUITheme::Accent);
	Col->AddChildToVerticalBox(HintText)->SetPadding(FMargin(14.f, 8.f, 0.f, 0.f));

	Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
	Col->AddChildToVerticalBox(Footer)->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	ShowTab(0);
}

void USettingsWidget::AddSection(UVerticalBox* BodyBox, const FString& Title)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UBorder* Bar = WidgetTree->ConstructWidget<UBorder>();
	Bar->SetBrushColor(FShooterUITheme::Accent);
	USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>();
	BarBox->SetWidthOverride(3.f);
	BarBox->SetHeightOverride(18.f);
	BarBox->AddChild(Bar);
	Row->AddChildToHorizontalBox(BarBox)->SetVerticalAlignment(VAlign_Center);
	UTextBlock* H = MakeText(Title, Display(20), FShooterUITheme::Text);
	HeadingTexts.Add(H);
	Row->AddChildToHorizontalBox(H)->SetPadding(FMargin(12.f, 0.f, 0.f, 0.f));
	BodyBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 22.f, 0.f, 6.f));

	// Hairline under the heading
	UBorder* Line = WidgetTree->ConstructWidget<UBorder>();
	Line->SetBrush(FShooterUITheme::MakeFadeBrush(EUIFade::FromLeft, FLinearColor(1.f, 1.f, 1.f, 0.0f)));
	Line->SetBrushColor(FLinearColor(1.f, 1.f, 1.f, 0.1f));
	USizeBox* LineBox = WidgetTree->ConstructWidget<USizeBox>();
	LineBox->SetHeightOverride(1.f);
	LineBox->AddChild(Line);
	BodyBox->AddChildToVerticalBox(LineBox)->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
}

USettingsSelectorRow* USettingsWidget::AddSelectorRow(UVerticalBox* BodyBox, const FString& Label, const TArray<FString>& Options, int32 Index, TFunction<void(int32)> OnChanged)
{
	USettingsSelectorRow* Row = CreateWidget<USettingsSelectorRow>(this, USettingsSelectorRow::StaticClass());
	if (!Row) return nullptr;
	Row->Setup(Label, Options, Index, MoveTemp(OnChanged), Body(15), Body(16, true));
	BodyBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 1.f));
	return Row;
}

USettingsDropdownRow* USettingsWidget::AddDropdownRow(UVerticalBox* BodyBox, const FString& Label, const TArray<FString>& Options, int32 Index, TFunction<void(int32)> OnChanged)
{
	USettingsDropdownRow* Row = CreateWidget<USettingsDropdownRow>(this, USettingsDropdownRow::StaticClass());
	if (!Row) return nullptr;
	Row->Setup(Label, Options, Index, MoveTemp(OnChanged), Body(15), Body(16, true));
	BodyBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 1.f));
	return Row;
}

void USettingsWidget::BuildUpscalingRows()
{
	// Built again whenever the upscaler changes: its quality levels and extra options differ
	using namespace ShooterUpscaling;
	if (!UpscalingBox) return;
	UpscalingBox->ClearChildren();

	const TArray<FMode> Modes = GetModes();
	const FString Saved = GetSavedMode();
	const FMode* Mode = Modes.FindByPredicate([&](const FMode& M) { return M.Key == Saved; });
	const FString Family = Mode ? Mode->Family : FString();

	TArray<FString> Families;
	for (const FMode& M : Modes) Families.AddUnique(M.Family);
	TArray<FString> FamilyNames;
	for (const FString& F : Families) FamilyNames.Add(F.IsEmpty() ? TEXT("OFF") : F);
	AddSelectorRow(UpscalingBox, TEXT("Upscaler"), FamilyNames, FMath::Max(0, Families.IndexOfByKey(Family)),
		[this, Modes, Families](int32 I)
		{
			// Starts on that upscaler's "quality" level
			const FMode* First = Modes.FindByPredicate([&](const FMode& M) { return M.Family == Families[I] && (M.Label == TEXT("QUALITY") || M.Family.IsEmpty()); });
			if (First) SetMode(First->Key);
			BuildUpscalingRows();
		});

	if (!Family.IsEmpty())
	{
		TArray<FString> Keys, Labels;
		for (const FMode& M : Modes)
		{
			if (M.Family != Family) continue;
			Keys.Add(M.Key);
			Labels.Add(M.Label);
		}
		AddSelectorRow(UpscalingBox, TEXT("Upscaler Quality"), Labels, FMath::Max(0, Keys.IndexOfByKey(Saved)), [Keys](int32 I) { SetMode(Keys[I]); });
	}
	const bool bFSR = Mode && Mode->FSRQuality >= 0;
	if (bFSR)
	{
		AddSelectorRow(UpscalingBox, TEXT("FSR Sharpness"), { TEXT("OFF"), TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH") }, GetSavedSharpness(), [](int32 I) { SetSharpness(I); });
	}
	if (bFSR ? IsFSRFrameGenAvailable() : IsFrameGenAvailable())
	{
		AddSelectorRow(UpscalingBox, bFSR ? TEXT("Frame Generation (AMD FSR)") : TEXT("Frame Generation (NVIDIA DLSS)"), SettingsUI::OffOn, GetSavedFrameGen() ? 1 : 0, [](int32 I) { SetFrameGen(I == 1); });
	}
	if (IsReflexAvailable())
	{
		AddSelectorRow(UpscalingBox, TEXT("NVIDIA Reflex"), SettingsUI::OffOn, GetSavedReflex() ? 1 : 0, [](int32 I) { SetReflex(I == 1); });
	}
}

void USettingsWidget::BuildSettings(UVerticalBox* BodyBox)
{
	UGameUserSettings* S = SettingsUI::GUS();
	if (!S) return;

	// ---------------- DISPLAY
	AddSection(BodyBox, TEXT("DISPLAY"));
	{
		const TArray<EWindowMode::Type> Modes = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };
		const int32 Current = FMath::Max(0, Modes.IndexOfByKey(S->GetFullscreenMode()));
		AddSelectorRow(BodyBox, TEXT("Window Mode"), { TEXT("FULLSCREEN"), TEXT("BORDERLESS"), TEXT("WINDOWED") }, Current,
			[Modes](int32 I) { if (UGameUserSettings* G = SettingsUI::GUS()) { G->SetFullscreenMode(Modes[I]); SettingsUI::ApplyAndSave(true); } });
	}
	{
		TArray<FIntPoint> Resolutions;
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
		const FIntPoint Desktop = S->GetDesktopResolution();
		Resolutions.RemoveAll([Desktop](const FIntPoint& R) { return R.X < 1280 || R.Y < 720 || (Desktop.X > 0 && (R.X > Desktop.X || R.Y > Desktop.Y)); });
		const FIntPoint CurrentRes = S->GetScreenResolution();
		Resolutions.AddUnique(CurrentRes);
		if (Desktop.X > 0) Resolutions.AddUnique(Desktop);
		Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		TArray<FString> Names;
		for (const FIntPoint& R : Resolutions) Names.Add(FString::Printf(TEXT("%d x %d"), R.X, R.Y));
		AddDropdownRow(BodyBox, TEXT("Resolution"), Names, Resolutions.IndexOfByKey(CurrentRes),
			[Resolutions](int32 I) { if (UGameUserSettings* G = SettingsUI::GUS()) { G->SetScreenResolution(Resolutions[I]); SettingsUI::ApplyAndSave(true); } });
	}
	AddSelectorRow(BodyBox, TEXT("V-Sync"), SettingsUI::OffOn, S->IsVSyncEnabled() ? 1 : 0,
		[](int32 I) { if (UGameUserSettings* G = SettingsUI::GUS()) { G->SetVSyncEnabled(I == 1); SettingsUI::ApplyAndSave(false); } });
	{
		const TArray<float> Limits = { 30.f, 60.f, 120.f, 144.f, 165.f, 240.f, 0.f };
		int32 Current = Limits.IndexOfByPredicate([L = S->GetFrameRateLimit()](float V) { return FMath::IsNearlyEqual(V, L); });
		if (Current == INDEX_NONE) Current = Limits.Num() - 1;
		AddSelectorRow(BodyBox, TEXT("Frame Rate Limit"), { TEXT("30"), TEXT("60"), TEXT("120"), TEXT("144"), TEXT("165"), TEXT("240"), TEXT("UNLIMITED") }, Current,
			[Limits](int32 I) { if (UGameUserSettings* G = SettingsUI::GUS()) { G->SetFrameRateLimit(Limits[I]); SettingsUI::ApplyAndSave(false); } });
	}


	// ---------------- UPSCALING
	AddSection(BodyBox, TEXT("UPSCALING"));
	UpscalingBox = WidgetTree->ConstructWidget<UVerticalBox>();
	BodyBox->AddChildToVerticalBox(UpscalingBox);
	BuildUpscalingRows();

	// ---------------- GRAPHICS
	AddSection(BodyBox, TEXT("GRAPHICS"));
	OverallRow = AddSelectorRow(BodyBox, TEXT("Overall Quality"), SettingsUI::Quality, FMath::Clamp(S->GetOverallScalabilityLevel(), 0, 3),
		[this](int32 I) { if (UGameUserSettings* G = SettingsUI::GUS()) { G->SetOverallScalabilityLevel(I); SettingsUI::ApplyAndSave(false); RefreshScalabilityRows(); } });

	struct FQ { const TCHAR* Label; int32 (UGameUserSettings::*Get)() const; void (UGameUserSettings::*Set)(int32); };
	const FQ Features[] = {
		{ TEXT("Textures"), &UGameUserSettings::GetTextureQuality, &UGameUserSettings::SetTextureQuality },
		{ TEXT("Shadows"), &UGameUserSettings::GetShadowQuality, &UGameUserSettings::SetShadowQuality },
		{ TEXT("Effects"), &UGameUserSettings::GetVisualEffectQuality, &UGameUserSettings::SetVisualEffectQuality },
		{ TEXT("View Distance"), &UGameUserSettings::GetViewDistanceQuality, &UGameUserSettings::SetViewDistanceQuality },
		{ TEXT("Anti-Aliasing"), &UGameUserSettings::GetAntiAliasingQuality, &UGameUserSettings::SetAntiAliasingQuality },
		{ TEXT("Post Processing"), &UGameUserSettings::GetPostProcessingQuality, &UGameUserSettings::SetPostProcessingQuality },
		{ TEXT("Foliage"), &UGameUserSettings::GetFoliageQuality, &UGameUserSettings::SetFoliageQuality },
	};
	for (const FQ& F : Features)
	{
		auto Get = F.Get; auto Set = F.Set;
		USettingsSelectorRow* Row = AddSelectorRow(BodyBox, F.Label, SettingsUI::Quality, FMath::Clamp((S->*Get)(), 0, 3),
			[this, Set](int32 I)
			{
				if (UGameUserSettings* G = SettingsUI::GUS())
				{
					(G->*Set)(I);
					SettingsUI::ApplyAndSave(false);
					if (OverallRow) OverallRow->SetIndex(FMath::Clamp(G->GetOverallScalabilityLevel(), 0, 3));
				}
			});
		if (Row) ScalabilityRows.Add(Row);
	}
}

void USettingsWidget::BuildAudio(UVerticalBox* BodyBox)
{
	AddSection(BodyBox, TEXT("VOLUME"));
	const TPair<EShooterVolume, const TCHAR*> Groups[] = {
		{ EShooterVolume::Master, TEXT("Master") }, { EShooterVolume::Effects, TEXT("Weapons & Effects") }, { EShooterVolume::Footsteps, TEXT("Footsteps & Gear") },
		{ EShooterVolume::Interface, TEXT("Hit Markers & Interface") }, { EShooterVolume::Music, TEXT("Music") }, { EShooterVolume::Ambience, TEXT("Ambience") } };
	for (const TPair<EShooterVolume, const TCHAR*>& G : Groups)
	{
		const EShooterVolume Group = G.Key;
		AddSliderRow(BodyBox, G.Value, 0.f, 1.f, UShooterAudioSubsystem::GetVolume(Group),
			[](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100.f)); },
			[this, Group](float V) { if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->SetVolume(Group, V); });
	}
	AddSection(BodyBox, TEXT("BEHAVIOUR"));
	AddSelectorRow(BodyBox, TEXT("Mute When Not In Focus"), SettingsUI::OffOn, UShooterAudioSubsystem::GetMuteInBackground() ? 1 : 0,
		[](int32 I) { UShooterAudioSubsystem::SetMuteInBackground(I == 1); if (GConfig) GConfig->Flush(false, GGameUserSettingsIni); });
}

void USettingsWidget::RefreshLook()
{
	const APlayerController* PC = GetOwningPlayer();
	if (AShooterCharacter* Char = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr) Char->RefreshMouseSensitivity();
}

void USettingsWidget::BuildControlOptions(UVerticalBox* BodyBox)
{
	auto Times = [](float V) { return FString::Printf(TEXT("%.2f"), V); };
	auto Flag = [this](UVerticalBox* Box, const TCHAR* Label, const TCHAR* Key)
	{
		AddSelectorRow(Box, Label, SettingsUI::OffOn, ShooterBindings::GetFlag(Key) ? 1 : 0, [this, Key](int32 I) { ShooterBindings::SetFlag(Key, I == 1); RefreshLook(); });
	};
	AddSection(BodyBox, TEXT("VIEW"));
	AddSliderRow(BodyBox, TEXT("Field of View"), 80.f, 120.f, UCombatComponent::GetSavedFov(), [](float V) { return FString::FromInt(FMath::RoundToInt(V)); },
		[this](float V)
		{
			ShooterBindings::SetValue(TEXT("FieldOfView"), FMath::RoundToFloat(V));
			const APlayerController* PC = GetOwningPlayer();
			AShooterCharacter* Char = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
			if (UCombatComponent* Combat = Char ? Char->GetCombatComponent() : nullptr) Combat->RefreshFovSetting();
		});
	AddSliderRow(BodyBox, TEXT("Aiming Sensitivity"), 0.3f, 2.f, ShooterBindings::GetValue(TEXT("AimSensitivity"), 1.f), Times,
		[this](float V) { ShooterBindings::SetValue(TEXT("AimSensitivity"), V); RefreshLook(); });
	AddSection(BodyBox, TEXT("MOUSE"));
	AddSliderRow(BodyBox, TEXT("Sensitivity"), 0.1f, 3.f, ShooterBindings::GetValue(TEXT("MouseSensitivity"), 1.f), Times,
		[this](float V) { ShooterBindings::SetValue(TEXT("MouseSensitivity"), V); RefreshLook(); });
	Flag(BodyBox, TEXT("Invert Vertical Look"), TEXT("InvertMouseY"));
	AddSection(BodyBox, TEXT("CONTROLLER"));
	AddSliderRow(BodyBox, TEXT("Sensitivity"), 0.3f, 3.f, ShooterBindings::GetValue(TEXT("PadSensitivity"), 1.f), Times,
		[this](float V) { ShooterBindings::SetValue(TEXT("PadSensitivity"), V); RefreshLook(); });
	const float Assist = ShooterBindings::GetValue(TEXT("AimAssist"), 1.f);
	AddSelectorRow(BodyBox, TEXT("Aim Assist"), { TEXT("OFF"), TEXT("LIGHT"), TEXT("STANDARD") }, Assist <= 0.f ? 0 : Assist < 1.f ? 1 : 2,
		[this](int32 I) { ShooterBindings::SetValue(TEXT("AimAssist"), I * 0.5f); RefreshLook(); });
	Flag(BodyBox, TEXT("Invert Vertical Look"), TEXT("InvertPadY"));
	Flag(BodyBox, TEXT("Swap Sticks"), TEXT("SwapSticks"));
}

void USettingsWidget::BuildKeys(UVerticalBox* BodyBox, bool bGamepad)
{
	const TArray<ShooterBindings::FBinding>& All = ShooterBindings::GetAll();
	auto Section = [&](const TCHAR* Title, int32 From, int32 To)
	{
		AddSection(BodyBox, Title);
		for (int32 i = From; i < To; ++i)
		{
			if (!(bGamepad ? All[i].bGamepad : All[i].bKeyboard)) continue;
			USettingsKeyRow* Row = CreateWidget<USettingsKeyRow>(this, USettingsKeyRow::StaticClass());
			Row->Setup(this, i, bGamepad, Body(15), Body(14, true));
			BodyBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 1.f));
			KeyRows.Add(Row);
		}
	};
	auto At = [&](const TCHAR* Name) { return All.IndexOfByPredicate([Name](const ShooterBindings::FBinding& B) { return B.Name == Name; }); };
	Section(TEXT("MOVEMENT"), 0, At(TEXT("Fire")));
	Section(TEXT("COMBAT"), At(TEXT("Fire")), At(TEXT("ChangeFOV")));
	Section(TEXT("OTHER"), At(TEXT("ChangeFOV")), All.Num());
	AddSelectorRow(BodyBox, TEXT("Reset To Defaults"), { TEXT("KEEP MINE"), TEXT("RESET") }, 0, [this, bGamepad](int32 I)
	{
		if (I == 1) { ShooterBindings::Reset(bGamepad); OnKeysChanged(nullptr); SetHint(TEXT("Defaults restored")); }
	});
}

void USettingsWidget::ShowTab(int32 Index)
{
	for (int32 i = 0; i < Tabs.Num(); ++i)
	{
		if (Tabs[i]) Tabs[i]->SetActive(i == Index);
		if (Pages[i]) Pages[i]->SetVisibility(i == Index ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	SetHint(Index == 3 ? TEXT("Click an action, then press its new key") : Index == 4 ? TEXT("Click an action, then press its new button. Leaning works while aiming.") : TEXT(""));
}

void USettingsWidget::SetHint(const FString& Text)
{
	if (HintText) HintText->SetText(FText::FromString(Text.IsEmpty() ? FString(TEXT(" ")) : Text));
}

void USettingsWidget::OnKeysChanged(const TCHAR* Traded)
{
	for (USettingsKeyRow* Row : KeyRows) { if (Row) Row->Refresh(); }
	SetHint(Traded ? FString::Printf(TEXT("Swapped with %s"), Traded) : FString(TEXT("Saved")));
}

USettingsSliderRow* USettingsWidget::AddSliderRow(UVerticalBox* Box, const FString& Label, float Min, float Max, float Value, TFunction<FString(float)> Format, TFunction<void(float)> OnChanged)
{
	USettingsSliderRow* Row = CreateWidget<USettingsSliderRow>(this, USettingsSliderRow::StaticClass());
	if (!Row) return nullptr;
	Row->Setup(Label, Min, Max, Value, MoveTemp(Format), MoveTemp(OnChanged), Body(15), Body(16, true));
	Box->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 1.f));
	return Row;
}

void USettingsWidget::RefreshScalabilityRows()
{
	UGameUserSettings* S = SettingsUI::GUS();
	if (!S) return;
	const int32 Values[] = { S->GetTextureQuality(), S->GetShadowQuality(), S->GetVisualEffectQuality(), S->GetViewDistanceQuality(),
		S->GetAntiAliasingQuality(), S->GetPostProcessingQuality(), S->GetFoliageQuality() };
	for (int32 i = 0; i < ScalabilityRows.Num() && i < UE_ARRAY_COUNT(Values); ++i)
	{
		if (ScalabilityRows[i]) ScalabilityRows[i]->SetIndex(FMath::Clamp(Values[i], 0, 3));
	}
}

void USettingsWidget::StyleFooterButton(UButton* Button, const FString& Label, bool bPrimary)
{
	FShooterUITheme::StyleButton(Button, bPrimary);
	FButtonStyle Style = Button->GetStyle();
	Style.SetNormalPadding(FMargin(26.f, 10.f, 22.f, 10.f));
	Style.SetPressedPadding(FMargin(27.f, 11.f, 21.f, 9.f));
	Button->SetStyle(Style);
	UTextBlock* T = Cast<UTextBlock>(Button->GetContent());
	if (!T)
	{
		Button->ClearChildren();
		T = WidgetTree->ConstructWidget<UTextBlock>();
		Button->AddChild(T);
	}
	T->SetText(FText::FromString(Label));
	T->SetFont(Display(22));
	T->SetColorAndOpacity(FSlateColor(bPrimary ? FLinearColor(0.04f, 0.03f, 0.02f, 1.f) : FShooterUITheme::Text));
	T->SetShadowColorAndOpacity(FLinearColor::Transparent);
	if (Footer) Footer->AddChildToHorizontalBox(Button)->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));
}

UButton* USettingsWidget::AddFooterButton(const FString& Label, bool bPrimary)
{
	UButton* B = WidgetTree->ConstructWidget<UButton>();
	StyleFooterButton(B, Label, bPrimary);
	return B;
}

void USettingsWidget::AddExistingFooterButton(UButton* Button, const FString& Label, bool bPrimary)
{
	if (!Button) return;
	Button->RemoveFromParent();
	StyleFooterButton(Button, Label, bPrimary);
}

void USettingsWidget::AddFooterSpacer()
{
	if (!Footer || !WidgetTree) return;
	USpacer* Gap = WidgetTree->ConstructWidget<USpacer>();
	if (UHorizontalBoxSlot* GapSlot = Footer->AddChildToHorizontalBox(Gap))
	{
		GapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
}

void USettingsWidget::OnBackClicked()
{
	RemoveFromParent();
}

USettingsWidget* USettingsWidget::OpenFromMainMenu(APlayerController* PC, const FSlateFontInfo& Font)
{
	if (!PC) return nullptr;
	USettingsWidget* W = CreateWidget<USettingsWidget>(PC, USettingsWidget::StaticClass());
	if (!W) return nullptr;
	W->SetDisplayFont(Font);
	W->SetKicker(TEXT("OPTIONS"));
	UButton* Back = W->AddFooterButton(TEXT("BACK"), true);
	Back->OnClicked.AddDynamic(W, &USettingsWidget::OnBackClicked);
	W->AddToViewport(60);
	FInputModeUIOnly Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	return W;
}
