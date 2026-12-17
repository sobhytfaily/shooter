#include "MultiplayerPanel.h"
#include "Menu.h"
#include "ShooterUITheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"

namespace MPUI
{
	struct FMode { const TCHAR* MatchType; const TCHAR* Name; const TCHAR* Hint; };
	// MatchType strings must match what the lobby / game modes read from the session settings
	static const FMode Modes[] = {
		{ TEXT("FreeForAll"),     TEXT("FREE FOR ALL"),     TEXT("Every player for themselves") },
		{ TEXT("Teams"),          TEXT("TEAM DEATHMATCH"),  TEXT("Green vs Grey, most kills wins") },
		{ TEXT("CaptureTheFlag"), TEXT("CAPTURE THE FLAG"), TEXT("Steal the enemy flag, bring it home") },
	};
	static constexpr int32 NumModes = UE_ARRAY_COUNT(Modes);

	static const TCHAR* Section = TEXT("Shooter.Multiplayer");

	int32 IndexOf(const FString& MatchType)
	{
		for (int32 i = 0; i < NumModes; ++i) if (MatchType == Modes[i].MatchType) return i;
		return 0;
	}
}

FString UMultiplayerPanel::LoadMatchType()
{
	FString Value;
	if (GConfig) GConfig->GetString(MPUI::Section, TEXT("MatchType"), Value, GGameUserSettingsIni);
	return MPUI::Modes[MPUI::IndexOf(Value)].MatchType;
}

int32 UMultiplayerPanel::LoadPlayers()
{
	int32 Value = 8;
	if (GConfig) GConfig->GetInt(MPUI::Section, TEXT("Players"), Value, GGameUserSettingsIni);
	return FMath::Clamp(Value, MinPlayers, MaxPlayers);
}

void UMultiplayerPanel::Save() const
{
	if (!GConfig) return;
	GConfig->SetString(MPUI::Section, TEXT("MatchType"), MPUI::Modes[ModeIndex].MatchType, GGameUserSettingsIni);
	GConfig->SetInt(MPUI::Section, TEXT("Players"), Players, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UMultiplayerPanel::Init(UMenu* InMenu, const FSlateFontInfo& InFont)
{
	Menu = InMenu;
	BaseFont = InFont;
	bHasBaseFont = BaseFont.HasValidFont();
	ModeIndex = MPUI::IndexOf(LoadMatchType());
	Players = LoadPlayers();
}

TSharedRef<SWidget> UMultiplayerPanel::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildTree();
	}
	return Super::RebuildWidget();
}

UTextBlock* UMultiplayerPanel::MakeText(const FString& InText, int32 Size, const FLinearColor& Color)
{
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
	T->SetText(FText::FromString(InText));
	FSlateFontInfo Font = bHasBaseFont ? BaseFont : FCoreStyle::GetDefaultFontStyle("Bold", Size);
	Font.Size = Size;
	T->SetFont(Font);
	T->SetColorAndOpacity(FSlateColor(Color));
	FShooterUITheme::StyleText(T, 1);
	return T;
}

UButton* UMultiplayerPanel::MakeButton(const FString& Label, int32 Size, bool bPrimary)
{
	UButton* B = WidgetTree->ConstructWidget<UButton>();
	B->AddChild(MakeText(Label, Size, FShooterUITheme::Text));
	FShooterUITheme::StyleButton(B, bPrimary);
	return B;
}

void UMultiplayerPanel::BuildTree()
{
	using T = FShooterUITheme;

	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
	Backdrop->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.55f));
	Backdrop->SetHorizontalAlignment(HAlign_Center);
	Backdrop->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Backdrop;

	UBorder* PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
	PanelBorder->SetBrush(T::MakePanelBrush(FLinearColor(0.01f, 0.012f, 0.015f, 0.9f), 2.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.08f)));
	PanelBorder->SetPadding(FMargin(40.f, 30.f));
	Backdrop->AddChild(PanelBorder);

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	PanelBorder->AddChild(Column);

	Column->AddChildToVerticalBox(MakeText(TEXT("ONLINE OPERATIONS"), 14, T::Accent));
	Column->AddChildToVerticalBox(MakeText(TEXT("MULTIPLAYER"), 40, T::Text))->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));

	UBorder* Rule = WidgetTree->ConstructWidget<UBorder>();
	Rule->SetBrushColor(T::Accent);
	USizeBox* RuleBox = WidgetTree->ConstructWidget<USizeBox>();
	RuleBox->SetHeightOverride(3.f);
	RuleBox->SetWidthOverride(120.f);
	RuleBox->AddChild(Rule);
	Column->AddChildToVerticalBox(RuleBox)->SetPadding(FMargin(0.f, 0.f, 0.f, 18.f));

	auto MakeLabel = [&](UHorizontalBox* Row, const FString& Label)
	{
		USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
		LabelBox->SetWidthOverride(220.f);
		LabelBox->AddChild(MakeText(Label, 18, T::TextMuted));
		Row->AddChildToHorizontalBox(LabelBox)->SetVerticalAlignment(VAlign_Center);
	};

	// MODE  <  FREE FOR ALL  >
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Column->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 6.f));
		MakeLabel(Row, TEXT("MODE"));
		ModePrev = MakeButton(TEXT("<"), 18, false);
		Row->AddChildToHorizontalBox(ModePrev)->SetVerticalAlignment(VAlign_Center);
		USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
		ValueBox->SetWidthOverride(300.f);
		ModeValue = MakeText(TEXT("-"), 22, T::Text);
		ModeValue->SetJustification(ETextJustify::Center);
		ValueBox->AddChild(ModeValue);
		UHorizontalBoxSlot* VS = Row->AddChildToHorizontalBox(ValueBox);
		VS->SetVerticalAlignment(VAlign_Center);
		ModeNext = MakeButton(TEXT(">"), 18, false);
		Row->AddChildToHorizontalBox(ModeNext)->SetVerticalAlignment(VAlign_Center);
	}
	ModeHint = MakeText(TEXT(""), 14, T::TextMuted);
	Column->AddChildToVerticalBox(ModeHint)->SetPadding(FMargin(220.f, 0.f, 0.f, 6.f));

	// PLAYERS  [=====|-----]  8
	{
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Column->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 10.f));
		MakeLabel(Row, TEXT("MAX PLAYERS"));
		USizeBox* SliderBox = WidgetTree->ConstructWidget<USizeBox>();
		SliderBox->SetWidthOverride(300.f);
		SliderBox->SetHeightOverride(28.f);
		PlayersSlider = WidgetTree->ConstructWidget<USlider>();
		PlayersSlider->SetMinValue(MinPlayers);
		PlayersSlider->SetMaxValue(MaxPlayers);
		PlayersSlider->SetStepSize(1.f);
		PlayersSlider->MouseUsesStep = true;
		PlayersSlider->SetValue(Players);
		SliderBox->AddChild(PlayersSlider);
		UHorizontalBoxSlot* SS = Row->AddChildToHorizontalBox(SliderBox);
		SS->SetVerticalAlignment(VAlign_Center);
		SS->SetPadding(FMargin(8.f, 0.f));
		USizeBox* NumBox = WidgetTree->ConstructWidget<USizeBox>();
		NumBox->SetWidthOverride(70.f);
		PlayersValue = MakeText(TEXT("8"), 26, T::Accent);
		PlayersValue->SetJustification(ETextJustify::Center);
		NumBox->AddChild(PlayersValue);
		Row->AddChildToHorizontalBox(NumBox)->SetVerticalAlignment(VAlign_Center);
	}

	StatusText = MakeText(TEXT(""), 16, T::Accent);
	Column->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(0.f, 14.f, 0.f, 0.f));

	// BACK ............ FIND MATCH  HOST >
	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Buttons)->SetPadding(FMargin(0.f, 14.f, 0.f, 0.f));
	BackButton = MakeButton(TEXT("BACK"), 22, false);
	Buttons->AddChildToHorizontalBox(BackButton);
	UHorizontalBoxSlot* GapSlot = Buttons->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>());
	GapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	FindButton = MakeButton(TEXT("FIND MATCH"), 22, false);
	Buttons->AddChildToHorizontalBox(FindButton)->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));
	HostButton = MakeButton(TEXT("HOST  >"), 26, true);
	Buttons->AddChildToHorizontalBox(HostButton);

	// Slider look comes from the shared theme; re-apply the button looks it resets
	FShooterUITheme::ApplyToTree(this);
	FShooterUITheme::StyleButton(HostButton, true);
	PlayersValue->SetColorAndOpacity(FSlateColor(T::Accent));
	StatusText->SetColorAndOpacity(FSlateColor(T::Accent));

	ModePrev->OnClicked.AddDynamic(this, &ThisClass::OnModePrev);
	ModeNext->OnClicked.AddDynamic(this, &ThisClass::OnModeNext);
	PlayersSlider->OnValueChanged.AddDynamic(this, &ThisClass::OnPlayersChanged);
	HostButton->OnClicked.AddDynamic(this, &ThisClass::OnHost);
	FindButton->OnClicked.AddDynamic(this, &ThisClass::OnFind);
	BackButton->OnClicked.AddDynamic(this, &ThisClass::OnBack);

	Refresh();
}

void UMultiplayerPanel::Refresh()
{
	if (!ModeValue) return;
	ModeValue->SetText(FText::FromString(MPUI::Modes[ModeIndex].Name));
	ModeHint->SetText(FText::FromString(MPUI::Modes[ModeIndex].Hint));
	PlayersValue->SetText(FText::AsNumber(Players));
}

void UMultiplayerPanel::OnModePrev() { ModeIndex = (ModeIndex + MPUI::NumModes - 1) % MPUI::NumModes; Save(); Refresh(); }
void UMultiplayerPanel::OnModeNext() { ModeIndex = (ModeIndex + 1) % MPUI::NumModes; Save(); Refresh(); }

void UMultiplayerPanel::OnPlayersChanged(float Value)
{
	const int32 NewPlayers = FMath::Clamp(FMath::RoundToInt(Value), MinPlayers, MaxPlayers);
	if (NewPlayers != Players)
	{
		Players = NewPlayers;
		Save();
		Refresh();
	}
}

void UMultiplayerPanel::SetBusy(bool bBusy, const FString& Status)
{
	if (StatusText) StatusText->SetText(FText::FromString(Status));
	for (UButton* B : { HostButton.Get(), FindButton.Get(), ModePrev.Get(), ModeNext.Get() })
	{
		if (B) B->SetIsEnabled(!bBusy);
	}
	if (PlayersSlider) PlayersSlider->SetIsEnabled(!bBusy);
}

void UMultiplayerPanel::OnHost()
{
	Save();
	if (UMenu* M = Menu.Get())
	{
		SetBusy(true, TEXT("CREATING LOBBY..."));
		M->HostFromPanel(MPUI::Modes[ModeIndex].MatchType, Players);
	}
}

void UMultiplayerPanel::OnFind()
{
	Save();
	if (UMenu* M = Menu.Get())
	{
		SetBusy(true, FString::Printf(TEXT("SEARCHING FOR %s MATCHES..."), MPUI::Modes[ModeIndex].Name));
		M->FindFromPanel(MPUI::Modes[ModeIndex].MatchType);
	}
}

void UMultiplayerPanel::OnBack()
{
	if (UMenu* M = Menu.Get())
	{
		M->OnMultiplayerPanelClosed();
	}
	RemoveFromParent();
}

void UMultiplayerPanel::Open(APlayerController* PC)
{
	SetIsFocusable(true);
	AddToViewport(50);
	if (PC)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
}
