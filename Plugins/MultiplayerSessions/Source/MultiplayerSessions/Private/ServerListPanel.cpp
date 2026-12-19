#include "ServerListPanel.h"
#include "Menu.h"
#include "MultiplayerPanel.h"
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
#include "Styling/CoreStyle.h"

namespace ServerUI
{
	const double RefreshEvery = 20.0;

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
		const FLinearColor Base(1.f, 1.f, 1.f, bStripe ? 0.045f : 0.018f);
		FButtonStyle Style;
		Style.SetNormal(FShooterUITheme::MakePanelBrush(bChosen ? FLinearColor(Amber.R, Amber.G, Amber.B, 0.16f) : Base, 3.f, bChosen ? 1.5f : 0.f, Amber));
		Style.SetHovered(FShooterUITheme::MakePanelBrush(FLinearColor(Amber.R, Amber.G, Amber.B, bChosen ? 0.22f : 0.09f), 3.f, bChosen ? 1.5f : 1.f, bChosen ? Amber : FLinearColor(Amber.R, Amber.G, Amber.B, 0.45f)));
		Style.SetPressed(FShooterUITheme::MakePanelBrush(FLinearColor(Amber.R, Amber.G, Amber.B, 0.28f), 3.f, 1.5f, Amber));
		Style.SetDisabled(FShooterUITheme::MakePanelBrush(Base, 3.f));
		Style.SetNormalPadding(FMargin(0.f));
		Style.SetPressedPadding(FMargin(0.f));
		return Style;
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
	Mode = UMultiplayerPanel::GetModeName(SS::GetMatchType(Result));
	Players = FString::Printf(TEXT("%d / %d"), SS::GetPlayers(Result), SS::GetCapacity(Result));
	Ping = ServerUI::ShownPing(Result);
	bPrivate = SS::IsPrivate(Result);
	bBots = SS::HasBots(Result);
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
			UBorder* Plate = WidgetTree->ConstructWidget<UBorder>();
			Plate->SetBrush(T::MakePanelBrush(FLinearColor(Color.R, Color.G, Color.B, 0.14f), 3.f, 1.f, FLinearColor(Color.R, Color.G, Color.B, 0.6f)));
			Plate->SetPadding(FMargin(7.f, 1.f, 7.f, 2.f));
			Plate->AddChild(P->MakeText(this, Label, 9, Color, true));
			return Plate;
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
		ServerUI::Place(Who, P->MakeText(this, Name, 14, T::Text, true));
		if (bPrivate) ServerUI::Place(Who, Chip(TEXT("PRIVATE"), T::Accent), VAlign_Center, FMargin(12.f, 0.f, 0.f, 0.f));
		if (bBots) ServerUI::Place(Who, Chip(TEXT("BOTS"), T::Grey), VAlign_Center, FMargin(8.f, 0.f, 0.f, 0.f));
		Cell(Line, Who, UServerListPanel::NameW);
		Cell(Line, P->MakeText(this, Mode, 13, T::TextMuted, true), UServerListPanel::ModeW);
		Cell(Line, P->MakeText(this, bFull ? FString(TEXT("FULL")) : Players, 14, bFull ? T::Danger : T::Text, true), UServerListPanel::PlayersW);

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
		ServerUI::Place(Signal, P->MakeText(this, Ping < 0 ? FString(TEXT("-")) : FString::FromInt(Ping), 14, ServerUI::PingColor(Ping), true), VAlign_Center, FMargin(9.f, 0.f, 0.f, 0.f));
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
	FSlateFontInfo Font = bHasBaseFont && !bPlain ? BaseFont : FCoreStyle::GetDefaultFontStyle("Bold", Size);
	Font.Size = Size;
	T->SetFont(Font);
	T->SetColorAndOpacity(FSlateColor(Color));
	if (!bPlain) FShooterUITheme::StyleText(T, 1);
	return T;
}

UButton* UServerListPanel::MakeButton(const FString& Label, int32 Size)
{
	UButton* B = WidgetTree->ConstructWidget<UButton>();
	B->AddChild(MakeText(this, Label, Size, FShooterUITheme::Text));
	FShooterUITheme::StyleButton(B, false);
	return B;
}

void UServerListPanel::BuildTree()
{
	using T = FShooterUITheme;
	const float Wide = NameW + ModeW + PlayersW + PingW + 32.f;

	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>();
	Backdrop->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.6f));
	Backdrop->SetHorizontalAlignment(HAlign_Center);
	Backdrop->SetVerticalAlignment(VAlign_Center);
	WidgetTree->RootWidget = Backdrop;

	UBorder* Plate = WidgetTree->ConstructWidget<UBorder>();
	Plate->SetBrush(T::MakePanelBrush(FLinearColor(0.01f, 0.012f, 0.015f, 0.93f), 4.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.08f)));
	Plate->SetPadding(FMargin(40.f, 28.f));
	Backdrop->AddChild(Plate);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Plate->AddChild(Column);

	// ONLINE OPERATIONS / SERVERS ........ ALL | FFA | TEAMS | FLAG
	UHorizontalBox* Top = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Top);
	UVerticalBox* Titles = WidgetTree->ConstructWidget<UVerticalBox>();
	Titles->AddChildToVerticalBox(MakeText(this, TEXT("ONLINE OPERATIONS"), 14, T::Accent));
	Titles->AddChildToVerticalBox(MakeText(this, TEXT("SERVERS"), 40, T::Text));
	ServerUI::Place(Top, Titles);
	ServerUI::Gap(WidgetTree, Top);
	const TCHAR* FilterNames[] = { TEXT("ALL"), TEXT("FREE FOR ALL"), TEXT("TEAMS"), TEXT("BOMB") }   /* the modes in the order of MultiplayerPanel.cpp */;
	for (const TCHAR* FilterName : FilterNames)
	{
		UButton* B = MakeButton(FilterName, 14);
		FilterButtons.Add(B);
		ServerUI::Place(Top, B, VAlign_Bottom, FMargin(8.f, 0.f, 0.f, 6.f));
	}
	FilterButtons[0]->OnClicked.AddDynamic(this, &ThisClass::OnFilterAll);
	FilterButtons[1]->OnClicked.AddDynamic(this, &ThisClass::OnFilter0);
	FilterButtons[2]->OnClicked.AddDynamic(this, &ThisClass::OnFilter1);
	FilterButtons[3]->OnClicked.AddDynamic(this, &ThisClass::OnFilter2);

	USizeBox* RuleBox = WidgetTree->ConstructWidget<USizeBox>();
	RuleBox->SetHeightOverride(2.f);
	UBorder* Rule = WidgetTree->ConstructWidget<UBorder>();
	Rule->SetBrushColor(T::Accent);
	RuleBox->AddChild(Rule);
	Column->AddChildToVerticalBox(RuleBox)->SetPadding(FMargin(0.f, 6.f, 0.f, 10.f));

	// Column heads, a click sorts
	UHorizontalBox* Heads = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Heads)->SetPadding(FMargin(16.f, 0.f, 16.f, 6.f));
	auto Head = [&](float Width)
	{
		UButton* B = WidgetTree->ConstructWidget<UButton>();
		UTextBlock* Text = MakeText(this, TEXT(""), 10, T::TextMuted, true);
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
	UOverlaySlot* ListSlot = Stack->AddChildToOverlay(List);
	ListSlot->SetHorizontalAlignment(HAlign_Fill);
	ListSlot->SetVerticalAlignment(VAlign_Fill);
	EmptyBox = WidgetTree->ConstructWidget<UVerticalBox>();
	EmptyText = MakeText(this, TEXT(""), 24, T::Text);
	EmptyHint = MakeText(this, TEXT(""), 13, T::TextMuted, true);
	EmptyBox->AddChildToVerticalBox(EmptyText)->SetHorizontalAlignment(HAlign_Center);
	EmptyBox->AddChildToVerticalBox(EmptyHint)->SetHorizontalAlignment(HAlign_Center);
	UOverlaySlot* EmptySlot = Stack->AddChildToOverlay(EmptyBox);
	EmptySlot->SetHorizontalAlignment(HAlign_Center);
	EmptySlot->SetVerticalAlignment(VAlign_Center);

	// 3 MATCHES  12 PLAYERS PLAYING ........ status
	UHorizontalBox* Info = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Info)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	CountText = MakeText(this, TEXT(""), 11, T::TextMuted, true);
	ServerUI::Place(Info, CountText);
	ServerUI::Gap(WidgetTree, Info);
	StatusText = MakeText(this, TEXT(" "), 15, T::Accent);
	ServerUI::Place(Info, StatusText);

	// Asking for the code of a private match
	CodeRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	UVerticalBoxSlot* CodeSlot = Column->AddChildToVerticalBox(CodeRow);
	CodeSlot->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
	CodeSlot->SetHorizontalAlignment(HAlign_Right);
	ServerUI::Place(CodeRow, MakeText(this, TEXT("PRIVATE MATCH. CODE"), 18, T::Text), VAlign_Center, FMargin(0.f, 0.f, 14.f, 0.f));
	USizeBox* CodeSize = WidgetTree->ConstructWidget<USizeBox>();
	CodeSize->SetWidthOverride(170.f);
	CodeSize->SetHeightOverride(40.f);
	CodeBox = WidgetTree->ConstructWidget<UEditableTextBox>();
	FEditableTextBoxStyle Style = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
	Style.SetBackgroundImageNormal(T::MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.6f), 3.f, 1.f, FLinearColor(1.f, 1.f, 1.f, 0.25f)));
	Style.SetBackgroundImageHovered(T::MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.6f), 3.f, 1.f, T::Accent));
	Style.SetBackgroundImageFocused(T::MakePanelBrush(FLinearColor(0.f, 0.f, 0.f, 0.7f), 3.f, 1.5f, T::Accent));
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
	JoinButton = MakeButton(TEXT("JOIN  >"), 24);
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
	NextSearch = FPlatformTime::Seconds() + ServerUI::RefreshEvery;
	UpdateButtons();
	if (Found.Num() == 0) Rebuild();
	Menu->FindFromPanel();
}

void UServerListPanel::SetResults(const TArray<FOnlineSessionSearchResult>& Results)
{
	bSearching = false;
	bSearched = true;
	NextSearch = FPlatformTime::Seconds() + ServerUI::RefreshEvery;
	Found.Reset();
	TSet<FString> Seen;
	for (const FOnlineSessionSearchResult& Result : Results)
	{
		if (!Result.IsValid() || UMultiplayerSessionsSubsystem::GetMatchType(Result).IsEmpty()) continue;
		bool bTwice = false;
		Seen.Add(Result.GetSessionIdStr(), &bTwice);
		if (!bTwice) Found.Add(Result);
	}
	Rebuild();
}

void UServerListPanel::Rebuild()
{
	using SS = UMultiplayerSessionsSubsystem;
	if (!List) return;
	Shown.Reset();
	for (int32 i = 0; i < Found.Num(); ++i)
	{
		if (Filter < 0 || SS::GetMatchType(Found[i]) == UMultiplayerPanel::GetModeType(Filter)) Shown.Add(i);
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
		EmptyText->SetText(FText::FromString(bLooking ? TEXT("LOOKING FOR MATCHES...") : Found.Num() > 0 ? TEXT("NO MATCH IN THIS MODE") : TEXT("NO MATCHES RIGHT NOW")));
		EmptyHint->SetText(FText::FromString(bLooking ? TEXT(" ") : Found.Num() > 0 ? TEXT("Pick ALL to see the others") : TEXT("Create one. Bots can fill it until players join")));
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
		HeadTexts[i]->SetColorAndOpacity(FSlateColor(bOn ? FShooterUITheme::Accent : FShooterUITheme::TextMuted));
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
	FShooterUITheme::StyleButton(JoinButton, bCanJoin);
	QuickButton->SetIsEnabled(!bBusyNow && Shown.Num() > 0);
	RefreshButton->SetIsEnabled(!bBusyNow && !bSearching);
	CreateButton->SetIsEnabled(!bBusyNow);
	FShooterUITheme::StyleButton(CreateButton, !bBusyNow && bSearched && Found.Num() == 0);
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
	const bool bTyping = CodeRow && CodeRow->GetVisibility() == ESlateVisibility::Visible;
	const bool bCreating = Menu.IsValid() && Menu->IsCreatePageOpen();
	if (!bBusyNow && !bSearching && !bTyping && !bCreating && FPlatformTime::Seconds() > NextSearch) Search();
}

FReply UServerListPanel::NativeOnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (CodeRow && CodeRow->GetVisibility() == ESlateVisibility::Visible) OnCodeCancel();
		else if (!bBusyNow) OnBack();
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
	for (int32 i = 0; i < FilterButtons.Num(); ++i) FShooterUITheme::StyleButton(FilterButtons[i], i == Filter + 1);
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
	if (UMultiplayerSessionsSubsystem::GetPlayers(Result) >= UMultiplayerSessionsSubsystem::GetCapacity(Result)) SetBusy(false, TEXT("THAT MATCH IS FULL"));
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
	StatusText->SetText(FText::FromString(TEXT("ASK THE HOST FOR THE CODE")));
	CodeBox->SetKeyboardFocus();
}

void UServerListPanel::OnCodeJoin()
{
	const FString Code = CodeBox->GetText().ToString().TrimStartAndEnd().ToUpper();
	if (Code.IsEmpty() || bBusyNow) return;
	if (!UMultiplayerSessionsSubsystem::IsCodeRight(Pending, Code))
	{
		StatusText->SetText(FText::FromString(TEXT("WRONG CODE")));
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
		if (SS::IsPrivate(Result) || SS::GetPlayers(Result) >= SS::GetCapacity(Result)) continue;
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
