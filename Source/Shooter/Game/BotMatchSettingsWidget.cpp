#include "BotMatchSettingsWidget.h"
#include "BotMatchSubsystem.h"
#include "ShooterUITheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Button.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"

namespace BotUI
{
	// Military / tactical palette: near-black glass, amber accent, warm white text
	const FLinearColor Backdrop(0.f, 0.f, 0.f, 0.55f);
	const FLinearColor Panel(0.015f, 0.017f, 0.02f, 0.92f);
	const FLinearColor Accent(1.f, 0.55f, 0.05f, 1.f);
	const FLinearColor AccentDim(1.f, 0.55f, 0.05f, 0.18f);
	const FLinearColor Text(0.93f, 0.91f, 0.86f, 1.f);
	const FLinearColor Muted(0.55f, 0.55f, 0.52f, 1.f);
	const FLinearColor ArrowFill(1.f, 1.f, 1.f, 0.06f);

	FString ModeName(EBotMatchMode M)
	{
		switch (M)
		{
		case EBotMatchMode::Teams: return TEXT("TEAM DEATHMATCH");
		case EBotMatchMode::CaptureTheFlag: return TEXT("CAPTURE THE FLAG");
		case EBotMatchMode::SearchAndDestroy: return TEXT("SEARCH AND DESTROY");
		default: return TEXT("FREE FOR ALL");
		}
	}
	FString DifficultyName(EBotDifficulty D)
	{
		switch (D)
		{
		case EBotDifficulty::Recruit: return TEXT("RECRUIT");
		case EBotDifficulty::Veteran: return TEXT("VETERAN");
		case EBotDifficulty::Elite: return TEXT("ELITE");
		case EBotDifficulty::Mixed: return TEXT("MIXED");
		default: return TEXT("REGULAR");
		}
	}
	FString TeamName(ETeam T)
	{
		switch (T)
		{
		case ETeam::ET_GreenTeam: return TEXT("GREEN");
		case ETeam::ET_GreyTeam: return TEXT("GREY");
		default: return TEXT("AUTO");
		}
	}
}

UBotMatchSubsystem* UBotMatchSettingsWidget::GetSubsystem() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UBotMatchSubsystem>() : nullptr;
}

TSharedRef<SWidget> UBotMatchSettingsWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildTree();
	}
	return Super::RebuildWidget();
}

UTextBlock* UBotMatchSettingsWidget::MakeText(const FString& InText, int32 Size, const FLinearColor& Color)
{
	UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
	T->SetText(FText::FromString(InText));
	FSlateFontInfo Font = bHasBaseFont ? BaseFont : FCoreStyle::GetDefaultFontStyle("Bold", Size);
	Font.Size = Size;
	T->SetFont(Font);
	T->SetColorAndOpacity(FSlateColor(Color));
	T->SetShadowOffset(FVector2D(1.5f, 1.5f));
	T->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f));
	return T;
}

UButton* UBotMatchSettingsWidget::MakeButton(const FString& Label, int32 Size, const FLinearColor& Fill)
{
	UButton* B = WidgetTree->ConstructWidget<UButton>();
	const bool bPrimary = Fill.R > 0.9f && Fill.A > 0.5f;
	B->SetStyle(FShooterUITheme::MakeButtonStyle(bPrimary));
	UTextBlock* T = MakeText(Label, Size, bPrimary ? FLinearColor(0.04f, 0.03f, 0.02f, 1.f) : BotUI::Text);
	if (bPrimary) T->SetShadowColorAndOpacity(FLinearColor::Transparent);
	B->AddChild(T);
	return B;
}

UHorizontalBox* UBotMatchSettingsWidget::AddRow(UVerticalBox* Parent, const FString& Label, UTextBlock*& OutValue, UButton*& OutPrev, UButton*& OutNext)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBoxSlot* RowSlot = Parent->AddChildToVerticalBox(Row);
	RowSlot->SetPadding(FMargin(0.f, 6.f));

	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>();
	LabelBox->SetWidthOverride(220.f);
	LabelBox->AddChild(MakeText(Label, 18, BotUI::Muted));
	UHorizontalBoxSlot* LS = Row->AddChildToHorizontalBox(LabelBox);
	LS->SetVerticalAlignment(VAlign_Center);

	OutPrev = MakeButton(TEXT("<"), 18, BotUI::ArrowFill);
	Row->AddChildToHorizontalBox(OutPrev)->SetVerticalAlignment(VAlign_Center);

	USizeBox* ValueBox = WidgetTree->ConstructWidget<USizeBox>();
	ValueBox->SetWidthOverride(300.f);
	OutValue = MakeText(TEXT("-"), 22, BotUI::Text);
	OutValue->SetJustification(ETextJustify::Center);
	ValueBox->AddChild(OutValue);
	UHorizontalBoxSlot* VS = Row->AddChildToHorizontalBox(ValueBox);
	VS->SetVerticalAlignment(VAlign_Center);
	VS->SetHorizontalAlignment(HAlign_Center);

	OutNext = MakeButton(TEXT(">"), 18, BotUI::ArrowFill);
	Row->AddChildToHorizontalBox(OutNext)->SetVerticalAlignment(VAlign_Center);
	return Row;
}

void UBotMatchSettingsWidget::BuildTree()
{
	// Full-screen dim backdrop with a centred panel
	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Backdrop"));
	Backdrop->SetBrushColor(BotUI::Backdrop);
	Backdrop->SetHorizontalAlignment(HAlign_Center);
	Backdrop->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Backdrop;

	UBorder* PanelBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
	const FSlateBrush PanelBrush = FShooterUITheme::MakePanelBrush(FLinearColor(0.01f, 0.012f, 0.015f, 0.9f), 2.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.08f));
	PanelBorder->SetBrush(PanelBrush);
	PanelBorder->SetPadding(FMargin(40.f, 30.f));
	Backdrop->AddChild(PanelBorder);

	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	PanelBorder->AddChild(Column);

	UTextBlock* Kicker = MakeText(TEXT("OFFLINE OPERATIONS"), 14, BotUI::Accent);
	Column->AddChildToVerticalBox(Kicker);
	UTextBlock* Title = MakeText(TEXT("PLAY VS BOTS"), 40, BotUI::Text);
	Column->AddChildToVerticalBox(Title)->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));

	// Accent rule under the title
	UBorder* Rule = WidgetTree->ConstructWidget<UBorder>();
	Rule->SetBrushColor(BotUI::Accent);
	USizeBox* RuleBox = WidgetTree->ConstructWidget<USizeBox>();
	RuleBox->SetHeightOverride(3.f);
	RuleBox->SetWidthOverride(120.f);
	RuleBox->AddChild(Rule);
	Column->AddChildToVerticalBox(RuleBox)->SetPadding(FMargin(0.f, 0.f, 0.f, 18.f));

	UTextBlock* V = nullptr; UButton* P = nullptr; UButton* N = nullptr;
	AddRow(Column, TEXT("MODE"), V, P, N); ModeValue = V; ModePrev = P; ModeNext = N;
	// The map follows the mode (one map per mode for now): the row stays built but hidden
	if (UHorizontalBox* MapRow = AddRow(Column, TEXT("MAP"), V, P, N)) { MapRow->SetVisibility(ESlateVisibility::Collapsed); }
	MapValue = V; MapPrev = P; MapNext = N;
	AddRow(Column, TEXT("BOTS"), V, P, N); BotsValue = V; BotsPrev = P; BotsNext = N;
	AddRow(Column, TEXT("DIFFICULTY"), V, P, N); DifficultyValue = V; DiffPrev = P; DiffNext = N;
	TeamRow = AddRow(Column, TEXT("YOUR TEAM"), V, P, N); TeamValue = V; TeamPrev = P; TeamNext = N;
	FillRow = AddRow(Column, TEXT("BALANCE TEAMS"), V, P, N); FillValue = V; FillPrev = P; FillNext = N;

	// Buttons
	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Buttons)->SetPadding(FMargin(0.f, 26.f, 0.f, 0.f));
	BackButton = MakeButton(TEXT("BACK"), 22, BotUI::ArrowFill);
	Buttons->AddChildToHorizontalBox(BackButton);
	USpacer* Gap = WidgetTree->ConstructWidget<USpacer>();
	UHorizontalBoxSlot* GapSlot = Buttons->AddChildToHorizontalBox(Gap);
	GapSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	StartButton = MakeButton(TEXT("DEPLOY  >"), 26, BotUI::Accent * FLinearColor(1.f, 1.f, 1.f, 0.85f));
	Buttons->AddChildToHorizontalBox(StartButton);

	ModePrev->OnClicked.AddDynamic(this, &ThisClass::OnModePrev);
	ModeNext->OnClicked.AddDynamic(this, &ThisClass::OnModeNext);
	MapPrev->OnClicked.AddDynamic(this, &ThisClass::OnMapPrev);
	MapNext->OnClicked.AddDynamic(this, &ThisClass::OnMapNext);
	BotsPrev->OnClicked.AddDynamic(this, &ThisClass::OnBotsPrev);
	BotsNext->OnClicked.AddDynamic(this, &ThisClass::OnBotsNext);
	DiffPrev->OnClicked.AddDynamic(this, &ThisClass::OnDiffPrev);
	DiffNext->OnClicked.AddDynamic(this, &ThisClass::OnDiffNext);
	TeamPrev->OnClicked.AddDynamic(this, &ThisClass::OnTeamCycle);
	TeamNext->OnClicked.AddDynamic(this, &ThisClass::OnTeamCycle);
	FillPrev->OnClicked.AddDynamic(this, &ThisClass::OnFillToggle);
	FillNext->OnClicked.AddDynamic(this, &ThisClass::OnFillToggle);
	StartButton->OnClicked.AddDynamic(this, &ThisClass::OnStart);
	BackButton->OnClicked.AddDynamic(this, &ThisClass::OnBack);

	if (UBotMatchSubsystem* Sub = GetSubsystem())
	{
		Settings = Sub->GetSettings();
	}
	Refresh();
}

void UBotMatchSettingsWidget::Refresh()
{
	if (!ModeValue) return;
	const FString ModeLabel = BotUI::ModeName(Settings.Mode);
	ModeValue->SetText(FText::FromString(ModeLabel));
	FSlateFontInfo ModeFont = BotsValue ? BotsValue->GetFont() : ModeValue->GetFont();
	if (ModeLabel.Len() > 16) ModeFont.Size *= 0.86f;   // has to fit between the arrows
	ModeValue->SetFont(ModeFont);
	MapValue->SetText(FText::FromString(Settings.Map.ToString().ToUpper()));
	BotsValue->SetText(FText::AsNumber(Settings.BotCount));
	DifficultyValue->SetText(FText::FromString(BotUI::DifficultyName(Settings.Difficulty)));
	TeamValue->SetText(FText::FromString(BotUI::TeamName(Settings.PlayerTeam)));
	FillValue->SetText(FText::FromString(Settings.bFillTeams ? TEXT("ON") : TEXT("OFF")));
	const ESlateVisibility TeamVis = Settings.Mode == EBotMatchMode::FreeForAll ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
	TeamRow->SetVisibility(TeamVis);
	FillRow->SetVisibility(TeamVis);
}

void UBotMatchSettingsWidget::Apply()
{
	if (UBotMatchSubsystem* Sub = GetSubsystem())
	{
		Sub->SetSettings(Settings);      // clamps, fixes the map for the mode and saves
		Settings = Sub->GetSettings();
	}
	Refresh();
}

void UBotMatchSettingsWidget::StepMode(int32 Dir)
{
	const int32 Count = 4;
	do Settings.Mode = static_cast<EBotMatchMode>((static_cast<int32>(Settings.Mode) + Dir + Count) % Count);
	while (!UBotMatchSubsystem::IsModeOffered(Settings.Mode));
	if (UBotMatchSubsystem* Sub = GetSubsystem())
	{
		const TArray<FName> Maps = Sub->GetMapsForMode(Settings.Mode);
		if (Maps.Num() > 0 && !Maps.Contains(Settings.Map)) Settings.Map = Maps[0];
	}
	Apply();
}

void UBotMatchSettingsWidget::StepMap(int32 Dir)
{
	if (UBotMatchSubsystem* Sub = GetSubsystem())
	{
		const TArray<FName> Maps = Sub->GetMapsForMode(Settings.Mode);
		if (Maps.Num() > 0)
		{
			const int32 Index = FMath::Max(0, Maps.IndexOfByKey(Settings.Map));
			Settings.Map = Maps[(Index + Dir + Maps.Num()) % Maps.Num()];
		}
	}
	Apply();
}

void UBotMatchSettingsWidget::StepDifficulty(int32 Dir)
{
	const int32 Count = 5;
	Settings.Difficulty = static_cast<EBotDifficulty>((static_cast<int32>(Settings.Difficulty) + Dir + Count) % Count);
	Apply();
}

void UBotMatchSettingsWidget::OnModePrev() { StepMode(-1); }
void UBotMatchSettingsWidget::OnModeNext() { StepMode(1); }
void UBotMatchSettingsWidget::OnMapPrev() { StepMap(-1); }
void UBotMatchSettingsWidget::OnMapNext() { StepMap(1); }
void UBotMatchSettingsWidget::OnBotsPrev() { Settings.BotCount = FMath::Max(UBotMatchSubsystem::MinBots, Settings.BotCount - 1); Apply(); }
void UBotMatchSettingsWidget::OnBotsNext() { Settings.BotCount = FMath::Min(UBotMatchSubsystem::MaxBots, Settings.BotCount + 1); Apply(); }
void UBotMatchSettingsWidget::OnDiffPrev() { StepDifficulty(-1); }
void UBotMatchSettingsWidget::OnDiffNext() { StepDifficulty(1); }

void UBotMatchSettingsWidget::OnTeamCycle()
{
	switch (Settings.PlayerTeam)
	{
	case ETeam::ET_NoTeam: Settings.PlayerTeam = ETeam::ET_GreenTeam; break;
	case ETeam::ET_GreenTeam: Settings.PlayerTeam = ETeam::ET_GreyTeam; break;
	default: Settings.PlayerTeam = ETeam::ET_NoTeam; break;
	}
	Apply();
}

void UBotMatchSettingsWidget::OnFillToggle()
{
	Settings.bFillTeams = !Settings.bFillTeams;
	Apply();
}

void UBotMatchSettingsWidget::OnStart()
{
	Apply();
	if (UBotMatchSubsystem* Sub = GetSubsystem())
	{
		if (Sub->StartBotMatch())
		{
			RemoveFromParent();
		}
	}
}

void UBotMatchSettingsWidget::OnBack()
{
	RemoveFromParent();
}

void UBotMatchSettingsWidget::Open(APlayerController* PC)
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
