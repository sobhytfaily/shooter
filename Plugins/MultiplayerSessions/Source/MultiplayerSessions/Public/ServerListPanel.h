// The server list behind the main menu's MULTIPLAYER button: every open match with its mode, players and ping. A match
// can be picked and joined (a private one asks for its code), QUICK JOIN takes the best one, CREATE opens the hosting
// page. Built entirely in code, in the look of the other menu panels.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Fonts/SlateFontInfo.h"
#include "OnlineSessionSettings.h"
#include "ServerListPanel.generated.h"

class UMenu;
class UButton;
class UEditableTextBox;
class UHorizontalBox;
class UScrollBox;
class UTextBlock;
class UVerticalBox;

UENUM()
enum class EServerSort : uint8 { Name, Mode, Players, Ping };

// One line of the list
UCLASS()
class MULTIPLAYERSESSIONS_API UServerRow : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(class UServerListPanel* InPanel, int32 InIndex, const FOnlineSessionSearchResult& Result, bool bStripe);
	void SetSelected(bool bSelected);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UPROPERTY() TObjectPtr<UButton> Button;
	TWeakObjectPtr<class UServerListPanel> Panel;
	int32 Index = 0;
	bool bStriped = false;
	bool bChosen = false;
	FString Name, Mode, Players;
	int32 Ping = -1;
	int32 Version = 0;   // the host has an older (-1) or a newer game (1)
	bool bPrivate = false, bBots = false, bFull = false;

	void Restyle();
	UFUNCTION() void OnClicked();
};

UCLASS()
class MULTIPLAYERSESSIONS_API UServerListPanel : public UUserWidget
{
	GENERATED_BODY()

public:
	static constexpr float NameW = 440.f;
	static constexpr float ModeW = 250.f;
	static constexpr float PlayersW = 130.f;
	static constexpr float PingW = 130.f;
	static constexpr float RowH = 46.f;

	void Init(UMenu* InMenu, const FSlateFontInfo& InFont);
	void Open(APlayerController* PC);
	void Focus(APlayerController* PC);
	// Called by the menu
	void SetResults(const TArray<FOnlineSessionSearchResult>& Results, bool bAnswered);
	void SetBusy(bool bBusy, const FString& Status);
	// A picked match or a friend's: joins it, or asks for its code first
	void JoinThis(const FOnlineSessionSearchResult& Result);
	void RowClicked(int32 Index);

	UTextBlock* MakeText(UUserWidget* Owner, const FString& Text, int32 Size, const FLinearColor& Color, bool bPlain = false) const;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& Event) override;

private:
	void BuildTree();
	void Search();
	void Rebuild();          // filters and sorts Found into the rows
	void UpdateButtons();
	void SortBy(EServerSort Column);
	void SetFilter(int32 InFilter);
	void AskForCode(bool bAsk);
	UButton* MakeButton(const FString& Label, int32 Size);
	const FOnlineSessionSearchResult* GetSelected() const;
	void Join(const FOnlineSessionSearchResult& Result, const FString& Code);

	TWeakObjectPtr<UMenu> Menu;
	FSlateFontInfo BaseFont;
	bool bHasBaseFont = false;

	TArray<FOnlineSessionSearchResult> Found;
	TArray<int32> Shown;      // rows, as indices into Found
	FString SelectedId;       // of the chosen match, so it stays chosen through a refresh
	FOnlineSessionSearchResult Pending;   // waits for its code
	int32 Filter = -1;        // index into the modes, -1 = all
	EServerSort Sort = EServerSort::Ping;
	bool bDescending = false;
	bool bBusyNow = false;
	bool bSearching = false;
	bool bSearched = false;
	bool bNoAnswer = false;   // the last search got nothing from Steam: what was found before stays
	double SearchSince = 0.0;
	double LastClick = 0.0;
	int32 LastClicked = -1;
	double NextSearch = 0.0;

	UPROPERTY() TArray<TObjectPtr<UServerRow>> Rows;
	UPROPERTY() TObjectPtr<UScrollBox> List;
	UPROPERTY() TObjectPtr<UTextBlock> EmptyText;
	UPROPERTY() TObjectPtr<UTextBlock> EmptyHint;
	UPROPERTY() TObjectPtr<UVerticalBox> EmptyBox;
	UPROPERTY() TObjectPtr<UTextBlock> StatusText;
	UPROPERTY() TObjectPtr<UTextBlock> CountText;
	UPROPERTY() TArray<TObjectPtr<UButton>> FilterButtons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> HeadTexts;
	UPROPERTY() TObjectPtr<UButton> BackButton;
	UPROPERTY() TObjectPtr<UButton> RefreshButton;
	UPROPERTY() TObjectPtr<UButton> QuickButton;
	UPROPERTY() TObjectPtr<UButton> CreateButton;
	UPROPERTY() TObjectPtr<UButton> JoinButton;
	UPROPERTY() TObjectPtr<UHorizontalBox> CodeRow;
	UPROPERTY() TObjectPtr<UEditableTextBox> CodeBox;
	UPROPERTY() TObjectPtr<UButton> CodeJoin;
	UPROPERTY() TObjectPtr<UButton> CodeCancel;

	UFUNCTION() void OnBack();
	UFUNCTION() void OnRefresh();
	UFUNCTION() void OnQuick();
	UFUNCTION() void OnCreate();
	UFUNCTION() void OnJoin();
	UFUNCTION() void OnCodeJoin();
	UFUNCTION() void OnCodeCancel();
	UFUNCTION() void OnCodeCommitted(const FText& Text, ETextCommit::Type Commit);
	UFUNCTION() void OnFilterAll() { SetFilter(-1); }
	UFUNCTION() void OnFilter0() { SetFilter(0); }
	UFUNCTION() void OnFilter1() { SetFilter(1); }
	UFUNCTION() void OnFilter2() { SetFilter(2); }
	UFUNCTION() void OnFilter3() { SetFilter(3); }
	UFUNCTION() void OnSortName() { SortBy(EServerSort::Name); }
	UFUNCTION() void OnSortMode() { SortBy(EServerSort::Mode); }
	UFUNCTION() void OnSortPlayers() { SortBy(EServerSort::Players); }
	UFUNCTION() void OnSortPing() { SortBy(EServerSort::Ping); }
};
