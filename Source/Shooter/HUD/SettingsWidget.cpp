#include "SettingsWidget.h"
#include "DisplaySettings.h"
#include "ShooterUITheme.h"
#include "UpscalingSettings.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Chat/MatchChat.h"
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

#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SScrollBox.h"

namespace SettingsUI
{
	const FLinearColor Label(0.62f, 0.62f, 0.6f, 1.f);
	const TArray<FString> Quality = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("EPIC") };
	const TArray<FString> OffOn = { TEXT("OFF"), TEXT("ON") };

	FButtonStyle ArrowStyle()
	{
		FButtonStyle S;
		// Only the thin arrow, as on the other pages
		const FSlateBrush None = FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f);
		S.SetNormal(None); S.SetHovered(None); S.SetPressed(None);
		S.SetNormalForeground(FLinearColor(1.f, 1.f, 1.f, 0.38f));
		S.SetHoveredForeground(FShooterUITheme::Accent);
		S.SetPressedForeground(FShooterUITheme::Text);
		S.SetNormalPadding(FMargin(14.f, 0.f));
		S.SetPressedPadding(FMargin(14.f, 0.f));
		return S;
	}

	UGameUserSettings* GUS() { return UGameUserSettings::GetGameUserSettings(); }
	void ApplyAndSave()
	{
		if (UGameUserSettings* S = GUS())
		{
			S->ApplyNonResolutionSettings();
			S->SaveSettings();
		}
		// Scalability changes reset the resolution scale: re-apply the chosen upscaling mode on top
		ShooterUpscaling::ApplySaved();
	}
}

namespace SettingsUI
{
	static int32 Sideways(const FKey& Key)
	{
		return Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left || Key == EKeys::Left ? -1
			: Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right || Key == EKeys::Right ? 1 : 0;
	}
}

// ============================================================ Every row

void USettingsRow::Paint()
{
	if (Background) Background->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, bMarked || bUnderMouse ? 0.045f : 0.f), 3.f));
}

void USettingsRow::AddLabel(UHorizontalBox* Row, const FString& Label, const FSlateFontInfo& Font)
{
	Dash = WidgetTree->ConstructWidget<USizeBox>();
	Dash->SetWidthOverride(0.f);
	Dash->SetHeightOverride(2.f);
	UBorder* Gold = WidgetTree->ConstructWidget<UBorder>();
	Gold->SetBrushColor(FShooterUITheme::Accent);
	UHorizontalBox* Inner = WidgetTree->ConstructWidget<UHorizontalBox>();
	Inner->AddChildToHorizontalBox(Gold)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	USpacer* Gap = WidgetTree->ConstructWidget<USpacer>();
	Gap->SetSize(FVector2D(10.f, 1.f));
	Inner->AddChildToHorizontalBox(Gap);
	Dash->AddChild(Inner);
	Dash->SetVisibility(ESlateVisibility::Collapsed);
	Row->AddChildToHorizontalBox(Dash)->SetVerticalAlignment(VAlign_Center);
	Name = WidgetTree->ConstructWidget<UTextBlock>();
	Name->SetText(FText::FromString(Label.ToUpper()));
	Name->SetFont(Font);
	Name->SetColorAndOpacity(FSlateColor(SettingsUI::Label));
	UHorizontalBoxSlot* LS = Row->AddChildToHorizontalBox(Name);
	LS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	LS->SetVerticalAlignment(VAlign_Center);
}

void USettingsRow::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const float To = bMarked || bUnderMouse ? 1.f : 0.f;
	if (Lit == To || !Dash || !Name) return;
	Lit = FMath::Abs(Lit - To) < 0.01f ? To : FMath::FInterpTo(Lit, To, FMath::Min(DeltaTime, 0.05f), 16.f);
	Dash->SetWidthOverride(26.f * Lit);
	Dash->SetVisibility(Lit > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	Name->SetColorAndOpacity(FSlateColor(FMath::Lerp(SettingsUI::Label, FShooterUITheme::Text, Lit)));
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

	AddLabel(Row, Label, LabelFont);

	auto MakeArrow = [&](const TCHAR* Glyph)
	{
		UButton* B = WidgetTree->ConstructWidget<UButton>();
		B->SetStyle(SettingsUI::ArrowStyle());
		UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
		T->SetText(FText::FromString(Glyph));
		FSlateFontInfo Thin = FCoreStyle::GetDefaultFontStyle("Regular", 24);
		T->SetFont(Thin);
		T->SetColorAndOpacity(FSlateColor::UseForeground());
		B->AddChild(T);
		return B;
	};
	PrevButton = MakeArrow(TEXT("\u2039"));
	Row->AddChildToHorizontalBox(PrevButton)->SetVerticalAlignment(VAlign_Center);

	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
	ValueBox->SetWidthOverride(230.f);
	ValueText = WidgetTree->ConstructWidget<UTextBlock>();
	ValueText->SetFont(ValueFont);
	ValueText->SetColorAndOpacity(FSlateColor(FShooterUITheme::Text));
	ValueText->SetJustification(ETextJustify::Center);
	ValueBox->AddChild(ValueText);
	Row->AddChildToHorizontalBox(ValueBox)->SetVerticalAlignment(VAlign_Center);

	NextButton = MakeArrow(TEXT("\u203A"));
	Row->AddChildToHorizontalBox(NextButton)->SetVerticalAlignment(VAlign_Center);

	PrevButton->OnClicked.AddDynamic(this, &USettingsSelectorRow::OnPrev);
	NextButton->OnClicked.AddDynamic(this, &USettingsSelectorRow::OnNext);
	if (Options.Num() < 2)
	{
		// Nothing to choose: the place stays, so that the values keep their column
		PrevButton->SetVisibility(ESlateVisibility::Hidden);
		NextButton->SetVisibility(ESlateVisibility::Hidden);
	}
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
	Index = Index < 0 ? (Dir > 0 ? 0 : Options.Num() - 1) : (Index + Dir + Options.Num()) % Options.Num();
	Refresh();
	if (OnChanged) OnChanged(Index);
}

void USettingsSelectorRow::SetQuality(int32 Level)
{
	if (Level >= 0) { SetIndex(Level); return; }
	Index = INDEX_NONE;
	if (ValueText) ValueText->SetText(NSLOCTEXT("Settings", "Mixed", "CUSTOM"));
}

UWidget* USettingsSelectorRow::GetFocusTarget() const { return NextButton; }
void USettingsSelectorRow::OnPrev() { Step(-1); }

FReply USettingsSelectorRow::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Left and right change the value at once, instead of walking from one arrow to the other
	const int32 Way = SettingsUI::Sideways(Event.GetKey());
	if (Way == 0) return Super::NativeOnPreviewKeyDown(Geometry, Event);
	if (Options.Num() > 1 && !Event.IsRepeat()) Step(Way);
	return FReply::Handled();
}
void USettingsSelectorRow::OnNext() { Step(1); }

void USettingsSelectorRow::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	Hover(true);
}

void USettingsSelectorRow::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	Hover(false);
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
	ItemFont = ValueFont;
	ItemFont.Size = 14;
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);   // the D-pad only finds what the mouse can hit
	if (!WidgetTree) return;

	UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();
	WidgetTree->RootWidget = Root;

	Header = WidgetTree->ConstructWidget<UBorder>();
	Header->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
	Header->SetPadding(FMargin(14.f, 5.f, 6.f, 5.f));
	Root->AddChildToVerticalBox(Header);
	Background = Header;

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Header->SetContent(Row);
	AddLabel(Row, Label, LabelFont);

	// Value box, same width as a selector row's "<  VALUE  >"
	USizeBox* ValueSize = WidgetTree->ConstructWidget<USizeBox>();
	ValueSize->SetWidthOverride(290.f);
	UBorder* ValueFrame = WidgetTree->ConstructWidget<UBorder>();
	ValueFrame->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.05f), 3.f));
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
	Caret->SetText(FText::FromString(TEXT("\u203A")));
	Caret->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 20));
	Caret->SetRenderTransformAngle(90.f);
	Caret->SetColorAndOpacity(FSlateColor(FShooterUITheme::Accent));
	ValueRow->AddChildToHorizontalBox(Caret)->SetVerticalAlignment(VAlign_Center);
	Row->AddChildToHorizontalBox(ValueSize)->SetVerticalAlignment(VAlign_Center);

	// Inline list, right-aligned under the value box
	ListPanel = WidgetTree->ConstructWidget<UBorder>();
	ListPanel->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor(0.012f, 0.014f, 0.018f, 0.94f), 3.f));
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
		Item->Setup(this, i, Options[i], ItemFont, i == Marked);
		ListBox->AddChildToVerticalBox(Item);
		if (i == Marked) if (UScrollBox* Scroll = Cast<UScrollBox>(ListBox->GetParent())) Scroll->ScrollWidgetIntoView(Item, false);
	}
}

void USettingsDropdownRow::SetOpen(bool bOpen)
{
	bListOpen = bOpen;
	Marked = Index;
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

FReply USettingsDropdownRow::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
	{
		if (bListOpen) Select(Marked); else SetOpen(true);
		return FReply::Handled();
	}
	const int32 Step = Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down ? 1 : Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up ? -1 : 0;
	if (bListOpen && Step != 0)
	{
		Marked = FMath::Clamp(Marked + Step, 0, FMath::Max(0, Options.Num() - 1));
		RebuildList();
		return FReply::Handled();
	}
	if (bListOpen && (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right))
	{
		SetOpen(false);   // the list first, the page with the next press
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

void USettingsDropdownRow::NativeOnFocusLost(const FFocusEvent& Event)
{
	Super::NativeOnFocusLost(Event);
	if (Event.GetCause() == EFocusCause::Navigation) SetOpen(false);
}

void USettingsDropdownRow::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	Hover(true);
}

void USettingsDropdownRow::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	Hover(false);
}

// ============================================================ Slider row

UWidget* USettingsSliderRow::GetFocusTarget() const { return Slider; }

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
	AddLabel(Row, Label, LabelFont);

	Slider = WidgetTree->ConstructWidget<USlider>();
	Slider->SetValue(FMath::GetMappedRangeValueClamped(FVector2D(Low, High), FVector2D(0.f, 1.f), Value));
	Slider->SetStepSize(0.01f);
	FSliderStyle Style = Slider->GetWidgetStyle();
	FSlateBrush Bar = FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.18f), 1.f);
	Bar.ImageSize = FVector2D(4.f, 2.f);
	Style.SetNormalBarImage(Bar);
	Style.SetHoveredBarImage(Bar);
	FSlateBrush Thumb = FShooterUITheme::MakePanelBrush(FShooterUITheme::Accent, 3.f);
	Thumb.ImageSize = FVector2D(6.f, 18.f);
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
	ValueText->SetColorAndOpacity(FSlateColor(FShooterUITheme::Text));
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

FReply USettingsSliderRow::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// Left and right move it at once, held down it runs
	const int32 Way = SettingsUI::Sideways(Event.GetKey());
	if (Way == 0 || !Slider) return Super::NativeOnPreviewKeyDown(Geometry, Event);
	const float To = FMath::Clamp(Slider->GetValue() + Way * 0.02f, 0.f, 1.f);
	Slider->SetValue(To);
	OnSlide(To);
	return FReply::Handled();
}

void USettingsSliderRow::NativeOnRemovedFromFocusPath(const FFocusEvent& Event)
{
	Super::NativeOnRemovedFromFocusPath(Event);
	OnDone();   // moved with a controller or the arrow keys there is no drag that ends
}

void USettingsSliderRow::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
	Super::NativeOnMouseEnter(Geometry, Event);
	Hover(true);
}

void USettingsSliderRow::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	Hover(false);
}

// ============================================================ Tab

void USettingsTab::Setup(const FString& Label, const FSlateFontInfo& Font, TFunction<void()> InOnPicked)
{
	OnPicked = MoveTemp(InOnPicked);
	if (!WidgetTree) return;
	UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
	Root->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.01f), 0.f));
	Root->SetPadding(FMargin(0.f, 2.f, 30.f, 0.f));
	WidgetTree->RootWidget = Root;
	UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
	Root->SetContent(Col);
	Text = WidgetTree->ConstructWidget<UTextBlock>();
	Text->SetText(FText::FromString(Label));
	Text->SetFont(Font);
	Col->AddChildToVerticalBox(Text);
	USizeBox* LineBox = WidgetTree->ConstructWidget<USizeBox>();
	LineBox->SetHeightOverride(2.f);
	Line = WidgetTree->ConstructWidget<UBorder>();
	LineBox->AddChild(Line);
	Col->AddChildToVerticalBox(LineBox)->SetPadding(FMargin(0.f, 3.f, 0.f, 0.f));
	Refresh();
}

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
	SetVisibility(ESlateVisibility::Visible);
	if (!WidgetTree) return;
	Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
	Background->SetPadding(FMargin(14.f, 3.f, 6.f, 3.f));
	WidgetTree->RootWidget = Background;
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Background->SetContent(Row);
	AddLabel(Row, ShooterBindings::GetAll()[Binding].Label, LabelFont);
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
	const ShooterBindings::FBinding& Mine = ShooterBindings::GetAll()[Binding];
	const FKey Key = ShooterBindings::GetKey(Mine, bGamepad);
	// Two actions on one button: which one is the tap and which one is held
	const TCHAR* How = ShooterBindings::IsHeld(Mine.Name, bGamepad) ? TEXT("HOLD ") : ShooterBindings::IsTapped(Mine.Name, bGamepad) ? TEXT("TAP ") : TEXT("");
	const FString Shown = !bListening ? How + ShooterBindings::KeyName(Key) : bGamepad ? FString(TEXT("PRESS A BUTTON")) : FString(TEXT("PRESS A KEY"));
	KeyText->SetText(FText::FromString(Shown));
	KeyText->SetColorAndOpacity(FSlateColor(bListening ? FLinearColor(0.04f, 0.03f, 0.02f, 1.f) : Key.IsValid() ? FShooterUITheme::Text : FLinearColor(1.f, 1.f, 1.f, 0.3f)));
	Chip->SetBrush(bListening ? FShooterUITheme::MakePanelBrush(FShooterUITheme::Accent, 3.f)
		: FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.07f), 3.f));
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
	Hover(true);
}

void USettingsKeyRow::NativeOnMouseLeave(const FPointerEvent& Event)
{
	Super::NativeOnMouseLeave(Event);
	Hover(false);
}

// ============================================================ Settings screen

FSlateFontInfo USettingsWidget::Body(int32 Size, bool bBold)
{
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

FSlateFontInfo USettingsWidget::Display(int32 Size)
{
	FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle("BoldCondensed", Size);
	F.LetterSpacing = 70;
	return F;
}

FSlateFontInfo USettingsWidget::Caps()
{
	FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle("Regular", 12);
	F.LetterSpacing = 110;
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
	Dim->SetBrushColor(FLinearColor(0.004f, 0.005f, 0.008f, 0.42f));   // quiet, but what is behind stays there
	UOverlaySlot* DimSlot = Root->AddChildToOverlay(Dim);
	DimSlot->SetHorizontalAlignment(HAlign_Fill);
	DimSlot->SetVerticalAlignment(VAlign_Fill);

	// ---- Left column: title, scrolling settings, footer
	UBorder* Night = WidgetTree->ConstructWidget<UBorder>();
	Night->SetBrush(FShooterUITheme::MakeFadeBrush(EUIFade::FromLeft, FLinearColor(1.f, 1.f, 1.f, 0.94f)));
	USizeBox* NightSize = WidgetTree->ConstructWidget<USizeBox>();
	NightSize->SetWidthOverride(1900.f);
	NightSize->AddChild(Night);
	UOverlaySlot* NightSlot = Root->AddChildToOverlay(NightSize);
	NightSlot->SetHorizontalAlignment(HAlign_Left);
	NightSlot->SetVerticalAlignment(VAlign_Fill);

	UBorder* Left = WidgetTree->ConstructWidget<UBorder>();
	Left->SetBrush(FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f));
	Left->SetPadding(FMargin(106.f, 92.f, 170.f, 64.f));   // the rows reach 14 further to the left than their letters
	USizeBox* LeftSize = WidgetTree->ConstructWidget<USizeBox>();
	LeftSize->SetWidthOverride(940.f);
	LeftSize->AddChild(Left);
	UOverlaySlot* LeftSlot = Root->AddChildToOverlay(LeftSize);
	LeftSlot->SetHorizontalAlignment(HAlign_Left);
	LeftSlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
	Left->SetContent(Col);
	TitleText = MakeText(TEXT("SETTINGS"), Display(30), FShooterUITheme::Text);
	Col->AddChildToVerticalBox(TitleText)->SetPadding(FMargin(14.f, 0.f, 0.f, 10.f));
	{
		UBorder* Rule = WidgetTree->ConstructWidget<UBorder>();
		Rule->SetBrushColor(FShooterUITheme::Accent);
		USizeBox* RuleBox = WidgetTree->ConstructWidget<USizeBox>();
		RuleBox->SetWidthOverride(44.f);
		RuleBox->SetHeightOverride(2.f);
		RuleBox->AddChild(Rule);
		UVerticalBoxSlot* S = Col->AddChildToVerticalBox(RuleBox);
		S->SetHorizontalAlignment(HAlign_Left);
		S->SetPadding(FMargin(14.f, 0.f, 0.f, 34.f));
	}

	UHorizontalBox* TabRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Col->AddChildToVerticalBox(TabRow)->SetPadding(FMargin(14.f, 0.f, 0.f, 10.f));
	const TCHAR* Names[] = { TEXT("VIDEO"), TEXT("AUDIO"), TEXT("CONTROLS"), TEXT("KEYBOARD"), TEXT("CONTROLLER") };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i)
	{
		USettingsTab* Tab = CreateWidget<USettingsTab>(this, USettingsTab::StaticClass());
		Tab->Setup(Names[i], Display(18), [this, i]() { ShowTab(i); });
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
	UTextBlock* H = MakeText(Title, Display(14), FShooterUITheme::Accent);
	Row->AddChildToHorizontalBox(H)->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f));
	BodyBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 24.f, 0.f, 8.f));

	// Hairline under the heading
	UBorder* Line = WidgetTree->ConstructWidget<UBorder>();
	Line->SetBrush(FShooterUITheme::MakeFadeBrush(EUIFade::FromLeft, FLinearColor(1.f, 1.f, 1.f, 0.0f)));
	Line->SetBrushColor(FLinearColor(1.f, 1.f, 1.f, 0.1f));
	USizeBox* LineBox = WidgetTree->ConstructWidget<USizeBox>();
	LineBox->SetHeightOverride(1.f);
	LineBox->AddChild(Line);
	BodyBox->AddChildToVerticalBox(LineBox)->SetPadding(FMargin(14.f, 0.f, 0.f, 8.f));
}

USettingsSelectorRow* USettingsWidget::AddSelectorRow(UVerticalBox* BodyBox, const FString& Label, const TArray<FString>& Options, int32 Index, TFunction<void(int32)> OnChanged)
{
	USettingsSelectorRow* Row = CreateWidget<USettingsSelectorRow>(this, USettingsSelectorRow::StaticClass());
	if (!Row) return nullptr;
	Row->Setup(Label, Options, Index, MoveTemp(OnChanged), Caps(), Display(17));
	BodyBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 1.f));
	return Row;
}

USettingsDropdownRow* USettingsWidget::AddDropdownRow(UVerticalBox* BodyBox, const FString& Label, const TArray<FString>& Options, int32 Index, TFunction<void(int32)> OnChanged)
{
	USettingsDropdownRow* Row = CreateWidget<USettingsDropdownRow>(this, USettingsDropdownRow::StaticClass());
	if (!Row) return nullptr;
	Row->Setup(Label, Options, Index, MoveTemp(OnChanged), Caps(), Display(17));
	BodyBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 1.f));
	return Row;
}

void USettingsWidget::BuildUpscalingRows()
{
	// Built again whenever the upscaler changes: its quality levels and extra options differ
	using namespace ShooterUpscaling;
	if (!UpscalingBox) return;
	// Changing the upscaler from a controller: its rows are new ones now, and it stands on the same place again
	APlayerController* PC = GetOwningPlayer();
	int32 StoodAt = INDEX_NONE;
	for (int32 i = 0; PC && i < UpscalingBox->GetChildrenCount(); ++i) if (UpscalingBox->GetChildAt(i)->HasUserFocusedDescendants(PC)) StoodAt = i;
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
		AddSelectorRow(UpscalingBox, TEXT("Frame Generation"), SettingsUI::OffOn, GetSavedFrameGen() ? 1 : 0, [](int32 I) { SetFrameGen(I == 1); });
	}
	if (IsReflexAvailable())
	{
		AddSelectorRow(UpscalingBox, TEXT("NVIDIA Reflex"), SettingsUI::OffOn, GetSavedReflex() ? 1 : 0, [](int32 I) { SetReflex(I == 1); });
	}
	if (StoodAt != INDEX_NONE)
	{
		const USettingsSelectorRow* Row = Cast<USettingsSelectorRow>(UpscalingBox->GetChildAt(FMath::Min(StoodAt, UpscalingBox->GetChildrenCount() - 1)));
		if (Row && Row->GetFocusTarget()) Row->GetFocusTarget()->SetUserFocus(PC);
	}
}

void USettingsWidget::BuildResolutionRow()
{
	if (!ResolutionBox) return;
	APlayerController* PC = GetOwningPlayer();
	const bool bStandsHere = PC && ResolutionBox->HasUserFocusedDescendants(PC);
	ResolutionBox->ClearChildren();
	const TArray<FIntPoint> Sizes = ShooterDisplay::GetResolutions();
	if (ShooterDisplay::GetMode() == EWindowMode::WindowedFullscreen)
	{
		// Nothing to choose: without a border the picture always has the desktop's size, the upscaler decides how much of it is rendered
		const FIntPoint Size = Sizes.Num() > 0 ? Sizes[0] : FIntPoint::ZeroValue;
		AddSelectorRow(ResolutionBox, TEXT("Resolution"), { FString::Printf(TEXT("DESKTOP (%d x %d)"), Size.X, Size.Y) }, 0, nullptr);
		return;
	}
	TArray<FString> Names;
	for (const FIntPoint& Size : Sizes) Names.Add(FString::Printf(TEXT("%d x %d"), Size.X, Size.Y));
	USettingsDropdownRow* Row = AddDropdownRow(ResolutionBox, TEXT("Resolution"), Names, Sizes.IndexOfByKey(ShooterDisplay::GetResolution()),
		[Sizes](int32 I) { if (Sizes.IsValidIndex(I)) ShooterDisplay::SetResolution(Sizes[I]); });
	if (Row && bStandsHere) Row->SetUserFocus(PC);   // the row a controller stood on is a new one now
}

void USettingsWidget::RefreshDisplay()
{
	const EWindowMode::Type Mode = ShooterDisplay::GetMode();
	if (ModeRow) ModeRow->SetIndex(FMath::Max(0, ShooterDisplay::GetModes().IndexOfByKey(Mode)));
	if (ShownMode != (int32)Mode || ShownSize != ShooterDisplay::GetResolution())
	{
		ShownMode = (int32)Mode;
		ShownSize = ShooterDisplay::GetResolution();
		BuildResolutionRow();
	}
	const int32 Left = ShooterDisplay::GetTrialLeft();
	APlayerController* PC = GetOwningPlayer();
	UWidget* Back = ModeRow ? ModeRow->GetFocusTarget() : nullptr;
	if (Left <= 0 && Back && PC && KeepRow && KeepRow->HasUserFocusedDescendants(PC)) Back->SetUserFocus(PC);   // KEEP is about to vanish under a controller
	if (KeepRow) KeepRow->SetVisibility(Left > 0 ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (KeepText && Left > 0) KeepText->SetText(FText::FromString(FString::Printf(TEXT("Keep this picture? Back in %d"), Left)));
}

void USettingsWidget::OnKeepClicked() { ShooterDisplay::KeepPicture(); }

void USettingsWidget::BuildSettings(UVerticalBox* BodyBox)
{
	UGameUserSettings* S = SettingsUI::GUS();
	if (!S) return;

	// ---------------- DISPLAY
	AddSection(BodyBox, TEXT("DISPLAY"));
	{
		ModeRow = AddSelectorRow(BodyBox, TEXT("Window Mode"), { TEXT("FULLSCREEN"), TEXT("EXCLUSIVE"), TEXT("WINDOWED") }, 0, [this](int32 I)
		{
			const TArray<EWindowMode::Type>& Modes = ShooterDisplay::GetModes();
			if (!Modes.IsValidIndex(I)) return;
			SetHint(I == 0 ? TEXT("Recommended") : TEXT(""));
			ShooterDisplay::SetMode(Modes[I]);
		});

		KeepRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		KeepText = MakeText(TEXT(""), Body(15), FShooterUITheme::Accent);
		UHorizontalBoxSlot* TextSlot = KeepRow->AddChildToHorizontalBox(KeepText);
		TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TextSlot->SetVerticalAlignment(VAlign_Center);
		UButton* Keep = WidgetTree->ConstructWidget<UButton>();
		Keep->SetStyle(SettingsUI::ArrowStyle());
		Keep->AddChild(MakeText(TEXT("KEEP"), Body(15, true), FShooterUITheme::Text));
		Keep->OnClicked.AddDynamic(this, &USettingsWidget::OnKeepClicked);
		KeepRow->AddChildToHorizontalBox(Keep)->SetVerticalAlignment(VAlign_Center);
		BodyBox->AddChildToVerticalBox(KeepRow)->SetPadding(FMargin(14.f, 5.f, 6.f, 5.f));

		ResolutionBox = WidgetTree->ConstructWidget<UVerticalBox>();
		BodyBox->AddChildToVerticalBox(ResolutionBox);
		RefreshDisplay();
		ShooterDisplay::OnChanged().AddUObject(this, &USettingsWidget::RefreshDisplay);   // also after ALT+ENTER
	}
	AddSelectorRow(BodyBox, TEXT("V-Sync"), SettingsUI::OffOn, S->IsVSyncEnabled() ? 1 : 0,
		[](int32 I) { if (UGameUserSettings* G = SettingsUI::GUS()) { G->SetVSyncEnabled(I == 1); SettingsUI::ApplyAndSave(); } });
	{
		const TArray<float> Limits = { 30.f, 60.f, 120.f, 144.f, 165.f, 240.f, 0.f };
		int32 Current = Limits.IndexOfByPredicate([L = S->GetFrameRateLimit()](float V) { return FMath::IsNearlyEqual(V, L); });
		if (Current == INDEX_NONE) Current = Limits.Num() - 1;
		AddSelectorRow(BodyBox, TEXT("Frame Rate Limit"), { TEXT("30"), TEXT("60"), TEXT("120"), TEXT("144"), TEXT("165"), TEXT("240"), TEXT("UNLIMITED") }, Current,
			[Limits](int32 I) { if (UGameUserSettings* G = SettingsUI::GUS()) { G->SetFrameRateLimit(Limits[I]); SettingsUI::ApplyAndSave(); } });
	}


	// ---------------- UPSCALING
	AddSection(BodyBox, TEXT("UPSCALING"));
	UpscalingBox = WidgetTree->ConstructWidget<UVerticalBox>();
	BodyBox->AddChildToVerticalBox(UpscalingBox);
	BuildUpscalingRows();

	// ---------------- GRAPHICS
	AddSection(BodyBox, TEXT("GRAPHICS"));
	OverallRow = AddSelectorRow(BodyBox, TEXT("Overall Quality"), SettingsUI::Quality, FMath::Clamp(S->GetOverallScalabilityLevel(), 0, 3),
		[this](int32 I) { if (UGameUserSettings* G = SettingsUI::GUS()) { G->SetOverallScalabilityLevel(I); SettingsUI::ApplyAndSave(); RefreshScalabilityRows(); } });
	if (OverallRow) OverallRow->SetQuality(S->GetOverallScalabilityLevel());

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
					SettingsUI::ApplyAndSave();
					if (OverallRow) OverallRow->SetQuality(G->GetOverallScalabilityLevel());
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
	AddSection(BodyBox, TEXT("VOICE CHAT"));
	AddSelectorRow(BodyBox, TEXT("Voice Chat"), SettingsUI::OffOn, UMatchChat::IsVoiceOn() ? 1 : 0, [](int32 I) { UMatchChat::SetVoiceOn(I == 1); });
	AddSliderRow(BodyBox, TEXT("Other Players' Voices"), 0.f, 1.f, UMatchChat::GetVoiceVolume(),
		[](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100.f)); }, [](float V) { UMatchChat::SetVoiceVolume(V); });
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
	// On top of the aiming one, so 1.00 changes nothing
	auto Scopes = [this, BodyBox, Times](const TCHAR* Device)
	{
		static const TCHAR* Names[3] = { TEXT("Scopes 2x to 4x"), TEXT("Scopes 5x to 8x"), TEXT("Scopes 10x and Up") };
		for (int32 i = 0; i < 3; ++i)
		{
			const FString Key = FString(Device) + AShooterCharacter::ScopeSensitivityKeys[i];
			AddSliderRow(BodyBox, Names[i], 0.3f, 2.f, ShooterBindings::GetValue(*Key, 1.f), Times, [this, Key](float V) { ShooterBindings::SetValue(*Key, V); RefreshLook(); });
		}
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
	// Older settings had one aiming value for both: the controller starts from it, and is written down before the mouse moves away from it
	const float PadAim = ShooterBindings::GetValue(TEXT("PadAimSensitivity"), ShooterBindings::GetValue(TEXT("AimSensitivity"), 1.f));
	AddSection(BodyBox, TEXT("MOUSE"));
	AddSliderRow(BodyBox, TEXT("Sensitivity"), 0.1f, 3.f, ShooterBindings::GetValue(TEXT("MouseSensitivity"), 1.f), Times,
		[this](float V) { ShooterBindings::SetValue(TEXT("MouseSensitivity"), V); RefreshLook(); });
	AddSliderRow(BodyBox, TEXT("Aiming Sensitivity"), 0.3f, 2.f, ShooterBindings::GetValue(TEXT("AimSensitivity"), 1.f), Times,
		[this, PadAim](float V) { ShooterBindings::SetValue(TEXT("PadAimSensitivity"), ShooterBindings::GetValue(TEXT("PadAimSensitivity"), PadAim)); ShooterBindings::SetValue(TEXT("AimSensitivity"), V); RefreshLook(); });
	Scopes(TEXT(""));
	Flag(BodyBox, TEXT("Invert Vertical Look"), TEXT("InvertMouseY"));
	AddSection(BodyBox, TEXT("CONTROLLER"));
	AddSliderRow(BodyBox, TEXT("Sensitivity"), 0.3f, 3.f, ShooterBindings::GetValue(TEXT("PadSensitivity"), 1.f), Times,
		[this](float V) { ShooterBindings::SetValue(TEXT("PadSensitivity"), V); RefreshLook(); });
	AddSliderRow(BodyBox, TEXT("Aiming Sensitivity"), 0.3f, 2.f, PadAim, Times,
		[this](float V) { ShooterBindings::SetValue(TEXT("PadAimSensitivity"), V); RefreshLook(); });
	Scopes(TEXT("Pad"));
	const float Assist = ShooterBindings::GetValue(TEXT("AimAssist"), 1.f);
	AddSelectorRow(BodyBox, TEXT("Aim Assist"), { TEXT("OFF"), TEXT("LIGHT"), TEXT("STANDARD") }, Assist <= 0.f ? 0 : Assist < 1.f ? 1 : 2,
		[this](int32 I) { ShooterBindings::SetValue(TEXT("AimAssist"), I * 0.5f); RefreshLook(); });
	Flag(BodyBox, TEXT("Invert Vertical Look"), TEXT("InvertPadY"));
	AddSelectorRow(BodyBox, TEXT("Button Names"), { TEXT("AUTO"), TEXT("XBOX"), TEXT("PLAYSTATION") }, FMath::Clamp(FMath::RoundToInt(ShooterBindings::GetValue(TEXT("PadNames"), 0.f)), 0, 2),
		[this](int32 I) { ShooterBindings::SetValue(TEXT("PadNames"), I); OnKeysChanged(nullptr); });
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
			Row->Setup(this, i, bGamepad, Caps(), Display(15));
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

UWidget* USettingsWidget::GetFirstRow(int32 Tab) const
{
	const UPanelWidget* Rows = Pages.IsValidIndex(Tab) && Pages[Tab] ? Cast<UPanelWidget>(Pages[Tab]->GetChildAt(0)) : nullptr;
	for (int32 i = 0; Rows && i < Rows->GetChildrenCount(); ++i)
	{
		UWidget* Row = Rows->GetChildAt(i);
		if (const USettingsSelectorRow* Choice = Cast<USettingsSelectorRow>(Row)) return Choice->GetFocusTarget();
		if (const USettingsSliderRow* Slide = Cast<USettingsSliderRow>(Row)) return Slide->GetFocusTarget();
		if (Row && Row->IsA<USettingsKeyRow>()) return Row;
	}
	return nullptr;
}

FReply USettingsWidget::TurnPage(const FKey& Key)
{
	// Coming from the buttons at the bottom, or right after opening: down goes to the first row
	const APlayerController* PC = GetOwningPlayer();
	const bool bInPage = PC && Pages.IsValidIndex(ShownTab) && Pages[ShownTab] && Pages[ShownTab]->HasUserFocusedDescendants(const_cast<APlayerController*>(PC));
	if (!bInPage && (Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down || Key == EKeys::Down))
	{
		if (UWidget* Top = GetFirstRow(ShownTab)) return FReply::Handled().SetUserFocus(Top->TakeWidget(), EFocusCause::Navigation);
	}
	const int32 Turn = Key == EKeys::Gamepad_LeftShoulder ? -1 : Key == EKeys::Gamepad_RightShoulder ? 1 : 0;
	if (Turn == 0 || Tabs.Num() == 0) return FReply::Unhandled();
	ShowTab((ShownTab + Turn + Tabs.Num()) % Tabs.Num());
	UWidget* First = GetFirstRow(ShownTab);
	return First ? FReply::Handled().SetUserFocus(First->TakeWidget(), EFocusCause::Navigation) : FReply::Handled();
}

void USettingsWidget::ShowTab(int32 Index)
{
	ShownTab = Index;
	for (int32 i = 0; i < Tabs.Num(); ++i)
	{
		if (Tabs[i]) Tabs[i]->SetActive(i == Index);
		if (Pages[i]) Pages[i]->SetVisibility(i == Index ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	SetHint(Index == 3 ? TEXT("Pick an action, then press a key") : Index == 4 ? TEXT("Pick an action, then press a button. Leaning works while aiming") : TEXT(""));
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
	Row->Setup(Label, Min, Max, Value, MoveTemp(Format), MoveTemp(OnChanged), Caps(), Display(17));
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
	FButtonStyle Style = SettingsUI::ArrowStyle();
	Style.SetNormalForeground(FLinearColor(0.62f, 0.62f, 0.6f, 1.f));
	Style.SetHoveredForeground(FShooterUITheme::Text);
	Style.SetPressedForeground(FShooterUITheme::Accent);
	Style.SetNormalPadding(FMargin(14.f, 8.f, 22.f, 8.f));
	Style.SetPressedPadding(FMargin(14.f, 8.f, 22.f, 8.f));
	Button->SetStyle(Style);
	UTextBlock* T = Cast<UTextBlock>(Button->GetContent());
	if (!T)
	{
		Button->ClearChildren();
		T = WidgetTree->ConstructWidget<UTextBlock>();
		Button->AddChild(T);
	}
	T->SetText(FText::FromString(Label));
	T->SetFont(Display(21));
	T->SetColorAndOpacity(FSlateColor::UseForeground());
	T->SetShadowColorAndOpacity(FLinearColor::Transparent);
	if (Footer) Footer->AddChildToHorizontalBox(Button)->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));
}

UButton* USettingsWidget::AddFooterButton(const FString& Label, bool bPrimary)
{
	UButton* B = WidgetTree->ConstructWidget<UButton>();
	StyleFooterButton(B, Label, bPrimary);
	return B;
}

void USettingsWidget::OnBackClicked()
{
	RemoveFromParent();
}

void USettingsWidget::NativeOnFocusChanging(const FWeakWidgetPath& Previous, const FWidgetPath& Path, const FFocusEvent& Event)
{
	Super::NativeOnFocusChanging(Previous, Path, Event);
	// The row a controller stands on. The mouse shows its own
	USettingsRow* Now = nullptr;
	if (WidgetTree && Path.IsValid() && Event.GetCause() != EFocusCause::Mouse) WidgetTree->ForEachWidget([&](UWidget* Each)
	{
		USettingsRow* Row = Cast<USettingsRow>(Each);
		const TSharedPtr<SWidget> Shape = Row ? Row->GetCachedWidget() : nullptr;
		if (Shape.IsValid() && Path.ContainsWidget(Shape.Get())) Now = Row;
	});
	if (MarkedRow.IsValid() && MarkedRow.Get() != Now) MarkedRow->Mark(false);
	MarkedRow = Now;
	if (Now) Now->Mark(true);
	if (Footer) for (UWidget* Each : Footer->GetAllChildren())
	{
		const TSharedPtr<SWidget> Shape = Each->GetCachedWidget();
		const bool bHere = Shape.IsValid() && Path.IsValid() && Event.GetCause() == EFocusCause::Navigation && Path.ContainsWidget(Shape.Get());
		UButton* Button = Cast<UButton>(Each);
		if (UTextBlock* Words = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr) Words->SetColorAndOpacity(bHere ? FSlateColor(FShooterUITheme::Accent) : FSlateColor::UseForeground());
	}
	// The D-pad only finds rows on the screen: keep the next ones in sight. Never for the mouse, the page would move under it.
	if (Event.GetCause() != EFocusCause::Navigation || !Path.IsValid() || !Pages.IsValidIndex(ShownTab) || !Pages[ShownTab]) return;
	const TSharedPtr<SWidget> Page = Pages[ShownTab]->GetCachedWidget();
	if (Page.IsValid() && Path.ContainsWidget(Page.Get())) StaticCastSharedPtr<SScrollBox>(Page)->ScrollDescendantIntoView(Path.GetLastWidget(), false, EDescendantScrollDestination::IntoView, 110.f);
}

FReply USettingsWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// A button at the bottom keeps the arrows for itself, and below it there is nothing
	const FKey Key = Event.GetKey();
	const bool bDown = Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down || Key == EKeys::Down;
	const FReply Turned = bDown ? TurnPage(Key) : FReply::Unhandled();
	return Turned.IsEventHandled() ? Turned : Super::NativeOnPreviewKeyDown(Geometry, Event);
}

FReply USettingsWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FReply Turned = TurnPage(Event.GetKey());
	if (Turned.IsEventHandled()) return Turned;
	if (Event.GetKey() != EKeys::Escape && Event.GetKey() != EKeys::Gamepad_FaceButton_Right) return Super::NativeOnKeyDown(Geometry, Event);
	OnBackClicked();
	return FReply::Handled();
}

USettingsWidget* USettingsWidget::Open(APlayerController* PC)
{
	if (!PC) return nullptr;
	USettingsWidget* W = CreateWidget<USettingsWidget>(PC, USettingsWidget::StaticClass());
	if (!W) return nullptr;
	UButton* Back = W->AddFooterButton(TEXT("BACK"), true);
	Back->OnClicked.AddDynamic(W, &USettingsWidget::OnBackClicked);
	W->AddToViewport(60);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Back->TakeWidget());   // the keys belong to this page now, not to the menu behind it
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	return W;
}
