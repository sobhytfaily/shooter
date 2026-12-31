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
#include "Kismet/GameplayStatics.h"
#include "Misc/SecureHash.h"
#include "GeneralProjectSettings.h"
#include "Interfaces/OnlineIdentityInterface.h"

#if MPSESSIONS_WITH_STEAM
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#endif

// The packaged game looks for matches itself. The engine's search asks Steam once more for every match it was told about and wants exactly as
// many answers back: one that never comes, or one that is left over from the search before, and the whole list was empty, often until the game
// was started again. It also only asks for matches nearby. In the editor (modules on their own) this function of the engine cannot be reached.
#define MPSESSIONS_OWN_SEARCH (MPSESSIONS_WITH_STEAM && IS_MONOLITHIC)
#if MPSESSIONS_OWN_SEARCH
#include "OnlineSubsystemSteam.h"
class FUniqueNetIdSteam;
bool FillSessionFromLobbyData(FOnlineSubsystemSteam* SteamSubsystem, const FUniqueNetIdSteam& LobbyId, class FOnlineSession& Session, FOnlineSessionSearchResult* SearchData);
#endif

namespace MPKeys
{
	static const FName Type(TEXT("MatchType"));
	static const FName Private(TEXT("UAPRIVATE"));
	static const FName CodeCheck(TEXT("UACODE"));
	static const FName Players(TEXT("UAPLAYERS"));
	static const FName Bots(TEXT("UABOTS"));
	static const FName Version(TEXT("UAVERSION"));
	constexpr double AnswerWithin = 8.0;   // one question to Steam
	constexpr int32 MostTries = 2;

	int32 Number(const FOnlineSessionSettings& Settings, FName Key, int32 Default)
	{
		int32 Value = Default;
		Settings.Get(Key, Value);
		return Value;
	}
	// Lets a wrong code be refused in the menu; the host checks the real one when the player connects
	FString Check(const FString& Code) { return FMD5::HashAnsiString(*(Code.ToUpper() + TEXT("/UrbanAssault"))).Left(10); }
}

FString UMultiplayerSessionsSubsystem::MakeCode()
{
	// No 0/O, 1/I: these get read out loud
	static const FString Letters = TEXT("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
	FString Code;
	for (int32 i = 0; i < 5; ++i) Code.AppendChar(Letters[FMath::RandRange(0, Letters.Len() - 1)]);
	return Code;
}

FString UMultiplayerSessionsSubsystem::GetMatchType(const FOnlineSessionSearchResult& Result)
{
	FString Type;
	Result.Session.SessionSettings.Get(MPKeys::Type, Type);
	return Type;
}

bool UMultiplayerSessionsSubsystem::IsPrivate(const FOnlineSessionSearchResult& Result) { return MPKeys::Number(Result.Session.SessionSettings, MPKeys::Private, 0) != 0; }
bool UMultiplayerSessionsSubsystem::HasBots(const FOnlineSessionSearchResult& Result) { return MPKeys::Number(Result.Session.SessionSettings, MPKeys::Bots, 0) > 0; }
int32 UMultiplayerSessionsSubsystem::GetCapacity(const FOnlineSessionSearchResult& Result) { return FMath::Max(Result.Session.SessionSettings.NumPublicConnections, 1); }

bool UMultiplayerSessionsSubsystem::SteamMissing()
{
#if MPSESSIONS_OWN_SEARCH
	const IOnlineSubsystem* Online = IOnlineSubsystem::Get();
	return (!Online || Online->GetSubsystemName() != STEAM_SUBSYSTEM) && !FParse::Param(FCommandLine::Get(), TEXT("nosteam"));
#else
	return false;
#endif
}

int32 UMultiplayerSessionsSubsystem::CompareVersion(const FOnlineSessionSearchResult& Result)
{
	FString Theirs;
	Result.Session.SessionSettings.Get(MPKeys::Version, Theirs);
	TArray<FString> A, B;
	Theirs.ParseIntoArray(A, TEXT("."));
	GetDefault<UGeneralProjectSettings>()->ProjectVersion.ParseIntoArray(B, TEXT("."));
	for (int32 i = 0; i < FMath::Max(A.Num(), B.Num()); ++i)
	{
		const int32 One = A.IsValidIndex(i) ? FCString::Atoi(*A[i]) : 0, Other = B.IsValidIndex(i) ? FCString::Atoi(*B[i]) : 0;
		if (One != Other) return One < Other ? -1 : 1;
	}
	return 0;
}

int32 UMultiplayerSessionsSubsystem::GetPlayers(const FOnlineSessionSearchResult& Result)
{
	const int32 Open = GetCapacity(Result) - Result.Session.NumOpenPublicConnections;
	return FMath::Clamp(MPKeys::Number(Result.Session.SessionSettings, MPKeys::Players, Open), 1, GetCapacity(Result));
}

bool UMultiplayerSessionsSubsystem::IsCodeRight(const FOnlineSessionSearchResult& Result, const FString& Code)
{
	FString Want;
	return !IsPrivate(Result) || !Result.Session.SessionSettings.Get(MPKeys::CodeCheck, Want) || Want == MPKeys::Check(Code);
}

FString UMultiplayerSessionsSubsystem::GetHostedCode() const
{
	const FNamedOnlineSession* Session = SessionInterface.IsValid() ? SessionInterface->GetNamedSession(NAME_GameSession) : nullptr;
	return Session && Session->bHosting && MPKeys::Number(Session->SessionSettings, MPKeys::Private, 0) != 0 ? DesiredCode : FString();
}

bool UMultiplayerSessionsSubsystem::IsWelcome(const FString& Options) const
{
	const FString Code = GetHostedCode();
	return Code.IsEmpty() || UGameplayStatics::ParseOption(Options, TEXT("code")).Equals(Code, ESearchCase::IgnoreCase);
}

void UMultiplayerSessionsSubsystem::TickHosting()
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const AGameStateBase* GameState = World && World->GetNetMode() == NM_ListenServer ? World->GetGameState() : nullptr;
	FNamedOnlineSession* Session = GameState && SessionInterface.IsValid() ? SessionInterface->GetNamedSession(NAME_GameSession) : nullptr;
	if (Session == nullptr || !Session->bHosting || Session->SessionState == EOnlineSessionState::Creating || Session->SessionState == EOnlineSessionState::Destroying) return;
	int32 Players = 0, Bots = 0;
	for (const APlayerState* State : GameState->PlayerArray)
	{
		if (State && !State->IsInactive()) ++(State->IsABot() ? Bots : Players);
	}
	// Now and then also without a change: the host's ping data is often not ready yet when the lobby is made
	const double Now = FPlatformTime::Seconds();
	if (Players == PublishedPlayers && Bots == PublishedBots && Now - LastPublishTime < 45.0) return;
	PublishedPlayers = Players;
	PublishedBots = Bots;
	LastPublishTime = Now;
	FOnlineSessionSettings Settings = Session->SessionSettings;
	Settings.Set(MPKeys::Players, Players, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(MPKeys::Bots, Bots, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	SessionInterface->UpdateSession(NAME_GameSession, Settings, true);
}

void UMultiplayerSessionsSubsystem::OnInviteAccepted(const bool bWasSuccessful, const int32 ControllerId, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& InviteResult)
{
	UE_LOG(LogTemp, Log, TEXT("[MPSessions] Invite accepted ok=%d host=%s"), bWasSuccessful, *InviteResult.Session.OwningUserName);
	if (!bWasSuccessful || !InviteResult.IsValid()) return;
	Invite = InviteResult;
	bInviteWaiting = true;
	if (OnInviteReady.IsBound())
	{
		OnInviteReady.Broadcast();
	}
	else if (UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr)
	{
		// In a match: go back to the menu, which then joins the friend
		ClearMigration();
		UGameplayStatics::OpenLevel(World, FName(TEXT("/Game/Maps/StartGameMap")));
	}
}

bool UMultiplayerSessionsSubsystem::TakeInvite(FOnlineSessionSearchResult& Out)
{
	if (!bInviteWaiting) return false;
	bInviteWaiting = false;
	Out = Invite;
	return true;
}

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

	if (SessionInterface.IsValid())
	{
		InviteHandle = SessionInterface->AddOnSessionUserInviteAcceptedDelegate_Handle(FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &ThisClass::OnInviteAccepted));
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
	TickHosting();
	UGameInstance* GI = GetGameInstance();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (World == nullptr || World->GetNetMode() != NM_Client || !SessionInterface.IsValid()) return true;
	const FNamedOnlineSession* Session = SessionInterface->GetNamedSession(NAME_GameSession);
	AGameStateBase* GameState = World->GetGameState();
	if (Session == nullptr || GameState == nullptr || !Session->OwningUserId.IsValid()) return true;

	const FString HostId = Session->OwningUserId->ToString();
	FString Type;
	if (Session->SessionSettings.Get(FName("MatchType"), Type) && !Type.IsEmpty()) SnapshotMatchType = Type;
	bSnapshotPrivate = MPKeys::Number(Session->SessionSettings, MPKeys::Private, 0) != 0;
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
	FTSTicker::GetCoreTicker().RemoveTicker(SteamTickerHandle);
	bFinding = false;
	if (SessionInterface.IsValid()) SessionInterface->ClearOnSessionUserInviteAcceptedDelegate_Handle(InviteHandle);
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
	LastSessionSettings->bAllowInvites = true;
	if (bDesiredPrivate)
	{
		if (DesiredCode.IsEmpty()) DesiredCode = MakeCode();
		LastSessionSettings->Set(MPKeys::CodeCheck, MPKeys::Check(DesiredCode), EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	}
	LastSessionSettings->Set(MPKeys::Private, bDesiredPrivate ? 1 : 0, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->Set(MPKeys::Version, GetDefault<UGeneralProjectSettings>()->ProjectVersion, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->Set(MPKeys::Players, 1, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	LastSessionSettings->Set(MPKeys::Bots, 0, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	PublishedPlayers = PublishedBots = -1;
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
	// Two at once: the engine drops the second and still says it runs, and the answer to the first was then read from the empty second one
	if (bFinding && FPlatformTime::Seconds() - FindingSince < 25.0) return;
	UE_LOG(LogTemp, Log, TEXT("[MPSessions] FindSessions called. Subsystem=%s MaxResults=%d"), *SubsystemName, MaxSearchResults);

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

	bFinding = true;
	FindingSince = FPlatformTime::Seconds();
#if MPSESSIONS_OWN_SEARCH
	if (IOnlineSubsystem::Get()->GetSubsystemName() == STEAM_SUBSYSTEM && SteamMatchmaking() && SteamUtils() && SteamUser())
	{
		LastSessionSearch = MakeShareable(new FOnlineSessionSearch());
		LastSessionSearch->MaxSearchResults = MaxSearchResults;
		SteamTries = 0;
		SteamCall = 0;
		AskSteam();
		FTSTicker::GetCoreTicker().RemoveTicker(SteamTickerHandle);
		SteamTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickSteamSearch), 0.f);
		return;
	}
#endif

	SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
	FindSessionsCompleteDelegateHandle = SessionInterface->AddOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegate);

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
	}
#endif

	const bool bStarted = SessionInterface->FindSessions(*LocalNetId, LastSessionSearch.ToSharedRef());
	if (!bStarted)
	{
		bFinding = false;
		UE_LOG(LogTemp, Error, TEXT("[MPSessions] FindSessions call returned FALSE (search did not start)"));
		SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);

		MultiplayerOnFindSessionsComplete.Broadcast(TArray<FOnlineSessionSearchResult>(), false);
	}
}

void UMultiplayerSessionsSubsystem::AskSteam()
{
#if MPSESSIONS_OWN_SEARCH
	++SteamTries;
	SteamCallSince = FPlatformTime::Seconds();
	if (!SteamUser()->BLoggedOn()) UE_LOG(LogTemp, Warning, TEXT("[MPSessions] Steam says it is offline"));
	SteamMatchmaking()->AddRequestLobbyListDistanceFilter(k_ELobbyDistanceFilterWorldwide);
	SteamMatchmaking()->AddRequestLobbyListResultCountFilter(LastSessionSearch->MaxSearchResults);
	SteamCall = SteamMatchmaking()->RequestLobbyList();
#endif
}

bool UMultiplayerSessionsSubsystem::TickSteamSearch(float DeltaTime)
{
#if MPSESSIONS_OWN_SEARCH
	if (!bFinding || !LastSessionSearch.IsValid()) return false;
	bool bBroken = SteamMatchmaking() == nullptr || SteamUtils() == nullptr;
	bool bAnswered = false;
	LobbyMatchList_t Answer;
	FMemory::Memzero(Answer);
	const double Waited = FPlatformTime::Seconds() - SteamCallSince;
	if (!bBroken && SteamCall != k_uAPICallInvalid && SteamUtils()->IsAPICallCompleted(SteamCall, &bBroken))
	{
		bool bBad = false;
		bAnswered = !bBroken && SteamUtils()->GetAPICallResult(SteamCall, &Answer, sizeof(Answer), Answer.k_iCallback, &bBad) && !bBad;
		bBroken = !bAnswered;
		SteamCall = k_uAPICallInvalid;
	}
	else if (!bBroken && SteamCall != k_uAPICallInvalid && Waited < MPKeys::AnswerWithin) return true;
	if (!bAnswered)
	{
		// Said no at once: a moment to breathe before the second question
		if (SteamTries < MPKeys::MostTries && SteamMatchmaking() && SteamUtils() && SteamUser())
		{
			SteamCall = k_uAPICallInvalid;
			if (Waited >= 1.5) AskSteam();
			return true;
		}
		UE_LOG(LogTemp, Warning, TEXT("[MPSessions] No answer from Steam to %d questions"), SteamTries);
		OnFindSessionsComplete(false);
		return false;
	}

	// What a match says about itself comes with the list. One that cannot be read is left out, the others stay
	IOnlineSubsystem* Online = IOnlineSubsystem::Get();
	const IOnlineIdentityPtr Identity = Online ? Online->GetIdentityInterface() : nullptr;
	const FNamedOnlineSession* Mine = SessionInterface.IsValid() ? SessionInterface->GetNamedSession(NAME_GameSession) : nullptr;
	const FString MyLobby = Mine && Mine->SessionInfo.IsValid() ? Mine->SessionInfo->GetSessionId().ToString() : FString();
	int32 Unread = 0;
	for (uint32 i = 0; Identity.IsValid() && i < Answer.m_nLobbiesMatching; ++i)
	{
		const CSteamID Lobby = SteamMatchmaking()->GetLobbyByIndex(i);
		if (!Lobby.IsValid() || !Lobby.IsLobby()) { ++Unread; continue; }
		const FString Id = FString::Printf(TEXT("%llu"), Lobby.ConvertToUint64());
		if (Id == MyLobby) continue;
		const FUniqueNetIdPtr LobbyId = Identity->CreateUniquePlayerId(Id);
		FOnlineSessionSearchResult One;
		// A Steam id of any kind is the same class; its header is the engine's own
		if (LobbyId.IsValid() && FillSessionFromLobbyData(static_cast<FOnlineSubsystemSteam*>(Online), *reinterpret_cast<const FUniqueNetIdSteam*>(LobbyId.Get()), One.Session, &One)) LastSessionSearch->SearchResults.Add(MoveTemp(One));
		else ++Unread;
	}
	UE_LOG(LogTemp, Log, TEXT("[MPSessions] Steam knows %u matches, %d could not be read, asked %d times, %.2f s"), Answer.m_nLobbiesMatching, Unread, SteamTries, FPlatformTime::Seconds() - FindingSince);
	OnFindSessionsComplete(true);
#endif
	return false;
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
	// Already on its way out (back from a match a moment ago): whatever waits for it goes on when that is done
	const FNamedOnlineSession* Leaving = SessionInterface->GetNamedSession(NAME_GameSession);
	if (Leaving && Leaving->SessionState == EOnlineSessionState::Destroying) return;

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

	bFinding = false;
	const TArray<FOnlineSessionSearchResult> Results = LastSessionSearch.IsValid() ? LastSessionSearch->SearchResults : TArray<FOnlineSessionSearchResult>();
	UE_LOG(LogTemp, Log, TEXT("[MPSessions] OnFindSessionsComplete bWasSuccessful=%d NumResults=%d"), bWasSuccessful, Results.Num());
	for (const FOnlineSessionSearchResult& Result : Results) UE_LOG(LogTemp, Verbose, TEXT("[MPSessions]   Owner=%s MatchType=%s Ping=%d"), *Result.Session.OwningUserName, *GetMatchType(Result), Result.PingInMs);
	if (Results.IsEmpty() && SteamMissing()) bWasSuccessful = false;
	// Nobody plays, or nobody answered: two different things for whoever looks at the list
	MultiplayerOnFindSessionsComplete.Broadcast(Results, bWasSuccessful);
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
