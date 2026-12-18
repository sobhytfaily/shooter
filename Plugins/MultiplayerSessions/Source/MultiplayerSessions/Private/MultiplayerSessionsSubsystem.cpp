// Fill out your copyright notice in the Description page of Project Settings.


#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSubsystem.h"
#include "OnlineSessionSettings.h"
#include "Online/OnlineSessionNames.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "UObject/UObjectGlobals.h"
#include "Engine/Engine.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "Containers/Ticker.h"

#if MPSESSIONS_WITH_STEAM
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#endif

UMultiplayerSessionsSubsystem::UMultiplayerSessionsSubsystem():
	CreateSessionCompleteDelegate(FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnCreateSessionComplete)),
	FindSessionsCompleteDelegate(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::OnFindSessionsComplete)),
	JoinSessionCompleteDelegate(FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnJoinSessionComplete)),
	DestroySessionCompleteDelegate(FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::OnDestroySessionComplete)),
	StartSessionCompleteDelegate(FOnStartSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnStartSessionComplete))
{
	IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get();
	if (Subsystem)
	{
		SessionInterface = Subsystem->GetSessionInterface();
	}
}

void UMultiplayerSessionsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (!SessionInterface.IsValid())
	{
		IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get();
		if (Subsystem)
		{
			SessionInterface = Subsystem->GetSessionInterface();
		}
	}

	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMap);
	SnapshotTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickMatchSnapshot), 2.f);
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::HandleNetworkFailure);
	}
}

bool UMultiplayerSessionsSubsystem::TickMatchSnapshot(float DeltaTime)
{
	UGameInstance* GI = GetGameInstance();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (World == nullptr || World->GetNetMode() != NM_Client || !SessionInterface.IsValid()) return true;
	const FNamedOnlineSession* Session = SessionInterface->GetNamedSession(NAME_GameSession);
	AGameStateBase* GameState = World->GetGameState();
	if (Session == nullptr || GameState == nullptr || !Session->OwningUserId.IsValid()) return true;

	const FString HostId = Session->OwningUserId->ToString();
	FString Type;
	if (Session->SessionSettings.Get(FName("MatchType"), Type) && !Type.IsEmpty()) SnapshotMatchType = Type;
	if (Session->SessionSettings.NumPublicConnections > 0) SnapshotNumConnections = Session->SessionSettings.NumPublicConnections;

	FUniqueNetIdRepl LocalId;
	if (GetLocalPlayerNetId(LocalId) && LocalId.IsValid()) LocalIdString = LocalId->ToString();

	SnapshotSuccessors.Reset();
	SnapshotNames.Reset();
	for (APlayerState* PS : GameState->PlayerArray)
	{
		if (PS == nullptr || PS->IsABot() || !PS->GetUniqueId().IsValid()) continue;
		const FString Id = PS->GetUniqueId()->ToString();
		if (Id == HostId) continue;
		SnapshotSuccessors.AddUnique(Id);
		SnapshotNames.Add(Id, PS->GetPlayerName());
	}
	SnapshotSuccessors.Sort();
	LastSnapshotTime = FPlatformTime::Seconds();
	return true;
}

void UMultiplayerSessionsSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	// Only a client losing its connection to the host mid-match
	if (World == nullptr || World->GetNetMode() != NM_Client) return;
	if (FailureType != ENetworkFailure::ConnectionLost && FailureType != ENetworkFailure::ConnectionTimeout && FailureType != ENetworkFailure::FailureReceived) return;
	UE_LOG(LogTemp, Warning, TEXT("[HostMigration] Network failure %d: %s"), (int32)FailureType, *ErrorString);
	BeginHostMigration();
}

void UMultiplayerSessionsSubsystem::BeginHostMigration()
{
	if (bMigrationPending) return;
	// Need a fresh snapshot and at least one other player besides us
	if (FPlatformTime::Seconds() - LastSnapshotTime > 15.0 || SnapshotSuccessors.Num() < 2 || LocalIdString.IsEmpty() || !SnapshotSuccessors.Contains(LocalIdString))
	{
		UE_LOG(LogTemp, Warning, TEXT("[HostMigration] Not migrating (players=%d)"), SnapshotSuccessors.Num());
		return;
	}
	bMigrationPending = true;
	NewHostId = SnapshotSuccessors[0];
	NewHostName = SnapshotNames.FindRef(NewHostId);
	UE_LOG(LogTemp, Warning, TEXT("[HostMigration] New host %s (%s), mode %s, %d players. Local is host: %d"),
		*NewHostName, *NewHostId, *SnapshotMatchType, SnapshotNumConnections, IsLocalPlayerNewHost() ? 1 : 0);
}

void UMultiplayerSessionsSubsystem::ClearMigration()
{
	bMigrationPending = false;
	NewHostId.Reset();
	NewHostName.Reset();
	LastSnapshotTime = -1000.0;
}

void UMultiplayerSessionsSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	PostLoadMapHandle.Reset();
	FTSTicker::GetCoreTicker().RemoveTicker(SnapshotTickerHandle);
	if (GEngine) GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);

	Super::Deinitialize();
}

bool UMultiplayerSessionsSubsystem::GetLocalPlayerNetId(FUniqueNetIdRepl& OutNetId) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	const ULocalPlayer* LocalPlayer = World->GetFirstLocalPlayerFromController();
	if (LocalPlayer == nullptr)
	{
		return false;
	}
	OutNetId = LocalPlayer->GetPreferredUniqueNetId();
	return OutNetId.IsValid();
}

void UMultiplayerSessionsSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	// We are back in a standalone world (main menu) but a session is still registered: the host left or the
	// connection dropped. Destroy it so Host/Join work again without restarting the game.
	if (LoadedWorld == nullptr || !LoadedWorld->IsGameWorld() || LoadedWorld->GetNetMode() != NM_Standalone)
	{
		return;
	}
	if (!SessionInterface.IsValid() || bCreateSessionOnDestroy || bJoinSessionOnDestroy)
	{
		return;
	}
	const FNamedOnlineSession* Existing = SessionInterface->GetNamedSession(NAME_GameSession);
	if (Existing != nullptr && Existing->SessionState != EOnlineSessionState::Destroying)
	{
		DestroySession();
	}
}

void UMultiplayerSessionsSubsystem::StopAdvertisingSession()
{
	if (!SessionInterface.IsValid())
	{
		return;
	}
	FNamedOnlineSession* Existing = SessionInterface->GetNamedSession(NAME_GameSession);
	if (Existing != nullptr && Existing->bHosting && Existing->SessionSettings.bShouldAdvertise)
	{
		Existing->SessionSettings.bShouldAdvertise = false;
		SessionInterface->UpdateSession(NAME_GameSession, Existing->SessionSettings, true);
	}
}

void UMultiplayerSessionsSubsystem::CreateSession(int32 NumPublicConnections, FString MatchType)
{
	DesiredNumPublicConnections = NumPublicConnections;
	DesiredMatchType = MatchType;
	if (!SessionInterface.IsValid())
	{
		MultiplayerOnCreateSessionComplete.Broadcast(false);
		return;
	}

	auto ExistingSession = SessionInterface->GetNamedSession(NAME_GameSession);
	if (ExistingSession != nullptr)
	{
		bCreateSessionOnDestroy = true;
		bJoinSessionOnDestroy = false; // latest request wins
		LastNumPublicConnections = NumPublicConnections;
		LastMatchType = MatchType;

		DestroySession();
		return;
	}

	FUniqueNetIdRepl LocalNetId;
	if (!GetLocalPlayerNetId(LocalNetId))
	{
		MultiplayerOnCreateSessionComplete.Broadcast(false);
		return;
	}

	// Store the delegate in a FDelegateHandle so we can later remove it from the delegate list
	CreateSessionCompleteDelegateHandle = SessionInterface->AddOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegate);

	LastSessionSettings = MakeShareable(new FOnlineSessionSettings());
	LastSessionSettings->bIsLANMatch = IOnlineSubsystem::Get()->GetSubsystemName() == "NULL" ? true : false;
	LastSessionSettings->NumPublicConnections = NumPublicConnections;
	LastSessionSettings->bAllowJoinInProgress = true;
	LastSessionSettings->bAllowJoinViaPresence = true;
	LastSessionSettings->bShouldAdvertise = true;
	LastSessionSettings->bUsesPresence = true;
	LastSessionSettings->Set(FName("MatchType"), MatchType, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->bUseLobbiesIfAvailable = true;

	if (!SessionInterface->CreateSession(*LocalNetId, NAME_GameSession, *LastSessionSettings))
	{
		SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);

		// Broadcast our own custom delegate
		MultiplayerOnCreateSessionComplete.Broadcast(false);
	}
}

void UMultiplayerSessionsSubsystem::FindSessions(int32 MaxSearchResults)
{
	const FString SubsystemName = IOnlineSubsystem::Get() ? IOnlineSubsystem::Get()->GetSubsystemName().ToString() : TEXT("NONE");
	UE_LOG(LogTemp, Warning, TEXT("[MPSessions] FindSessions called. Subsystem=%s MaxResults=%d"), *SubsystemName, MaxSearchResults);

	if (!SessionInterface.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[MPSessions] FindSessions ABORTED: SessionInterface invalid"));
		MultiplayerOnFindSessionsComplete.Broadcast(TArray<FOnlineSessionSearchResult>(), false);
		return;
	}

	FUniqueNetIdRepl LocalNetId;
	if (!GetLocalPlayerNetId(LocalNetId))
	{
		UE_LOG(LogTemp, Error, TEXT("[MPSessions] FindSessions ABORTED: no world / local player / net id yet"));
		MultiplayerOnFindSessionsComplete.Broadcast(TArray<FOnlineSessionSearchResult>(), false);
		return;
	}

	FindSessionsCompleteDelegateHandle =SessionInterface->AddOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegate);

	LastSessionSearch = MakeShareable(new FOnlineSessionSearch());
	LastSessionSearch->MaxSearchResults = MaxSearchResults;
	LastSessionSearch->bIsLanQuery = IOnlineSubsystem::Get()->GetSubsystemName() == "NULL" ? true : false;
	// UE 5.7 removed SEARCH_PRESENCE. The Steam OSS now decides lobby-vs-server search by the
	// SEARCH_LOBBIES ("LOBBYSEARCH") key (see OnlineSessionInterfaceSteam.cpp line ~778). Without
	// it the search looks for game servers, never finds the host's lobby, and returns 0 results.
	LastSessionSearch->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);

#if MPSESSIONS_WITH_STEAM
	// Worldwide search so players in any region can always find each other. Steam returns the
	// results roughly ordered by geographic proximity, and the menu then prefers the closest
	// (lowest-ping) matching lobby - giving worldwide reach but a nearby-first preference.
	if (!LastSessionSearch->bIsLanQuery && SteamMatchmaking() != nullptr)
	{
		SteamMatchmaking()->AddRequestLobbyListDistanceFilter(k_ELobbyDistanceFilterWorldwide);
		UE_LOG(LogTemp, Warning, TEXT("[MPSessions] Applied WORLDWIDE lobby distance filter (nearby-first selection in menu)"));
	}
#endif

	const bool bStarted = SessionInterface->FindSessions(*LocalNetId, LastSessionSearch.ToSharedRef());
	UE_LOG(LogTemp, Warning, TEXT("[MPSessions] FindSessions started=%s bIsLanQuery=%d"), bStarted ? TEXT("true") : TEXT("false"), LastSessionSearch->bIsLanQuery);

	if (!bStarted)
	{
		UE_LOG(LogTemp, Error, TEXT("[MPSessions] FindSessions call returned FALSE (search did not start)"));
		SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);

		MultiplayerOnFindSessionsComplete.Broadcast(TArray<FOnlineSessionSearchResult>(), false);
	}
}

void UMultiplayerSessionsSubsystem::JoinSession(const FOnlineSessionSearchResult& SessionResult)
{
	if (!SessionInterface.IsValid())
	{
		MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
		return;
	}

	if (SessionInterface->GetNamedSession(NAME_GameSession) != nullptr)
	{
		// A stale session (e.g. from a previous match) would make JoinSession fail with AlreadyInSession:
		// destroy it first and join from OnDestroySessionComplete.
		bJoinSessionOnDestroy = true;
		bCreateSessionOnDestroy = false; // latest request wins
		LastJoinSessionResult = SessionResult;
		DestroySession();
		return;
	}

	FUniqueNetIdRepl LocalNetId;
	if (!GetLocalPlayerNetId(LocalNetId))
	{
		MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
		return;
	}

	JoinSessionCompleteDelegateHandle = SessionInterface->AddOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegate);

	if (!SessionInterface->JoinSession(*LocalNetId, NAME_GameSession, SessionResult))
	{
		SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);

		MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
	}
}

void UMultiplayerSessionsSubsystem::DestroySession()
{
	if (!SessionInterface.IsValid())
	{
		MultiplayerOnDestroySessionComplete.Broadcast(false);
		return;
	}

	DestroySessionCompleteDelegateHandle = SessionInterface->AddOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegate);

	if (!SessionInterface->DestroySession(NAME_GameSession))
	{
		SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
		if (bCreateSessionOnDestroy)
		{
			// The create waiting on this destroy can't happen: report it so the menu re-enables Host.
			bCreateSessionOnDestroy = false;
			MultiplayerOnCreateSessionComplete.Broadcast(false);
		}
		if (bJoinSessionOnDestroy)
		{
			bJoinSessionOnDestroy = false;
			MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
		}
		MultiplayerOnDestroySessionComplete.Broadcast(false);
	}
}

void UMultiplayerSessionsSubsystem::StartSession()
{
}

void UMultiplayerSessionsSubsystem::OnCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (SessionInterface)
	{
		SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
	}

	MultiplayerOnCreateSessionComplete.Broadcast(bWasSuccessful);
}

void UMultiplayerSessionsSubsystem::OnFindSessionsComplete(bool bWasSuccessful)
{
	if (SessionInterface)
	{
		SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
	}

	const int32 NumResults = LastSessionSearch.IsValid() ? LastSessionSearch->SearchResults.Num() : -1;
	UE_LOG(LogTemp, Warning, TEXT("[MPSessions] OnFindSessionsComplete bWasSuccessful=%d NumResults=%d"), bWasSuccessful, NumResults);

	if (LastSessionSearch.IsValid())
	{
		for (int32 i = 0; i < LastSessionSearch->SearchResults.Num(); ++i)
		{
			const FOnlineSessionSearchResult& Result = LastSessionSearch->SearchResults[i];
			FString FoundMatchType;
			Result.Session.SessionSettings.Get(FName("MatchType"), FoundMatchType);
			UE_LOG(LogTemp, Warning, TEXT("[MPSessions]   Result[%d] Owner=%s MatchType=%s Ping=%d"),
				i, *Result.Session.OwningUserName, *FoundMatchType, Result.PingInMs);
		}
	}

	if (!LastSessionSearch.IsValid() || LastSessionSearch->SearchResults.Num() <= 0)
	{
		MultiplayerOnFindSessionsComplete.Broadcast(TArray<FOnlineSessionSearchResult>(), false);
		return;
	}

	MultiplayerOnFindSessionsComplete.Broadcast(LastSessionSearch->SearchResults, bWasSuccessful);
}

void UMultiplayerSessionsSubsystem::OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	UE_LOG(LogTemp, Warning, TEXT("[MPSessions] OnJoinSessionComplete Result=%d (0=Success,1=AlreadyInSession,2=NotFound,3=Full,4=CouldNotRetrieveAddress,5=AlreadyInProgress,6=UnknownError)"), (int32)Result);

	if (SessionInterface)
	{
		SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
	}

	MultiplayerOnJoinSessionComplete.Broadcast(Result);
}

void UMultiplayerSessionsSubsystem::OnDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (SessionInterface)
	{
		SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
	}
	if (bCreateSessionOnDestroy)
	{
		bCreateSessionOnDestroy = false;
		if (bWasSuccessful)
		{
			CreateSession(LastNumPublicConnections, LastMatchType);
		}
		else
		{
			MultiplayerOnCreateSessionComplete.Broadcast(false); // menu shows "Failed to create session!" and re-enables Host
		}
	}
	if (bJoinSessionOnDestroy)
	{
		bJoinSessionOnDestroy = false;
		if (bWasSuccessful)
		{
			JoinSession(LastJoinSessionResult);
		}
		else
		{
			MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
		}
	}
	MultiplayerOnDestroySessionComplete.Broadcast(bWasSuccessful);
}

void UMultiplayerSessionsSubsystem::OnStartSessionComplete(FName SessionName, bool bWasSuccessful)
{
}
