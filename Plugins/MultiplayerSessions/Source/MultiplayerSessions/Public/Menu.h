// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Menu.generated.h"

class UMenu;

/** What the player sees of the main menu. The game module draws it (UMainMenuWidget), because this plugin can't depend on the game */
UCLASS(Abstract)
class MULTIPLAYERSESSIONS_API UMenuScreen : public UUserWidget
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<UMenu> Menu;
	virtual void OpenHostPage() {}
	virtual bool IsHostPageOpen() const { return false; }
	/** While a match is made or joined, and what went wrong with it */
	virtual void SetBusy(bool bBusy, const FString& Status) {}
};

/** The online part of the main menu: hosting, finding, joining, invites, moving to a new host */
UCLASS()
class MULTIPLAYERSESSIONS_API UMenu : public UUserWidget
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable)
	void MenuSetup(int32 NumberOfPublicConnections = 4, FString TypeOfMatch = FString(TEXT("FreeForAll")), FString LobbyPath = FString(TEXT("/Game/Maps/Lobby")));

	static TSubclassOf<UMenuScreen> ScreenClass;   // set by the game module

	// The letters of the menu, for the pages opened from it
	FSlateFontInfo GetMenuFont() const;

	void OpenServerList();
	bool IsListOpen() const;
	void FocusScreen();
	// Called by the server list and the hosting page. Code: empty for a public match
	void HostFromPanel(const FString& InMatchType, int32 InPlayers, const FString& Code);
	void FindFromPanel();
	void JoinFromPanel(const FOnlineSessionSearchResult& Result, const FString& Code);
	void OpenCreatePage();
	bool IsCreatePageOpen() const;
	void OnCreatePageClosed();
	void OnMultiplayerPanelClosed();
#if !UE_BUILD_SHIPPING
	void TestHostLeft() { OpenServerList(); PanelStatus(true, TEXT("HOST LEFT. REJOINING SOMEBODY...")); }
#endif
	
protected:

	virtual void NativeDestruct() override;
	//
	// Callbacks for the custom delegates on the MultiplayerSessionsSubsystem
	//
	UFUNCTION()
	void OnCreateSession(bool bWasSuccessful);
	void OnFindSessions(const TArray<FOnlineSessionSearchResult>& SessionResults, bool bWasSuccessful);
	void OnJoinSession(EOnJoinSessionCompleteResult::Type Result);
	UFUNCTION()
	void OnDestroySession(bool bWasSuccessful);
	UFUNCTION()
	void OnStartSession(bool bWasSuccessful);

private:

	// Still in the widget Blueprint, hidden: the screen has its own
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UButton> HostButton;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UButton> JoinButton;
	UPROPERTY()
	TObjectPtr<UMenuScreen> Screen;

	void MenuTearDown();

	// Server list behind the MULTIPLAYER button
	UPROPERTY()
	TObjectPtr<class UServerListPanel> ServerList;
	class APlayerController* GetPlayer() const;
	// A friend's match from Steam (Join Game, or an accepted invite)
	void TakeInvite();
	void PanelStatus(bool bBusy, const FString& Message);
	void PanelError(const FString& Message) { PanelStatus(false, Message); }

	// Host migration: host a new lobby, or keep searching for the new host's lobby
	void StartHostMigration();
	void MigrationFindTick();
	FTimerHandle MigrationTimer;
	int32 MigrationAttempts = 0;
	// The subsystem designed to handle all online session functionality
	class UMultiplayerSessionsSubsystem* MultiplayerSessionsSubsystem;

	UPROPERTY(BlueprintReadWrite, meta = (AllowPrivateAccess = "true "))

	int32 NumPublicConnections{4};
	
	UPROPERTY(BlueprintReadWrite, meta = (AllowPrivateAccess = "true "))
	FString MatchType{TEXT("FreeForAll")};
	FString PathToLobby{TEXT("")};
protected:
	virtual void NativeConstruct() override;
};
