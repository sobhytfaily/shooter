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

	// Bot mode isn't finished yet: show the Play vs Bots button disabled with a COMING SOON tag
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Menu")
	bool bBotsComingSoon = true;

	// Font of the Host button's label, so panels opened from the menu can match its look
	FSlateFontInfo GetMenuFont() const;

	// Called by the MULTIPLAYER panel
	void HostFromPanel(const FString& InMatchType, int32 InPlayers);
	void FindFromPanel(const FString& InMatchType);
	void OnMultiplayerPanelClosed();
	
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
	// The Blueprint's EXIT button (found by its label)
	UButton* FindExitButton() const;
	// SETTINGS and EXIT as a matching pair under the play stack
	void LayoutSecondaryButtons(const FVector2D& StackSize, float Gap);

	UFUNCTION()
	void SettingsButtonClicked();

	void MenuTearDown();

	// MULTIPLAYER panel (mode + player count) that replaced the Blueprint's checkboxes and text box
	UPROPERTY()
	TObjectPtr<class UMultiplayerPanel> MultiplayerPanel;
	void OpenMultiplayerPanel();
	void PanelError(const FString& Message);

	// Host migration: host a new lobby, or keep searching for the new host's lobby
	void StartHostMigration();
	void MigrationFindTick();
	FTimerHandle MigrationTimer;
	int32 MigrationAttempts = 0;
	// Hides the legacy mode checkboxes, their labels and the player-count text box from the Blueprint layout
	void HideLegacyMatchControls();
	// Same size / edge for PLAY VS BOTS and MULTIPLAYER
	void LayoutPlayButtons();
	// Play vs Bots shown greyed out with a COMING SOON tag until bot mode ships
	void ApplyBotsComingSoon();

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
