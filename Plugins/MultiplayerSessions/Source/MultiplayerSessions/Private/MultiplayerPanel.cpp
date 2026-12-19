#include "MultiplayerPanel.h"
#include "Menu.h"
#include "MultiplayerSessionsSubsystem.h"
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
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Styling/CoreStyle.h"

namespace MPUI
{
	struct FMode { const TCHAR* MatchType; const TCHAR* Name; const TCHAR* Hint; };
	// MatchType strings must match what the lobby / game modes read from the session settings
	static const FMode Modes[] = {
		{ TEXT("FreeForAll"),     TEXT("FREE FOR ALL"),     TEXT("Every player for themselves") },
		{ TEXT("Teams"),          TEXT("TEAM DEATHMATCH"),  TEXT("Green vs Grey, most kills wins") },
		// Switched off for now (2026-12-19). To bring it back: this line, the filter in ServerListPanel.cpp and IsModeOffered in BotMatchSubsystem.h
		// { TEXT("CaptureTheFlag"), TEXT("CAPTURE THE FLAG"), TEXT("Steal the enemy flag, bring it home") },
		{ TEXT("SearchAndDestroy"), TEXT("SEARCH AND DESTROY"), TEXT("Plant the bomb or stop it. One life a round, first person only") },
	};
	static constexpr int32 NumModes = UE_ARRAY_COUNT(Modes);

	static const TCHAR* Section = TEXT("Shooter.Multiplayer");
	// Same order as EBotDifficulty in the game module
	static const TCHAR* BotSkills[] = { TEXT("RECRUIT"), TEXT("REGULAR"), TEXT("VETERAN"), TEXT("ELITE"), TEXT("MIXED") };
	static constexpr int32 NumBotSkills = UE_ARRAY_COUNT(BotSkills);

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

bool UMultiplayerPanel::LoadPrivate()
{
	bool bValue = false;
	if (GConfig) GConfig->GetBool(MPUI::Section, TEXT("Private"), bValue, GGameUserSettingsIni);
	return bValue;
}

int32 UMultiplayerPanel::LoadBotSkill()
{
	int32 Value = 1;
	if (GConfig) GConfig->GetInt(MPUI::Section, TEXT("BotSkill"), Value, GGameUserSettingsIni);
	return FMath::Clamp(Value, -1, MPUI::NumBotSkills - 1);
}

FString UMultiplayerPanel::GetModeName(const FString& MatchType)
{
	return MPUI::Modes[MPUI::IndexOf(MatchType)].Name;
}

FString UMultiplayerPanel::GetModeType(int32 Index)
{
	return MPUI::Modes[FMath::Clamp(Index, 0, MPUI::NumModes - 1)].MatchType;
}

void UMultiplayerPanel::Save() const
{
	if (!GConfig) return;
	GConfig->SetString(MPUI::Section, TEXT("MatchType"), MPUI::Modes[ModeIndex].MatchType, GGameUserSettingsIni);
	GConfig->SetInt(MPUI::Section, TEXT("Players"), Players, GGameUserSettingsIni);
	GConfig->SetBool(MPUI::Section, TEXT("Private"), bPrivate, GGameUserSettingsIni);
	GConfig->SetInt(MPUI::Section, TEXT("BotSkill"), BotSkill, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void UMultiplayerPanel::Init(UMenu* InMenu, const FSlateFontInfo& InFont)
{
	Menu = InMenu;
	BaseFont = InFont;
	bHasBaseFont = BaseFont.HasValidFont();
	ModeIndex = MPUI::IndexOf(LoadMatchType());
	Players = LoadPlayers();
	bPrivate = LoadPrivate();
	BotSkill = LoadBotSkill();
	Code = UMultiplayerSessionsSubsystem::MakeCode();
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("-MatchCode="), Code);   // tests need to know it
#endif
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

// LABEL  <  VALUE  >  with a line of explanation under it
void UMultiplayerPanel::AddPicker(UVerticalBox* Column, const FString& Label, TObjectPtr<UTextBlock>& Value, TObjectPtr<UButton>& Prev, TObjectPtr<UButton>& Next, TObjectPtr<UTextBlock>& Hint)
{
	using T = FShooterUITheme;
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 6.f, 0.f, 4.f));
	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
	LabelBox->SetWidthOverride(220.f);
	LabelBox->AddChild(MakeText(Label, 18, T::TextMuted));
	Row->AddChildToHorizontalBox(LabelBox)->SetVerticalAlignment(VAlign_Center);
	Prev = MakeButton(TEXT("<"), 18, false);
	Row->AddChildToHorizontalBox(Prev)->SetVerticalAlignment(VAlign_Center);
	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
	ValueBox->SetWidthOverride(300.f);
	Value = MakeText(TEXT("-"), 22, T::Text);
	Value->SetJustification(ETextJustify::Center);
	ValueBox->AddChild(Value);
	Row->AddChildToHorizontalBox(ValueBox)->SetVerticalAlignment(VAlign_Center);
	Next = MakeButton(TEXT(">"), 18, false);
	Row->AddChildToHorizontalBox(Next)->SetVerticalAlignment(VAlign_Center);
	Hint = MakeText(TEXT(""), 14, T::TextMuted);
	Hint->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 12));
	Column->AddChildToVerticalBox(Hint)->SetPadding(FMargin(220.f, 0.f, 0.f, 10.f));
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

	// One width for every choice: the explanations differ in length
	USizeBox* Frame = WidgetTree->ConstructWidget<USizeBox>();
	Frame->SetWidthOverride(720.f);
	PanelBorder->AddChild(Frame);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Frame->AddChild(Column);

	Column->AddChildToVerticalBox(MakeText(TEXT("ONLINE OPERATIONS"), 14, T::Accent));
	Column->AddChildToVerticalBox(MakeText(TEXT("CREATE MATCH"), 40, T::Text))->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));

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

	AddPicker(Column, TEXT("MODE"), ModeValue, ModePrev, ModeNext, ModeHint);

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

	AddPicker(Column, TEXT("ACCESS"), AccessValue, AccessPrev, AccessNext, AccessHint);
	AddPicker(Column, TEXT("FILL WITH BOTS"), BotsValue, BotsPrev, BotsNext, BotsHint);

	StatusText = MakeText(TEXT(" "), 16, T::Accent);
	Column->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));

	// BACK ............ HOST >
	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Buttons)->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));

	BackButton = MakeButton(TEXT("BACK"), 22, false);
	Buttons->AddChildToHorizontalBox(BackButton);
	UHorizontalBoxSlot* GapSlot = Buttons->AddChildToHorizontalBox(WidgetTree->ConstructWidget<USpacer>());
	GapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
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
	AccessPrev->OnClicked.AddDynamic(this, &ThisClass::OnAccess);
	AccessNext->OnClicked.AddDynamic(this, &ThisClass::OnAccess);
	BotsPrev->OnClicked.AddDynamic(this, &ThisClass::OnBotsPrev);
	BotsNext->OnClicked.AddDynamic(this, &ThisClass::OnBotsNext);
	BackButton->OnClicked.AddDynamic(this, &ThisClass::OnBack);

	Refresh();
}

void UMultiplayerPanel::Refresh()
{
	if (!ModeValue) return;
	ModeValue->SetText(FText::FromString(MPUI::Modes[ModeIndex].Name));
	// The longest name has to fit between the arrows as well
	FSlateFontInfo ModeFont = BotsValue ? BotsValue->GetFont() : ModeValue->GetFont();
	if (FCString::Strlen(MPUI::Modes[ModeIndex].Name) > 16) ModeFont.Size *= 0.86f;
	ModeValue->SetFont(ModeFont);
	ModeHint->SetText(FText::FromString(MPUI::Modes[ModeIndex].Hint));
	PlayersValue->SetText(FText::AsNumber(Players));
	AccessValue->SetText(FText::FromString(bPrivate ? FString::Printf(TEXT("PRIVATE  %s"), *Code) : FString(TEXT("PUBLIC"))));
	AccessHint->SetText(FText::FromString(bPrivate ? TEXT("Only players with this code can join. Tab shows it in the match") : TEXT("Anyone can join from the server list")));
	BotsValue->SetText(FText::FromString(BotSkill < 0 ? TEXT("OFF") : MPUI::BotSkills[BotSkill]));
	const bool bMixed = BotSkill == MPUI::NumBotSkills - 1;
	BotsHint->SetText(FText::FromString(BotSkill < 0 ? TEXT("Only real players") : bMixed ? TEXT("Bots of every level. Each player who joins replaces one") : TEXT("Bots take the empty places. Each player who joins replaces one")));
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
	for (UButton* B : { HostButton.Get(), ModePrev.Get(), ModeNext.Get(), AccessPrev.Get(), AccessNext.Get(), BotsPrev.Get(), BotsNext.Get() })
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
		M->HostFromPanel(MPUI::Modes[ModeIndex].MatchType, Players, bPrivate ? Code : FString());
	}
}

void UMultiplayerPanel::OnAccess()
{
	bPrivate = !bPrivate;
	Save();
	Refresh();
}

void UMultiplayerPanel::StepBots(int32 Step)
{
	// -1 (off), then the skills
	const int32 Count = MPUI::NumBotSkills + 1;
	BotSkill = (BotSkill + 1 + Step + Count) % Count - 1;
	Save();
	Refresh();
}

void UMultiplayerPanel::OnBack()
{
	if (UMenu* M = Menu.Get())
	{
		M->OnCreatePageClosed();
	}
	RemoveFromParent();
}

void UMultiplayerPanel::Open(APlayerController* PC)
{
	SetIsFocusable(true);
	AddToViewport(51);   // over the server list
	if (PC)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
}
