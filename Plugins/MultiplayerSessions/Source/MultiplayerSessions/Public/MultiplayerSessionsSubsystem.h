// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "GameFramework/OnlineReplStructs.h"

#include "MultiplayerSessionsSubsystem.generated.h"

//
// Delcaring our own custom delegates for the Menu class to bind callbacks to
//
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerOnCreateSessionComplete, bool, bWasSuccessful);
DECLARE_MULTICAST_DELEGATE_TwoParams(FMultiplayerOnFindSessionsComplete, const TArray<FOnlineSessionSearchResult>& SessionResults, bool bWasSuccessful);
DECLARE_MULTICAST_DELEGATE_OneParam(FMultiplayerOnJoinSessionComplete, EOnJoinSessionCompleteResult::Type Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerOnDestroySessionComplete, bool, bWasSuccessful);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMultiplayerOnStartSessionComplete, bool, bWasSuccessful);

/**
 * 
 */
UCLASS()
class MULTIPLAYERSESSIONS_API UMultiplayerSessionsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	UMultiplayerSessionsSubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	//
	// To handle session functionality. The Menu class will call these
	//
	void CreateSession(int32 NumPublicConnections, FString MatchType);
	void FindSessions(int32 MaxSearchResults);
	void JoinSession(const FOnlineSessionSearchResult& SessionResult);
	void DestroySession();
	void StartSession();

	// Host only: stop advertising the lobby so the in-progress match no longer shows up in Find (BUG-078).
	// Call from the lobby game mode right before it travels to the match map.
	void StopAdvertisingSession();

	//
	// Our own custom delegates for the Menu class to bind callbacks to
	//
	FMultiplayerOnCreateSessionComplete MultiplayerOnCreateSessionComplete;
	FMultiplayerOnFindSessionsComplete MultiplayerOnFindSessionsComplete;
	FMultiplayerOnJoinSessionComplete MultiplayerOnJoinSessionComplete;
	FMultiplayerOnDestroySessionComplete MultiplayerOnDestroySessionComplete;
	FMultiplayerOnStartSessionComplete MultiplayerOnStartSessionComplete;

	int32 DesiredNumPublicConnections{};
	FString DesiredMatchType{};

	// ---------------- Host migration
	// While a client is in a match, the subsystem keeps a snapshot of the session (mode, size) and of the other
	// players. If the host leaves, the first remaining player (same sorted order on every client) hosts a new
	// lobby and everyone else finds that player's lobby and joins it.
	void BeginHostMigration();          // host left on purpose (called by the game when it is sent back to the menu)
	bool IsMigrationPending() const { return bMigrationPending; }
	bool IsLocalPlayerNewHost() const { return bMigrationPending && !LocalIdString.IsEmpty() && LocalIdString == NewHostId; }
	const FString& GetMigrationHostId() const { return NewHostId; }
	const FString& GetMigrationHostName() const { return NewHostName; }
	const FString& GetMigrationMatchType() const { return SnapshotMatchType; }
	int32 GetMigrationNumConnections() const { return SnapshotNumConnections; }
	void ClearMigration();
protected:

	//
	// Internal callbacks for the delegates we'll add to the Online Session Interface delegate list.
	// Thise don't need to be called outside this class.
	//
	void OnCreateSessionComplete(FName SessionName, bool bWasSuccessful);
	void OnFindSessionsComplete(bool bWasSuccessful);
	void OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
	void OnDestroySessionComplete(FName SessionName, bool bWasSuccessful);
	void OnStartSessionComplete(FName SessionName, bool bWasSuccessful);

private:
	IOnlineSessionPtr SessionInterface;
	TSharedPtr<FOnlineSessionSettings> LastSessionSettings;
	TSharedPtr<FOnlineSessionSearch> LastSessionSearch;

	//
	// To add to the Online Session Interface delegate list.
	// We'll bind our MultiplayerSessionsSubsystem internal callbacks to these.
	//
	FOnCreateSessionCompleteDelegate CreateSessionCompleteDelegate;
	FDelegateHandle CreateSessionCompleteDelegateHandle;
	FOnFindSessionsCompleteDelegate FindSessionsCompleteDelegate;
	FDelegateHandle FindSessionsCompleteDelegateHandle;
	FOnJoinSessionCompleteDelegate JoinSessionCompleteDelegate;
	FDelegateHandle JoinSessionCompleteDelegateHandle;
	FOnDestroySessionCompleteDelegate DestroySessionCompleteDelegate;
	FDelegateHandle DestroySessionCompleteDelegateHandle;
	FOnStartSessionCompleteDelegate StartSessionCompleteDelegate;
	FDelegateHandle StartSessionCompleteDelegateHandle;

	bool bCreateSessionOnDestroy{ false };
	int32 LastNumPublicConnections;
	FString LastMatchType;

	// Join waiting on a destroy of the stale session (BUG-069)
	bool bJoinSessionOnDestroy{ false };
	FOnlineSessionSearchResult LastJoinSessionResult;

	// Returning to a standalone world (main menu) while a session still exists -> destroy it (BUG-069)
	void HandlePostLoadMap(UWorld* LoadedWorld);
	FDelegateHandle PostLoadMapHandle;

	// Resolves the first local player's net id; false (and no side effects) if the world/player/id isn't ready (BUG-070)
	bool GetLocalPlayerNetId(FUniqueNetIdRepl& OutNetId) const;

	// Host migration state
	bool TickMatchSnapshot(float DeltaTime);
	void HandleNetworkFailure(UWorld* World, class UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	FTSTicker::FDelegateHandle SnapshotTickerHandle;
	FDelegateHandle NetworkFailureHandle;
	double LastSnapshotTime = -1000.0;
	FString SnapshotMatchType;
	int32 SnapshotNumConnections = 4;
	TArray<FString> SnapshotSuccessors;     // remaining players' ids (host excluded), sorted
	TMap<FString, FString> SnapshotNames;   // id -> display name
	FString LocalIdString;
	bool bMigrationPending = false;
	FString NewHostId;
	FString NewHostName;


};
