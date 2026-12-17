// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Menu.generated.h"

class UMenu;
// Fired when "Play vs Bots" is clicked. The game module (UBotMatchSubsystem) binds it to open its settings panel,
// because this plugin can't depend on the game module.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnMenuPlayVsBots, UMenu*);
// Fired when "Settings" is clicked; the game module opens its settings screen.
DECLARE_MULTICAST_DELEGATE_OneParam(FOnMenuSettings, UMenu*);

/**
 * 
 */
UCLASS()
class MULTIPLAYERSESSIONS_API UMenu : public UUserWidget
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable)
	void MenuSetup(int32 NumberOfPublicConnections = 4, FString TypeOfMatch = FString(TEXT("FreeForAll")), FString LobbyPath = FString(TEXT("/Game/Maps/Lobby")));

	static FOnMenuPlayVsBots OnPlayVsBotsRequested;
	static FOnMenuSettings OnSettingsRequested;

	// Font of the Host button's label, so panels opened from the menu can match its look
	FSlateFontInfo GetMenuFont() const;
	
protected:

	virtual bool Initialize() override;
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

	// "Play vs Bots" (T-0020). The plugin can't see the game module, so the click is handed to the widget Blueprint,
	// which opens the bot-match settings panel bound to UBotMatchSubsystem. No online session is involved.
	UFUNCTION(BlueprintImplementableEvent, Category = "Menu")
	void OnPlayVsBotsClicked();

private:

	UPROPERTY(meta = (BindWidget))
	class UButton* HostButton;

	UPROPERTY(meta = (BindWidget))
	UButton* JoinButton;

	// Optional so the existing menu Blueprint still compiles before the button is added
	UPROPERTY(meta = (BindWidgetOptional))
	UButton* PlayVsBotsButton;

	UFUNCTION()
	void HostButtonClicked();

	UFUNCTION()
	void JoinButtonClicked();

	UFUNCTION()
	void PlayVsBotsButtonClicked();

	// Built in code under Host/Join
	UPROPERTY()
	UButton* SettingsButton = nullptr;

	UFUNCTION()
	void SettingsButtonClicked();

	void MenuTearDown();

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
