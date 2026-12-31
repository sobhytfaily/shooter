#include "ServerListPanel.h"
#include "Menu.h"
#include "HostSettings.h"
#include "MultiplayerSessionsSubsystem.h"
#include "ShooterUITheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "GeneralProjectSettings.h"
#include "Styling/CoreStyle.h"

namespace ServerUI
{
	const double RefreshEvery = 20.0, RefreshEmpty = 7.0, AgainAfter = 3.0, GiveUpAfter = 30.0;
	const float Room = 44.f, Corner = 6.f;   // of the panel
	const FLinearColor Quiet(0.78f, 0.77f, 0.75f, 1.f);   // second to the names, still easy to read

	// Without an answer Steam says 999 or more
	int32 ShownPing(const FOnlineSessionSearchResult& Result) { return Result.PingInMs >= 0 && Result.PingInMs < 999 ? Result.PingInMs : -1; }

	FLinearColor PingColor(int32 Ping)
	{
		if (Ping < 0) return FShooterUITheme::TextMuted;
		return Ping < 80 ? FShooterUITheme::Green : Ping < 150 ? FShooterUITheme::Accent : FShooterUITheme::Danger;
	}

	FButtonStyle RowStyle(bool bStripe, bool bChosen)
	{
		const FLinearColor Amber = FShooterUITheme::Accent;
		const FLinearColor Base(1.f, 1.f, 1.f, bStripe ? 0.04f : 0.012f);
		FButtonStyle Style;
		Style.SetNormal(FShooterUITheme::MakePanelBrush(bChosen ? FLinearColor(Amber.R, Amber.G, Amber.B, 0.15f) : Base, 0.f));
		Style.SetHovered(FShooterUITheme::MakePanelBrush(bChosen ? FLinearColor(Amber.R, Amber.G, Amber.B, 0.20f) : FLinearColor(1.f, 1.f, 1.f, 0.10f), 0.f));
		Style.SetPressed(FShooterUITheme::MakePanelBrush(FLinearColor(Amber.R, Amber.G, Amber.B, 0.26f), 0.f));
		Style.SetDisabled(FShooterUITheme::MakePanelBrush(Base, 0.f));
		Style.SetNormalPadding(FMargin(0.f));
		Style.SetPressedPadding(FMargin(0.f));
		return Style;
	}

	// A button is only its word, like on the start page: grey, white under the mouse, amber when it is the one
	void Word(UButton* Button, bool bOn)
	{
		if (!Button) return;
		FButtonStyle Style;
		const FSlateBrush Nothing = FShooterUITheme::MakePanelBrush(FLinearColor::Transparent, 0.f);
		Style.SetNormal(Nothing);
		Style.SetHovered(FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.07f), 0.f));
		Style.SetPressed(FShooterUITheme::MakePanelBrush(FLinearColor(1.f, 1.f, 1.f, 0.12f), 0.f));
		Style.SetDisabled(Nothing);
		Style.SetNormalForeground(FSlateColor(bOn ? FShooterUITheme::Accent : FLinearColor(1.f, 0.97f, 0.92f, 0.66f)));
		Style.SetHoveredForeground(FSlateColor(bOn ? FShooterUITheme::Accent : FLinearColor::White));
		Style.SetPressedForeground(FSlateColor(FShooterUITheme::Accent));
		Style.SetDisabledForeground(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 0.3f)));
		Style.SetNormalPadding(FMargin(12.f, 6.f));
		Style.SetPressedPadding(FMargin(12.f, 6.f));
		Button->SetStyle(Style);
	}

	void Place(UHorizontalBox* Box, UWidget* Child, EVerticalAlignment V = VAlign_Center, const FMargin& Pad = FMargin(0.f))
	{
		UHorizontalBoxSlot* Slot = Box->AddChildToHorizontalBox(Child);
		Slot->SetVerticalAlignment(V);
		Slot->SetPadding(Pad);
	}

	void Gap(UWidgetTree* Tree, UHorizontalBox* Box)
	{
		Box->AddChildToHorizontalBox(Tree->ConstructWidget<USpacer>())->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
}

// ---------------------------------------------------------------- one row

void UServerRow::Setup(UServerListPanel* InPanel, int32 InIndex, const FOnlineSessionSearchResult& Result, bool bStripe)
{
	using SS = UMultiplayerSessionsSubsystem;
	Panel = InPanel;
	Index = InIndex;
	bStriped = bStripe;
	Name = Result.Session.OwningUserName.IsEmpty() ? FString(TEXT("UNNAMED")) : Result.Session.OwningUserName;
	if (Name.Len() > 22) Name = Name.Left(20) + TEXT("..");
	Name += Name.EndsWith(TEXT("s"), ESearchCase::IgnoreCase) ? TEXT("' match") : TEXT("'s match");
	Mode = FHostSettings::NameOf(SS::GetMatchType(Result));
	Players = FString::Printf(TEXT("%d / %d"), SS::GetPlayers(Result), SS::GetCapacity(Result));
	Ping = ServerUI::ShownPing(Result);
	bPrivate = SS::IsPrivate(Result);
	bBots = SS::HasBots(Result);
	Version = SS::CompareVersion(Result);
	bFull = SS::GetPlayers(Result) >= SS::GetCapacity(Result);
}

TSharedRef<SWidget> UServerRow::RebuildWidget()
{
	using T = FShooterUITheme;
	if (WidgetTree && !WidgetTree->RootWidget && Panel.IsValid())
	{
		const UServerListPanel* P = Panel.Get();
		auto Cell = [this](UHorizontalBox* Line, UWidget* Child, float Width)
		{
			USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
			Box->SetWidthOverride(Width);
			Box->AddChild(Child);
			ServerUI::Place(Line, Box);
		};
		auto Chip = [this, P](const FString& Label, const FLinearColor& Color)
		{
			UTextBlock* Text = P->MakeText(this, Label, 10, Color, true);
			FSlateFontInfo Font = Text->GetFont();
			Font.LetterSpacing = 140;
			Text->SetFont(Font);
			return Text;
		};

		USizeBox* Frame = WidgetTree->ConstructWidget<USizeBox>();
		Frame->SetHeightOverride(UServerListPanel::RowH);
		WidgetTree->RootWidget = Frame;
		Button = WidgetTree->ConstructWidget<UButton>();
		Frame->AddChild(Button);

		UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
		Button->AddChild(Line);
		if (UButtonSlot* LineSlot = Cast<UButtonSlot>(Line->Slot))
		{
			LineSlot->SetPadding(FMargin(16.f, 0.f));
			LineSlot->SetHorizontalAlignment(HAlign_Left);
			LineSlot->SetVerticalAlignment(VAlign_Center);
		}

		UHorizontalBox* Who = WidgetTree->ConstructWidget<UHorizontalBox>();
		ServerUI::Place(Who, P->MakeText(this, Name, 15, T::Text, true));
		if (bPrivate) ServerUI::Place(Who, Chip(TEXT("PRIVATE"), T::Accent), VAlign_Center, FMargin(12.f, 0.f, 0.f, 0.f));
		if (bBots) ServerUI::Place(Who, Chip(TEXT("BOTS"), T::Grey), VAlign_Center, FMargin(8.f, 0.f, 0.f, 0.f));
		if (Version != 0) ServerUI::Place(Who, Chip(Version > 0 ? TEXT("NEWER VERSION") : TEXT("OLDER VERSION"), T::Grey), VAlign_Center, FMargin(8.f, 0.f, 0.f, 0.f));
		Cell(Line, Who, UServerListPanel::NameW);
		Cell(Line, P->MakeText(this, Mode, 14, ServerUI::Quiet, true), UServerListPanel::ModeW);
		Cell(Line, P->MakeText(this, bFull ? FString(TEXT("FULL")) : Players, 15, bFull ? T::Danger : T::Text, true), UServerListPanel::PlayersW);

		// Signal bars and the number
		UHorizontalBox* Signal = WidgetTree->ConstructWidget<UHorizontalBox>();
		const int32 Good = Ping < 0 ? 0 : Ping < 50 ? 4 : Ping < 90 ? 3 : Ping < 150 ? 2 : 1;
		for (int32 i = 0; i < 4; ++i)
		{
			USizeBox* Bar = WidgetTree->ConstructWidget<USizeBox>();
			Bar->SetWidthOverride(4.f);
			Bar->SetHeightOverride(5.f + i * 4.f);
			UBorder* Fill = WidgetTree->ConstructWidget<UBorder>();
			Fill->SetBrush(T::MakePanelBrush(i < Good ? ServerUI::PingColor(Ping) : FLinearColor(1.f, 1.f, 1.f, 0.13f), 1.f));
			Bar->AddChild(Fill);
			ServerUI::Place(Signal, Bar, VAlign_Bottom, FMargin(0.f, 0.f, 2.5f, 0.f));
		}
		ServerUI::Place(Signal, P->MakeText(this, Ping < 0 ? FString(TEXT("-")) : FString::FromInt(Ping), 15, ServerUI::PingColor(Ping), true), VAlign_Center, FMargin(9.f, 0.f, 0.f, 0.f));
		Cell(Line, Signal, UServerListPanel::PingW);

		Button->OnClicked.AddDynamic(this, &UServerRow::OnClicked);
		Restyle();
	}
	return Super::RebuildWidget();
}

void UServerRow::Restyle()
{
	if (Button) Button->SetStyle(ServerUI::RowStyle(bStriped, bChosen));
}

void UServerRow::SetSelected(bool bSelected)
{
	if (bChosen == bSelected) return;
	bChosen = bSelected;
	Restyle();
}

void UServerRow::OnClicked()
{
	if (UServerListPanel* P = Panel.Get()) P->RowClicked(Index);
}

// ---------------------------------------------------------------- the panel

void UServerListPanel::Init(UMenu* InMenu, const FSlateFontInfo& InFont)
{
	Menu = InMenu;
	BaseFont = InFont;
	bHasBaseFont = BaseFont.HasValidFont();
}

TSharedRef<SWidget> UServerListPanel::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget) BuildTree();
	return Super::RebuildWidget();
}

UTextBlock* UServerListPanel::MakeText(UUserWidget* Owner, const FString& InText, int32 Size, const FLinearColor& Color, bool bPlain) const
{
	UTextBlock* T = Owner->WidgetTree->ConstructWidget<UTextBlock>();
	T->SetText(FText::FromString(InText));
	FSlateFontInfo Font = bHasBaseFont && !bPlain ? BaseFont : FCoreStyle::GetDefaultFontStyle("Regular", Size);
	Font.Size = Size;
	if (bPlain) Font.LetterSpacing = 20;
	T->SetFont(Font);
	T->SetColorAndOpacity(FSlateColor(Color));
	return T;
}

UButton* UServerListPanel::MakeButton(const FString& Label, int32 Size)
{
	UButton* B = WidgetTree->ConstructWidget<UButton>();
	UTextBlock* Text = MakeText(this, Label, Size, FShooterUITheme::Text);
	Text->SetColorAndOpacity(FSlateColor::UseForeground());
	B->AddChild(Text);
	ServerUI::Word(B, false);
	return B;
}

void UServerListPanel::BuildTree()
{
	using T = FShooterUITheme;
	const float Wide = NameW + ModeW + PlayersW + PingW + 32.f;

	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>();
	Backdrop->SetBrushColor(FLinearColor::Transparent);
	Backdrop->SetHorizontalAlignment(HAlign_Left);
	Backdrop->SetVerticalAlignment(VAlign_Center);
	Backdrop->SetPadding(FMargin(120.f - ServerUI::Room, 0.f, 0.f, 0.f));
	WidgetTree->RootWidget = Backdrop;
	// A dark panel with room around the words, so that the fight behind it never runs through them
	UBorder* Card = WidgetTree->ConstructWidget<UBorder>();
	Card->SetBrush(T::MakePanelBrush(FLinearColor(0.006f, 0.006f, 0.009f, 0.90f), ServerUI::Corner));
	Card->SetPadding(FMargin(ServerUI::Room, 36.f, ServerUI::Room, 28.f));
	Backdrop->AddChild(Card);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Card->AddChild(Column);

	// MULTIPLAYER ........ ALL  FREE FOR ALL  TEAMS  SEARCH AND DESTROY
	UHorizontalBox* Top = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Top);
	ServerUI::Place(Top, MakeText(this, TEXT("MULTIPLAYER"), 30, T::Text));
	ServerUI::Gap(WidgetTree, Top);
	const TCHAR* FilterNames[] = { TEXT("ALL"), TEXT("FREE FOR ALL"), TEXT("TEAMS"), TEXT("SEARCH AND DESTROY") }   /* the modes in the order of HostSettings.cpp */;
	for (const TCHAR* FilterName : FilterNames)
	{
		UButton* B = MakeButton(FilterName, 14);
		FilterButtons.Add(B);
		ServerUI::Place(Top, B, VAlign_Bottom, FMargin(4.f, 0.f, 0.f, 0.f));
	}
	FilterButtons[0]->OnClicked.AddDynamic(this, &ThisClass::OnFilterAll);
	FilterButtons[1]->OnClicked.AddDynamic(this, &ThisClass::OnFilter0);
	FilterButtons[2]->OnClicked.AddDynamic(this, &ThisClass::OnFilter1);
	FilterButtons[3]->OnClicked.AddDynamic(this, &ThisClass::OnFilter2);

	USizeBox* RuleBox = WidgetTree->ConstructWidget<USizeBox>();
	RuleBox->SetHeightOverride(2.f);
	RuleBox->SetWidthOverride(44.f);
	UBorder* Rule = WidgetTree->ConstructWidget<UBorder>();
	Rule->SetBrushColor(T::Accent);
	RuleBox->AddChild(Rule);
	UVerticalBoxSlot* RuleSlot = Column->AddChildToVerticalBox(RuleBox);
	RuleSlot->SetPadding(FMargin(0.f, 8.f, 0.f, 26.f));
	RuleSlot->SetHorizontalAlignment(HAlign_Left);

	// Column heads, a click sorts
	UHorizontalBox* Heads = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Heads)->SetPadding(FMargin(16.f, 0.f, 16.f, 6.f));
	auto Head = [&](float Width)
	{
		UButton* B = WidgetTree->ConstructWidget<UButton>();
		UTextBlock* Text = MakeText(this, TEXT(""), 12, ServerUI::Quiet, true);
		B->AddChild(Text);
		HeadTexts.Add(Text);
		FButtonStyle Style;
		for (FSlateBrush* Brush : { &Style.Normal, &Style.Hovered, &Style.Pressed, &Style.Disabled }) Brush->DrawAs = ESlateBrushDrawType::NoDrawType;
		Style.SetNormalPadding(FMargin(0.f));
		Style.SetPressedPadding(FMargin(0.f));
		B->SetStyle(Style);
		if (UButtonSlot* TextSlot = Cast<UButtonSlot>(Text->Slot))
		{
			TextSlot->SetPadding(FMargin(0.f));
			TextSlot->SetHorizontalAlignment(HAlign_Left);
		}
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(Width);
		Box->AddChild(B);
		ServerUI::Place(Heads, Box);
		return B;
	};
	Head(NameW)->OnClicked.AddDynamic(this, &ThisClass::OnSortName);
	Head(ModeW)->OnClicked.AddDynamic(this, &ThisClass::OnSortMode);
	Head(PlayersW)->OnClicked.AddDynamic(this, &ThisClass::OnSortPlayers);
	Head(PingW)->OnClicked.AddDynamic(this, &ThisClass::OnSortPing);

	// The list, with a message in its place while it is empty
	USizeBox* ListBox = WidgetTree->ConstructWidget<USizeBox>();
	ListBox->SetWidthOverride(Wide);
	ListBox->SetHeightOverride(8.f * (RowH + 4.f));
	Column->AddChildToVerticalBox(ListBox);
	UOverlay* Stack = WidgetTree->ConstructWidget<UOverlay>();
	ListBox->AddChild(Stack);
	List = WidgetTree->ConstructWidget<UScrollBox>();
	FScrollBarStyle Bar = List->GetWidgetBarStyle();
	auto Thin = [](const FLinearColor& Color)
	{
		FSlateBrush Brush = T::MakePanelBrush(Color, 1.f);
		Brush.ImageSize = FVector2f(3.f, 3.f);   // or the brush makes the bar wide
		return Brush;
	};
	const FSlateBrush Nothing = Thin(FLinearColor::Transparent);
	Bar.SetNormalThumbImage(Thin(FLinearColor(1.f, 1.f, 1.f, 0.22f)));
	Bar.SetHoveredThumbImage(Thin(FLinearColor(1.f, 1.f, 1.f, 0.45f)));
	Bar.SetDraggedThumbImage(Thin(T::Accent));
	Bar.SetVerticalBackgroundImage(Nothing);
	Bar.SetVerticalTopSlotImage(Nothing);
	Bar.SetVerticalBottomSlotImage(Nothing);
	List->SetWidgetBarStyle(Bar);
	List->SetScrollbarThickness(FVector2D(3.f, 3.f));
	List->SetScrollbarPadding(FMargin(8.f, 0.f, 0.f, 4.f));
	UOverlaySlot* ListSlot = Stack->AddChildToOverlay(List);
	ListSlot->SetHorizontalAlignment(HAlign_Fill);
	ListSlot->SetVerticalAlignment(VAlign_Fill);
	EmptyBox = WidgetTree->ConstructWidget<UVerticalBox>();
	EmptyText = MakeText(this, TEXT(""), 24, T::Text);
	EmptyHint = MakeText(this, TEXT(""), 14, ServerUI::Quiet, true);
	EmptyBox->AddChildToVerticalBox(EmptyText)->SetHorizontalAlignment(HAlign_Center);
	EmptyBox->AddChildToVerticalBox(EmptyHint)->SetHorizontalAlignment(HAlign_Center);
	UOverlaySlot* EmptySlot = Stack->AddChildToOverlay(EmptyBox);
	EmptySlot->SetHorizontalAlignment(HAlign_Center);
	EmptySlot->SetVerticalAlignment(VAlign_Center);

	// 3 MATCHES  12 PLAYERS PLAYING ........ status
	UHorizontalBox* Info = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Info)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	CountText = MakeText(this, TEXT(""), 12, ServerUI::Quiet, true);
	ServerUI::Place(Info, CountText);
	ServerUI::Gap(WidgetTree, Info);
	StatusText = MakeText(this, TEXT(" "), 15, T::Accent);
	ServerUI::Place(Info, StatusText);

	// Asking for the password of a private match
	CodeRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBoxSlot* CodeSlot = Column->AddChildToVerticalBox(CodeRow);
	CodeSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	CodeSlot->SetHorizontalAlignment(HAlign_Right);
	ServerUI::Place(CodeRow, MakeText(this, TEXT("PASSWORD"), 18, T::Text), VAlign_Center, FMargin(0.f, 0.f, 14.f, 0.f));
	USizeBox* CodeSize = WidgetTree->ConstructWidget<USizeBox>();
	CodeSize->SetWidthOverride(230.f);
	CodeSize->SetHeightOverride(40.f);
	CodeBox = WidgetTree->ConstructWidget<UEditableTextBox>();
	FEditableTextBoxStyle Style = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
	Style.SetBackgroundImageNormal(T::MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.5f), 0.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.25f)));
	Style.SetBackgroundImageHovered(T::MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.5f), 0.f, 1.f, T::Accent));
	Style.SetBackgroundImageFocused(T::MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.6f), 0.f, 1.f, T::Accent));
	Style.SetForegroundColor(FSlateColor(T::Accent));
	Style.SetFocusedForegroundColor(FSlateColor(T::Accent));
	Style.SetBackgroundColor(FSlateColor(FLinearColor::White));
	Style.TextStyle.SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 17));
	Style.SetPadding(FMargin(12.f, 6.f));
	CodeBox->WidgetStyle = Style;
	CodeBox->SetClearKeyboardFocusOnCommit(false);
	CodeSize->AddChild(CodeBox);
	ServerUI::Place(CodeRow, CodeSize);
	CodeJoin = MakeButton(TEXT("JOIN"), 18);
	ServerUI::Place(CodeRow, CodeJoin, VAlign_Center, FMargin(12.f, 0.f, 0.f, 0.f));
	CodeCancel = MakeButton(TEXT("CANCEL"), 18);
	ServerUI::Place(CodeRow, CodeCancel, VAlign_Center, FMargin(12.f, 0.f, 0.f, 0.f));
	CodeRow->SetVisibility(ESlateVisibility::Collapsed);

	// BACK  REFRESH ........ CREATE MATCH  QUICK JOIN  JOIN
	UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Buttons)->SetPadding(FMargin(0.f, 14.f, 0.f, 0.f));
	BackButton = MakeButton(TEXT("BACK"), 20);
	ServerUI::Place(Buttons, BackButton);
	RefreshButton = MakeButton(TEXT("REFRESH"), 20);
	ServerUI::Place(Buttons, RefreshButton, VAlign_Center, FMargin(12.f, 0.f, 0.f, 0.f));
	ServerUI::Gap(WidgetTree, Buttons);
	CreateButton = MakeButton(TEXT("CREATE MATCH"), 20);
	ServerUI::Place(Buttons, CreateButton, VAlign_Center, FMargin(12.f, 0.f, 0.f, 0.f));
	QuickButton = MakeButton(TEXT("QUICK JOIN"), 20);
	ServerUI::Place(Buttons, QuickButton, VAlign_Center, FMargin(12.f, 0.f, 0.f, 0.f));
	JoinButton = MakeButton(TEXT("JOIN"), 20);
	ServerUI::Place(Buttons, JoinButton, VAlign_Center, FMargin(12.f, 0.f, 0.f, 0.f));

	BackButton->OnClicked.AddDynamic(this, &ThisClass::OnBack);
	RefreshButton->OnClicked.AddDynamic(this, &ThisClass::OnRefresh);
	CreateButton->OnClicked.AddDynamic(this, &ThisClass::OnCreate);
	QuickButton->OnClicked.AddDynamic(this, &ThisClass::OnQuick);
	JoinButton->OnClicked.AddDynamic(this, &ThisClass::OnJoin);
	CodeJoin->OnClicked.AddDynamic(this, &ThisClass::OnCodeJoin);
	CodeCancel->OnClicked.AddDynamic(this, &ThisClass::OnCodeCancel);
	CodeBox->OnTextCommitted.AddDynamic(this, &ThisClass::OnCodeCommitted);
	SetFilter(Filter);
}

void UServerListPanel::Open(APlayerController* PC)
{
	SetIsFocusable(true);
	SetRenderOpacity(0.f);
	AddToViewport(50);
	Focus(PC);
	AskForCode(false);
	SetBusy(false, FString());
	Search();
}

void UServerListPanel::Focus(APlayerController* PC)
{
	if (!PC) return;
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
}

void UServerListPanel::Search()
{
	if (bSearching || bBusyNow || !Menu.IsValid()) return;
	bSearching = true;
	SearchSince = FPlatformTime::Seconds();
	NextSearch = FPlatformTime::Seconds() + ServerUI::RefreshEvery;
	UpdateButtons();
	if (Found.Num() == 0) Rebuild();
	Menu->FindFromPanel();
}

void UServerListPanel::SetResults(const TArray<FOnlineSessionSearchResult>& Results, bool bAnswered)
{
	bSearching = false;
	bNoAnswer = !bAnswered;
	if (bNoAnswer)
	{
		NextSearch = FPlatformTime::Seconds() + ServerUI::AgainAfter;
		Rebuild();
		return;
	}
	bSearched = true;
	Found.Reset();
	TSet<FString> Seen;
	for (const FOnlineSessionSearchResult& Result : Results)
	{
		if (!Result.IsValid() || UMultiplayerSessionsSubsystem::GetMatchType(Result).IsEmpty()) continue;
		bool bTwice = false;
		Seen.Add(Result.GetSessionIdStr(), &bTwice);
		if (!bTwice) Found.Add(Result);
	}
#if !UE_BUILD_SHIPPING
	// For pictures of a full list with nobody online: -ShowMatches=12
	int32 Samples = 0;
	FParse::Value(FCommandLine::Get(), TEXT("-ShowMatches="), Samples);
	for (int32 i = 0; i < Samples; ++i)
	{
		FOnlineSessionSearchResult& Result = Found.AddDefaulted_GetRef();
		const TCHAR* Hosts[] = { TEXT("Maverick"), TEXT("Wraith"), TEXT("Iron Fox"), TEXT("NightOwl_77"), TEXT("Bones"), TEXT("The Quiet Professional") };
		Result.Session.OwningUserName = Hosts[i % 6];
		Result.PingInMs = 24 + i * 37 % 240;
		Result.Session.SessionSettings.NumPublicConnections = 12;
		Result.Session.NumOpenPublicConnections = (i + 1) * 5 % 12;
		Result.Session.SessionSettings.Set(FName(TEXT("MatchType")), FString(FHostSettings::ModeType(i % FHostSettings::NumModes())), EOnlineDataAdvertisementType::ViaOnlineService);
		Result.Session.SessionSettings.Set(FName(TEXT("UAPRIVATE")), int32(i % 4 == 1), EOnlineDataAdvertisementType::ViaOnlineService);
		Result.Session.SessionSettings.Set(FName(TEXT("UABOTS")), int32(i % 3 != 1), EOnlineDataAdvertisementType::ViaOnlineService);
		if (i % 7 != 3) Result.Session.SessionSettings.Set(FName(TEXT("UAVERSION")), i ? GetDefault<UGeneralProjectSettings>()->ProjectVersion : FString(TEXT("99.0")), EOnlineDataAdvertisementType::ViaOnlineService);
	}
#endif
	NextSearch = FPlatformTime::Seconds() + (Found.Num() ? ServerUI::RefreshEvery : ServerUI::RefreshEmpty);
	Rebuild();
}

void UServerListPanel::Rebuild()
{
	using SS = UMultiplayerSessionsSubsystem;
	if (!List) return;
	Shown.Reset();
	for (int32 i = 0; i < Found.Num(); ++i)
	{
		if (Filter < 0 || SS::GetMatchType(Found[i]) == FHostSettings::ModeType(Filter)) Shown.Add(i);
	}
	Shown.StableSort([this](int32 IndexA, int32 IndexB)
	{
		const FOnlineSessionSearchResult& A = Found[bDescending ? IndexB : IndexA];
		const FOnlineSessionSearchResult& B = Found[bDescending ? IndexA : IndexB];
		const int32 PingA = ServerUI::ShownPing(A), PingB = ServerUI::ShownPing(B);
		switch (Sort)
		{
		case EServerSort::Name:    return A.Session.OwningUserName.Compare(B.Session.OwningUserName, ESearchCase::IgnoreCase) < 0;
		case EServerSort::Mode:    return SS::GetMatchType(A) < SS::GetMatchType(B);
		case EServerSort::Players: return SS::GetPlayers(A) < SS::GetPlayers(B);
		default:                   return (PingA < 0 ? 9999 : PingA) < (PingB < 0 ? 9999 : PingB);
		}
	});

	const float Offset = List->GetScrollOffset();
	List->ClearChildren();
	Rows.Reset();
	bool bStillThere = false;
	for (int32 i = 0; i < Shown.Num(); ++i)
	{
		const FOnlineSessionSearchResult& Result = Found[Shown[i]];
		UServerRow* Row = CreateWidget<UServerRow>(this, UServerRow::StaticClass());
		Row->Setup(this, i, Result, i % 2 == 0);
		const bool bChosen = !SelectedId.IsEmpty() && Result.GetSessionIdStr() == SelectedId;
		Row->SetSelected(bChosen);
		bStillThere |= bChosen;
		Row->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
		List->AddChild(Row);
		Rows.Add(Row);
	}
	List->SetScrollOffset(Offset);
	if (!bStillThere) SelectedId.Reset();

	const bool bEmpty = Shown.Num() == 0;
	EmptyBox->SetVisibility(bEmpty ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bEmpty)
	{
		const bool bLooking = bSearching || !bSearched;
		if (bNoAnswer)
		{
			const bool bOff = UMultiplayerSessionsSubsystem::SteamMissing();
			EmptyText->SetText(FText::FromString(bOff ? TEXT("NOT CONNECTED TO STEAM") : TEXT("STEAM DOES NOT ANSWER")));
			EmptyHint->SetText(FText::FromString(bOff ? TEXT("Start Steam, then start the game again") : TEXT("Trying again")));
		}
		else EmptyText->SetText(FText::FromString(bLooking ? TEXT("LOOKING FOR MATCHES...") : Found.Num() > 0 ? TEXT("NO MATCH IN THIS MODE") : TEXT("NO MATCHES RIGHT NOW")));
		if (!bNoAnswer) EmptyHint->SetText(FText::FromString(bLooking ? TEXT(" ") : Found.Num() > 0 ? TEXT("Choose ALL to see more") : TEXT("Create one")));
	}
	int32 People = 0;
	for (const FOnlineSessionSearchResult& Result : Found) People += SS::GetPlayers(Result);
	CountText->SetText(FText::FromString(Found.Num() == 0 ? FString(TEXT(" ")) : FString::Printf(TEXT("%d %s     %d %s"),
		Found.Num(), Found.Num() == 1 ? TEXT("MATCH") : TEXT("MATCHES"), People, People == 1 ? TEXT("PLAYER") : TEXT("PLAYERS"))));

	const TCHAR* Names[] = { TEXT("MATCH"), TEXT("MODE"), TEXT("PLAYERS"), TEXT("PING") };
	for (int32 i = 0; i < HeadTexts.Num(); ++i)
	{
		const bool bOn = (int32)Sort == i;
		HeadTexts[i]->SetText(FText::FromString(FString(Names[i]) + (bOn ? (bDescending ? TEXT("  \u25BC") : TEXT("  \u25B2")) : TEXT(""))));
		HeadTexts[i]->SetColorAndOpacity(FSlateColor(bOn ? FShooterUITheme::Accent : ServerUI::Quiet));
	}
	UpdateButtons();
}

const FOnlineSessionSearchResult* UServerListPanel::GetSelected() const
{
	return SelectedId.IsEmpty() ? nullptr : Found.FindByPredicate([this](const FOnlineSessionSearchResult& R) { return R.GetSessionIdStr() == SelectedId; });
}

void UServerListPanel::UpdateButtons()
{
	if (!JoinButton) return;
	const bool bCanJoin = !bBusyNow && GetSelected() != nullptr;
	JoinButton->SetIsEnabled(bCanJoin);
	ServerUI::Word(JoinButton, bCanJoin);
	QuickButton->SetIsEnabled(!bBusyNow && Shown.Num() > 0);
	RefreshButton->SetIsEnabled(!bBusyNow && !bSearching);
	CreateButton->SetIsEnabled(!bBusyNow);
	ServerUI::Word(CreateButton, !bBusyNow && bSearched && Found.Num() == 0);
	List->SetIsEnabled(!bBusyNow);
}

void UServerListPanel::SetBusy(bool bBusy, const FString& Status)
{
	bBusyNow = bBusy;
	if (StatusText) StatusText->SetText(FText::FromString(Status.IsEmpty() ? FString(TEXT(" ")) : Status));
	// A failed join: the list is probably out of date
	if (!bBusy && !Status.IsEmpty()) NextSearch = FMath::Min(NextSearch, FPlatformTime::Seconds() + 1.5);
	UpdateButtons();
}

void UServerListPanel::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	SetRenderOpacity(FMath::Min(1.f, GetRenderOpacity() + InDeltaTime * 6.f));
	const bool bTyping = CodeRow && CodeRow->GetVisibility() == ESlateVisibility::Visible;
	const bool bCreating = Menu.IsValid() && Menu->IsCreatePageOpen();
	if (bSearching && FPlatformTime::Seconds() - SearchSince > ServerUI::GiveUpAfter) SetResults({}, false);   // or REFRESH stays grey for good
	if (!bBusyNow && !bSearching && !bTyping && !bCreating && FPlatformTime::Seconds() > NextSearch) Search();
}

FReply UServerListPanel::NativeOnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (CodeRow && CodeRow->GetVisibility() == ESlateVisibility::Visible) OnCodeCancel();
		else OnBack();
		return FReply::Handled();
	}
	if (Key == EKeys::F5 || Key == EKeys::Gamepad_FaceButton_Top)
	{
		OnRefresh();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(MyGeometry, Event);
}

void UServerListPanel::SetFilter(int32 InFilter)
{
	Filter = InFilter;
	for (int32 i = 0; i < FilterButtons.Num(); ++i) ServerUI::Word(FilterButtons[i], i == Filter + 1);
	Rebuild();
}

void UServerListPanel::SortBy(EServerSort Column)
{
	bDescending = Sort == Column ? !bDescending : Column == EServerSort::Players;   // fullest first
	Sort = Column;
	Rebuild();
}

void UServerListPanel::RowClicked(int32 Index)
{
	if (bBusyNow || !Shown.IsValidIndex(Index)) return;
	const double Now = FPlatformTime::Seconds();
	const bool bAgain = Index == LastClicked && Now - LastClick < 0.45;
	LastClicked = Index;
	LastClick = Now;
	SelectedId = Found[Shown[Index]].GetSessionIdStr();
	for (int32 i = 0; i < Rows.Num(); ++i) Rows[i]->SetSelected(i == Index);
	AskForCode(false);
	SetBusy(false, FString());
	if (bAgain) OnJoin();
}

void UServerListPanel::JoinThis(const FOnlineSessionSearchResult& Result)
{
	Pending = Result;
	const int32 Version = UMultiplayerSessionsSubsystem::CompareVersion(Result);
	if (Version > 0) SetBusy(false, TEXT("THAT MATCH HAS A NEWER VERSION. RESTART THE GAME TO UPDATE"));
	else if (Version < 0) SetBusy(false, TEXT("THAT HOST STILL HAS AN OLDER VERSION"));
	else if (UMultiplayerSessionsSubsystem::GetPlayers(Result) >= UMultiplayerSessionsSubsystem::GetCapacity(Result)) SetBusy(false, TEXT("THAT MATCH IS FULL"));
	else if (UMultiplayerSessionsSubsystem::IsPrivate(Result)) AskForCode(true);
	else Join(Result, FString());
}

void UServerListPanel::Join(const FOnlineSessionSearchResult& Result, const FString& Code)
{
	if (!Menu.IsValid()) return;
	AskForCode(false);
	SetBusy(true, FString::Printf(TEXT("JOINING %s..."), *Result.Session.OwningUserName.ToUpper()));
	Menu->JoinFromPanel(Result, Code);
}

void UServerListPanel::AskForCode(bool bAsk)
{
	if (!CodeRow) return;
	CodeRow->SetVisibility(bAsk ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	if (!bAsk) return;
	CodeBox->SetText(FText::GetEmpty());
	StatusText->SetText(FText::FromString(TEXT("ASK THE HOST FOR THE PASSWORD")));
	CodeBox->SetKeyboardFocus();
}

void UServerListPanel::OnCodeJoin()
{
	const FString Code = CodeBox->GetText().ToString().TrimStartAndEnd().ToUpper();
	if (Code.IsEmpty() || bBusyNow) return;
	if (!UMultiplayerSessionsSubsystem::IsCodeRight(Pending, Code))
	{
		StatusText->SetText(FText::FromString(TEXT("WRONG PASSWORD")));
		CodeBox->SetText(FText::GetEmpty());
		CodeBox->SetKeyboardFocus();
		return;
	}
	Join(FOnlineSessionSearchResult(Pending), Code);
}

void UServerListPanel::OnCodeCommitted(const FText& Text, ETextCommit::Type Commit)
{
	if (Commit == ETextCommit::OnEnter) OnCodeJoin();
}

void UServerListPanel::OnCodeCancel()
{
	AskForCode(false);
	StatusText->SetText(FText::FromString(TEXT(" ")));
}

void UServerListPanel::OnJoin()
{
	if (const FOnlineSessionSearchResult* Result = GetSelected()) JoinThis(FOnlineSessionSearchResult(*Result));
}

void UServerListPanel::OnQuick()
{
	// The closest open match of the shown ones; between equally close ones the one with more players
	using SS = UMultiplayerSessionsSubsystem;
	const FOnlineSessionSearchResult* Best = nullptr;
	int32 BestScore = MAX_int32;
	for (int32 i : Shown)
	{
		const FOnlineSessionSearchResult& Result = Found[i];
		if (SS::IsPrivate(Result) || SS::CompareVersion(Result) != 0 || SS::GetPlayers(Result) >= SS::GetCapacity(Result)) continue;
		const int32 Ping = ServerUI::ShownPing(Result);
		const int32 Score = ((Ping < 0 ? 300 : Ping) / 25) * 100 - SS::GetPlayers(Result);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = &Result;
		}
	}
	if (Best) JoinThis(FOnlineSessionSearchResult(*Best));
	else SetBusy(false, TEXT("NO OPEN PUBLIC MATCH. CREATE ONE"));
}

void UServerListPanel::OnRefresh()
{
	StatusText->SetText(FText::FromString(TEXT(" ")));
	Search();
}

void UServerListPanel::OnCreate()
{
	if (Menu.IsValid()) Menu->OpenCreatePage();
}

void UServerListPanel::OnBack()
{
	if (Menu.IsValid()) Menu->OnMultiplayerPanelClosed();
	RemoveFromParent();
}
