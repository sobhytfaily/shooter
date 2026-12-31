#include "LevelSubsystem.h"
#include "LevelGuns.h"
#include "KillHow.h"
#include "LevelWidget.h"
#include "UnlockNote.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Net/UnrealNetwork.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Loadout/PlayerGuns.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/ShooterGameMode.h"
#include "Shooter/Weapon.h"

#if SHOOTER_WITH_STEAM
#pragma push_macro("ARRAY_COUNT")
#undef ARRAY_COUNT
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#pragma pop_macro("ARRAY_COUNT")
#endif

DEFINE_LOG_CATEGORY_STATIC(LogLevels, Log, All);

namespace Levels
{
	const TCHAR* const Menu = TEXT("StartGameMap");
	constexpr float ReportAfter = 2.2f;    // the last kill has to reach everybody first; the end screen stays for five seconds
	constexpr double SettleFor = 45.;
	FString Cache() { return FPaths::ProjectSavedDir() / TEXT("SaveGames/Levels.json"); }
	constexpr double SayHere = 60.;        // the server takes 150 seconds of silence for having left
}

AMatchTicket::AMatchTicket()
{
	bReplicates = true;
	bAlwaysRelevant = true;
}

void AMatchTicket::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMatchTicket, Id);
}

// ------------------------------------------------------------ Steam: proves who is playing

#if SHOOTER_WITH_STEAM
struct FSteamTicket
{
	explicit FSteamTicket(ULevelSubsystem* InOwner) : Owner(InOwner), Got(this, &FSteamTicket::OnGot) {}
	~FSteamTicket() { Drop(); }
	bool Ask()
	{
		if (!IOnlineSubsystem::IsLoaded(STEAM_SUBSYSTEM) || SteamUser() == nullptr) return false;
		Drop();
		Handle = SteamUser()->GetAuthTicketForWebApi("urban-assault-levels");
		return Handle != k_HAuthTicketInvalid;
	}
	void Drop()
	{
		if (Handle != k_HAuthTicketInvalid && SteamUser()) SteamUser()->CancelAuthTicket(Handle);
		Handle = k_HAuthTicketInvalid;
	}
	void OnGot(GetTicketForWebApiResponse_t* Answer)
	{
		if (Answer->m_hAuthTicket != Handle || !Owner.IsValid()) return;
		Owner->SendTicket(Answer->m_eResult == k_EResultOK ? BytesToHex(Answer->m_rgubTicket, Answer->m_cubTicket) : FString());
	}
	TWeakObjectPtr<ULevelSubsystem> Owner;
	HAuthTicket Handle = k_HAuthTicketInvalid;
	CCallback<FSteamTicket, GetTicketForWebApiResponse_t> Got;
};
#else
struct FSteamTicket { explicit FSteamTicket(ULevelSubsystem*) {} bool Ask() { return false; } void Drop() {} };
#endif

FString ULevelSubsystem::IdOf(const APlayerState* State)
{
	const FString Name = State && State->GetUniqueId().IsValid() ? State->GetUniqueId()->ToString() : FString();
#if !UE_BUILD_SHIPPING
	if (!Name.IsNumeric()) return FString::Printf(TEXT("%u"), FCrc::StrCrc32(*Name));   // tests without Steam
#endif
	return Name.IsNumeric() ? Name : FString();
}

void ULevelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("-LevelsServer="), ServerUrl);
	bTest = FParse::Param(FCommandLine::Get(), TEXT("LevelsTest"));
#endif
	ServerUrl.RemoveFromEnd(TEXT("/"));
	if (ServerUrl.IsEmpty() || IsRunningCommandlet()) return;
	const bool bHere = ServerUrl.StartsWith(TEXT("http://127.0.0.1:"));
	if (!ServerUrl.StartsWith(TEXT("https://")) && (UE_BUILD_SHIPPING || !bHere))
	{
		UE_LOG(LogLevels, Error, TEXT("The address of the levels server has to start with https://"));
		return;
	}
	// What the server said last time, until it speaks again. It only changes what this machine shows: hosts ask the server
	FString Text;
	TSharedPtr<FJsonObject> Said;
	if (!bTest && FFileHelper::LoadFileToString(Text, *Levels::Cache()) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Said) && Said && Said->HasTypedField<EJson::Object>(TEXT("guns")) && Said->HasTypedField<EJson::Object>(TEXT("unlocks")))
	{
		Last = Said;
		Learn(Said);
		Now.bKnown = false;
	}
	Steam = MakeShared<FSteamTicket>(this);
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ULevelSubsystem::Tick));
}

void ULevelSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	Steam.Reset();
	Super::Deinitialize();
}

void ULevelSubsystem::Ask(const TCHAR* Verb, const FString& Path, const TSharedPtr<FJsonObject>& Body, FReply Then)
{
	const TSharedRef<IHttpRequest> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(Verb);
	Request->SetURL(ServerUrl + Path);
	Request->SetTimeout(12.f);
	if (!Token.IsEmpty()) Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
	if (Body)
	{
		FString Text;
		FJsonSerializer::Serialize(Body.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentAsString(Text);
	}
	Request->OnProcessRequestComplete().BindWeakLambda(this, [this, Path, Then = MoveTemp(Then)](FHttpRequestPtr, FHttpResponsePtr Answer, bool bOk)
	{
		const int32 Code = bOk && Answer ? Answer->GetResponseCode() : 0;
		TSharedPtr<FJsonObject> Said;
		if (Code > 0) FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Answer->GetContentAsString()), Said);
		if (Code == 401) Token.Reset();   // logs in again by itself
		if (Code != 200 || !Said) UE_LOG(LogLevels, Log, TEXT("%s: %d"), *Path, Code);
		Then(Said ? Code : 0, Said ? Said : MakeShared<FJsonObject>());
	});
	Request->ProcessRequest();
}

void ULevelSubsystem::Login()
{
	bLoggingIn = true;
	NextLogin = FPlatformTime::Seconds() + 20.;   // should Steam never answer
#if !UE_BUILD_SHIPPING
	if (bTest)
	{
		const APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
		if (PC && PC->PlayerState) SendTicket(TEXT("dev:") + IdOf(PC->PlayerState));
		else bLoggingIn = false;
		return;
	}
#endif
	if (!Steam->Ask()) SendTicket(FString());
}

void ULevelSubsystem::SendTicket(const FString& Ticket)
{
	auto Later = [this]
	{
		bLoggingIn = false;
		NextLogin = FPlatformTime::Seconds() + FMath::Min(300., 15. * (1 << FMath::Min(Failures++, 5)));
	};
	if (Ticket.IsEmpty()) { Later(); return; }
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("ticket"), Ticket);
	Ask(TEXT("POST"), TEXT("/v1/login"), Body, [this, Later](int32 Code, const TSharedPtr<FJsonObject>& Said)
	{
		Steam->Drop();
		if (Code != 200) { Later(); return; }
		bLoggingIn = false;
		Failures = 0;
		Token = Said->GetStringField(TEXT("token"));
		Learn(Said);
		UE_LOG(LogLevels, Log, TEXT("Logged in, level %d"), Now.Level);
		// Already in a match: now it is known what may be on the guns. Nothing goes out if that changes nothing
		const APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
		if (UPlayerGuns* Guns = PC ? PC->FindComponentByClass<UPlayerGuns>() : nullptr) Guns->Tell();
	});
}

TMap<FString, FGunState> ULevelSubsystem::ReadGuns(const TSharedPtr<FJsonObject>& Said)
{
	TMap<FString, FGunState> Out;
	for (const auto& Each : Said->Values)
	{
		const TSharedPtr<FJsonObject>& One = Each.Value->AsObject();
		const TArray<TSharedPtr<FJsonValue>>* Won = nullptr;
		FGunState& Mine = Out.Add(FString(*Each.Key), { (int32)One->GetNumberField(TEXT("xp")), One->GetNumberField(TEXT("kills")), One->GetNumberField(TEXT("heads")), One->HasField(TEXT("damage")) ? One->GetNumberField(TEXT("damage")) : 0. });
		if (One->TryGetArrayField(TEXT("won"), Won)) for (const TSharedPtr<FJsonValue>& Id : *Won) Mine.Won.Add(Id->AsString());
	}
	return Out;
}

void ULevelSubsystem::Learn(const TSharedPtr<FJsonObject>& Body)
{
	if (Body != Last)
	{
		if (!Last) Last = MakeShared<FJsonObject>();
		for (const TCHAR* Name : { TEXT("level"), TEXT("into"), TEXT("need"), TEXT("left"), TEXT("left_bots"), TEXT("guns"), TEXT("packs"), TEXT("rules"), TEXT("unlocks") })
			if (const TSharedPtr<FJsonValue> Value = Body->TryGetField(Name)) Last->SetField(Name, Value);
		FString Text;
		FJsonSerializer::Serialize(Last.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
		if (!bTest) FFileHelper::SaveStringToFile(Text, *Levels::Cache());
	}
	Now.bKnown = true;
	Now.Level = (int32)Body->GetNumberField(TEXT("level"));
	Now.Into = (int32)Body->GetNumberField(TEXT("into"));
	Now.Need = (int32)Body->GetNumberField(TEXT("need"));
	LeftToday = (int32)Body->GetNumberField(TEXT("left"));
	LeftBots = (int32)Body->GetNumberField(TEXT("left_bots"));
	Guns = ReadGuns(Body->GetObjectField(TEXT("guns")));
	const TSharedPtr<FJsonObject>* Part = nullptr;
	if (Body->TryGetObjectField(TEXT("packs"), Part))
	{
		Packs = FPacks();
		(*Part)->TryGetNumberField(TEXT("have"), Packs.Have);
		(*Part)->TryGetNumberField(TEXT("opened"), Packs.Opened);
		(*Part)->TryGetNumberField(TEXT("coins"), Packs.Coins);
		(*Part)->TryGetNumberField(TEXT("bought"), Packs.Bought);
		const TArray<TSharedPtr<FJsonValue>>* Sold = nullptr;
		if ((*Part)->TryGetArrayField(TEXT("crates"), Sold)) for (const TSharedPtr<FJsonValue>& Value : *Sold)
		{
			const TSharedPtr<FJsonObject>& One = Value->AsObject();
			FCrate& Each = Packs.Crates.AddDefaulted_GetRef();
			One->TryGetStringField(TEXT("id"), Each.Id);
			One->TryGetStringField(TEXT("name"), Each.Name);
			One->TryGetNumberField(TEXT("price"), Each.Price);
			One->TryGetNumberField(TEXT("have"), Each.Have);
			One->TryGetNumberField(TEXT("unseen"), Each.Unseen);
			const TArray<TSharedPtr<FJsonValue>>* Odds = nullptr;
			Each.Kinds = One->HasField(TEXT("odds6")) ? 6 : One->HasField(TEXT("odds5")) ? 5 : 4;
			if (One->TryGetArrayField(Each.Kinds == 6 ? TEXT("odds6") : Each.Kinds == 5 ? TEXT("odds5") : TEXT("odds"), Odds)) for (int32 i = 0; i < FMath::Min(Each.Kinds, Odds->Num()); ++i) Each.Odds[i] = (*Odds)[i]->AsNumber();
			One->TryGetNumberField(TEXT("until"), Each.Until);
			One->TryGetNumberField(TEXT("back"), Each.Back);
			const auto Bits = [](const TArray<TSharedPtr<FJsonValue>>& From) { uint8 Out = 0; for (const TSharedPtr<FJsonValue>& Which : From) Out |= 1 << FMath::Clamp((int32)Which->AsNumber(), 0, 7); return Out; };
			const TArray<TSharedPtr<FJsonValue>>* Full = nullptr;
			if (One->TryGetArrayField(TEXT("full"), Full)) Each.Full = Bits(*Full);
			const TSharedPtr<FJsonObject>* GunsFull = nullptr;
			if (One->TryGetObjectField(TEXT("guns_full"), GunsFull)) for (const auto& Gun : (*GunsFull)->Values) if (Gun.Value.IsValid() && Gun.Value->TryGetArray(Full)) Each.GunsFull.Add(FString(Gun.Key), Bits(*Full));
			One->TryGetBoolField(TEXT("pick"), Each.bPick);
			const TSharedPtr<FJsonObject>* ForGuns = nullptr;
			if (One->TryGetObjectField(Each.Kinds == 6 ? TEXT("guns6") : Each.Kinds == 5 ? TEXT("guns5") : TEXT("guns"), ForGuns)) for (const auto& Gun : (*ForGuns)->Values)
			{
				const TArray<TSharedPtr<FJsonValue>>* Mine = nullptr;
				if (!Gun.Value.IsValid() || !Gun.Value->TryGetArray(Mine)) continue;
				TStaticArray<float, FCrate::Most>& Its = Each.Guns.Add(FString(Gun.Key));
				for (int32 i = 0; i < FCrate::Most; ++i) Its[i] = Mine->IsValidIndex(i) ? (*Mine)[i]->AsNumber() : 0.f;
			}
		}
		if ((*Part)->TryGetArrayField(TEXT("shop"), Sold)) for (const TSharedPtr<FJsonValue>& Value : *Sold)
		{
			const TSharedPtr<FJsonObject>& One = Value->AsObject();
			FOffer& Each = Packs.Shop.AddDefaulted_GetRef();
			One->TryGetNumberField(TEXT("id"), Each.Id);
			One->TryGetNumberField(TEXT("brass"), Each.Brass);
			One->TryGetNumberField(TEXT("cents"), Each.Cents);
			One->TryGetStringField(TEXT("currency"), Each.Currency);
		}
		double Left = 0.;
		(*Part)->TryGetNumberField(TEXT("day_left"), Left);
		Packs.DayEnds = FPlatformTime::Seconds() + Left;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		(*Part)->TryGetNumberField(TEXT("days"), Packs.Days);
		(*Part)->TryGetNumberField(TEXT("days_for_sure"), Packs.DaysForSure);
		const TSharedPtr<FJsonObject>* Day = nullptr;
		if ((*Part)->TryGetObjectField(TEXT("day"), Day))
		{
			(*Day)->TryGetStringField(TEXT("theme"), Packs.Theme);
			(*Day)->TryGetStringField(TEXT("line"), Packs.Line);
			if ((*Day)->TryGetArrayField(TEXT("tasks"), List)) for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject>& One = Value->AsObject();
				FDayTask& Task = Packs.Tasks.Add_GetRef({ One->GetStringField(TEXT("kind")), One->GetStringField(TEXT("name")), One->GetNumberField(TEXT("done")), (int32)One->GetNumberField(TEXT("need")), (int32)One->GetNumberField(TEXT("xp")) });
				One->TryGetNumberField(TEXT("coins"), Task.Coins);
			}
		}
	}
	if (Body->TryGetObjectField(TEXT("rules"), Part))
	{
		auto Number = [Part](const TCHAR* Name) { return (*Part)->GetNumberField(Name); };
		PerKill = (int32)Number(TEXT("kill"));
		PerHead = (int32)Number(TEXT("headshot"));
		const TArray<TSharedPtr<FJsonValue>>* Shares = nullptr;   // one number: from a server or a file of before
		if ((*Part)->TryGetArrayField(TEXT("bots_share"), Shares)) for (int32 i = 0; i < FMath::Min(4, Shares->Num()); ++i) Worth[i + 1] = (*Shares)[i]->AsNumber();
		FirstGunLevel = (int32)Number(TEXT("first_gun_level"));
		GunLevelStep = (int32)Number(TEXT("gun_level_step"));
		TopGunLevel = (int32)Number(TEXT("top_gun_level"));
	}
	if (Body->TryGetObjectField(TEXT("unlocks"), Part))
	{
		Table.Reset();
		for (const auto& Gun : (*Part)->Values)
		{
			TArray<FUnlock>& List = Table.Add(FString(*Gun.Key));
			for (const TCHAR* Kind : { TEXT("attachments"), TEXT("camos") }) for (const TSharedPtr<FJsonValue>& Value : Gun.Value->AsObject()->GetArrayField(Kind))
			{
				const TSharedPtr<FJsonObject>& One = Value->AsObject();
				FUnlock& Each = List.AddDefaulted_GetRef();
				Each.Id = One->GetStringField(TEXT("id"));
				Each.Name = One->GetStringField(TEXT("name"));
				Each.bCamo = FCString::Strcmp(Kind, TEXT("camos")) == 0;
				FString By;
				if (!One->TryGetStringField(TEXT("by"), By)) { Each.Need = MAX_int32; continue; }   // kept from before there were goals; the server says the new ones at the next login
				One->TryGetNumberField(TEXT("rarity"), Each.Rarity);
				Each.Rarity = FMath::Min(Each.Rarity, 4);   // the server counts gloves apart from knives; both are the red ones
				Each.By = By == TEXT("pack") ? FUnlock::Pack : By == TEXT("all") ? FUnlock::All : By == TEXT("heads") ? FUnlock::Heads : By == TEXT("damage") ? FUnlock::Damage : FUnlock::Kills;
				Each.Need = (int32)One->GetNumberField(TEXT("need"));
			}
		}
	}
}

bool ULevelSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetGameInstance()->GetWorld();
	const double Time = FPlatformTime::Seconds();
	if (Token.IsEmpty() && Time >= NextLogin) Login();
	if (World && World->HasBegunPlay())
	{
		WatchMatch(World);
		LookForUnlocks(World);
		LookForTasks(World);
	}
	if (!Settling.IsEmpty() && Time >= NextPoll && !Token.IsEmpty())
	{
		NextPoll = Time + 2.;
		if (Time > SettleUntil) Settling.Reset();
		else if (bReportSent) AskResult();
		else PostReport();
	}
	AskOthers();
	ShowWidget(World);
	return true;
}

// ------------------------------------------------------------ the match

void ULevelSubsystem::Begin(UWorld* World)
{
	if (Watched == World) return;
	Watched = World;
	Match.Reset();
	bAsking = bIn = bReported = false;
	NextAsk = NextHere = 0.;
	OverAt = -1.f;
	Looked = NextLook = NextTaskLook = 0.;
	Gained.Reset();
	bSettled = false;
	Named = 0;
	Others.Reset();
	Wanted.Reset();
	bWantOthers = bAskingOthers = false;
	NextOthers = 0.;
	OthersWait = 2.;
	Told.Reset();
	TasksTold.Reset();
	Tally.Reset();
	Ways.Reset();
	if (Note) Note->Clear();
}

void ULevelSubsystem::CountKill(UWorld* World, const AShooterPlayerState* By, bool bHead, uint8 Gun, uint8 Of, uint16 How, uint8 Streak)
{
	if (!Ticker.IsValid() || World == nullptr || By == nullptr || Gun == LevelGuns::NotCounted || By->IsABot()) return;
	Begin(World);
	FGunTally& Mine = Tally.FindOrAdd(By).FindOrAdd(Gun);
	Of = FMath::Min<uint8>(Of, 4);
	++Mine.Kills[Of];
	if (bHead) ++Mine.Heads[Of];
	FKillsHow& Way = Ways.FindOrAdd(By);
	for (int32 i = 0; i < UE_ARRAY_COUNT(Way.Times); ++i) Way.Times[i] += (How >> i) & 1;
	Way.Streak = FMath::Max(Way.Streak, (int32)Streak);
#if !UE_BUILD_SHIPPING
	UE_LOG(LogLevels, Verbose, TEXT("Kill with %s, how %x, streak %d"), LevelGuns::Key((ELevelGun)Gun), How, Streak);
#endif
}

const TCHAR* ULevelSubsystem::ModeOf(UWorld* World)
{
	const AShooterGameState* State = World->GetGameState<AShooterGameState>();
	if (State == nullptr) return TEXT("");
	const bool bTeams = State->PlayerArray.ContainsByPredicate([](const APlayerState* Each) { const AShooterPlayerState* One = Cast<AShooterPlayerState>(Each); return One && One->GetTeam() != ETeam::ET_NoTeam; });
	return State->IsSearch() ? TEXT("sd") : UGameplayStatics::GetCurrentLevelName(World, true) == TEXT("CaptureTheFlag") ? TEXT("ctf") : bTeams ? TEXT("tdm") : TEXT("ffa");
}

void ULevelSubsystem::WatchMatch(UWorld* World)
{
	Begin(World);
	const AShooterGameState* State = World->GetGameState<AShooterGameState>();
	if (State == nullptr || Token.IsEmpty() || ARangeGameMode::Is(World)) return;
	const FName Phase = State->GetMatchState();
	const double Time = FPlatformTime::Seconds();

	if (Phase == MatchState::InProgress && !bIn && !bAsking && Time >= NextAsk)
	{
		NextAsk = Time + 1.;
		const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
		if (World->GetNetMode() != NM_Client && Match.IsEmpty())
		{
			const FString Map = UGameplayStatics::GetCurrentLevelName(World, true);
			Body->SetStringField(TEXT("mode"), ModeOf(World));
			Body->SetStringField(TEXT("map"), Map);
			Body->SetArrayField(TEXT("who"), Here(World));   // only those count: knowing the number of a match is not being in it
			bAsking = true;
			Ask(TEXT("POST"), TEXT("/v1/start"), Body, [this, Here = TWeakObjectPtr<UWorld>(World)](int32 Code, const TSharedPtr<FJsonObject>& Said)
			{
				if (Watched != Here || !Here.IsValid()) return;
				bAsking = false;
				NextAsk = FPlatformTime::Seconds() + 15.;
				if (Code != 200) return;
				Match = Said->GetStringField(TEXT("match"));
				bIn = true;
				if (AMatchTicket* Ticket = Here->SpawnActor<AMatchTicket>()) Ticket->Id = Match;
				UE_LOG(LogLevels, Log, TEXT("Match %s counts"), *Match.Left(6));
			});
			return;
		}
		if (Match.IsEmpty()) for (TActorIterator<AMatchTicket> It(World); It; ++It) Match = It->Id;
		if (Match.IsEmpty()) return;
		Body->SetStringField(TEXT("match"), Match);
		bAsking = true;
		Ask(TEXT("POST"), TEXT("/v1/join"), Body, [this, Here = TWeakObjectPtr<UWorld>(World)](int32 Code, const TSharedPtr<FJsonObject>&)
		{
			if (Watched != Here || !Here.IsValid()) return;
			bAsking = false;
			NextAsk = FPlatformTime::Seconds() + (Code == 0 || Code == 401 ? 5. : 1e6);
			bIn = Code == 200;
			if (bIn) UE_LOG(LogLevels, Log, TEXT("In match %s"), *Match.Left(6));
		});
	}
	const bool bHost = World->GetNetMode() != NM_Client;
	if (bHost && bIn && !bReported && NextHere > Time + 1. && Here(World).Num() > Named) NextHere = Time + 1.;   // somebody new
	if (bIn && !bReported && Time >= NextHere)
	{
		if (NextHere > 0.)   // still here: a report by somebody else does not end the match while the others say this
		{
			const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
			Body->SetStringField(TEXT("match"), Match);
			if (bHost)
			{
				const TArray<TSharedPtr<FJsonValue>> Who = Here(World);
				Named = Who.Num();
				Body->SetArrayField(TEXT("who"), Who);
			}
			Ask(TEXT("POST"), TEXT("/v1/join"), Body, [](int32, const TSharedPtr<FJsonObject>&) {});
		}
		NextHere = Time + Levels::SayHere;
	}
	if (Phase == MatchState::Cooldown && Note) Note->Clear();   // the end screen lists it
	if (Phase == MatchState::Cooldown && bIn && !bReported)
	{
		if (OverAt < 0.f) OverAt = World->GetTimeSeconds();
		if (World->GetTimeSeconds() - OverAt >= Levels::ReportAfter) SendReport(State);
	}
}

void ULevelSubsystem::SendReport(const AShooterGameState* State)
{
	bReported = true;
	TArray<const AShooterPlayerState*> People;
	int32 Bots[4] = {}, Best = 0, AtBest = 0;
	auto Row = [](const auto& Numbers)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const auto Each : Numbers) Out.Add(MakeShared<FJsonValueNumber>(FMath::RoundToInt((double)Each)));
		return Out;
	};
	for (const APlayerState* Each : State->PlayerArray)
	{
		const AShooterPlayerState* One = Cast<AShooterPlayerState>(Each);
		if (One == nullptr || One->IsOnlyASpectator()) continue;
		const int32 Kills = One->GetKillsMade();
		if (Kills > Best) { Best = Kills; AtBest = 0; }
		if (Kills == Best) ++AtBest;
		if (One->IsABot()) ++Bots[FMath::Clamp(One->GetWorth() - 1, 0, 3)]; else People.Add(One);
	}
	TArray<TSharedPtr<FJsonValue>> List;
	for (const AShooterPlayerState* One : People)
	{
		const FString Id = IdOf(One);
		if (Id.IsEmpty()) continue;
		int32 Kills = FMath::Max(0, One->GetKillsMade());   // also those a fallen teammate cost: every kill was seen
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("LevelsLie"))) Kills += 5;   // tests: the others have to catch it
#endif
		int32 Won = 0;   // 2 won, 1 a draw
		if (One->GetTeam() == ETeam::ET_NoTeam) Won = Best > 0 && Kills == Best ? (AtBest == 1 ? 2 : 1) : 0;
		else
		{
			const float Green = State->GreenTeamScore, Grey = State->GreyTeamScore;
			Won = Green == Grey ? 1 : (One->GetTeam() == ETeam::ET_GreenTeam) == (Green > Grey) ? 2 : 0;
		}
		const TSharedRef<FJsonObject> Line = MakeShared<FJsonObject>();
		Line->SetStringField(TEXT("id"), Id);
		Line->SetNumberField(TEXT("kills"), Kills);
		Line->SetNumberField(TEXT("assists"), One->GetAssists());
		Line->SetNumberField(TEXT("deaths"), One->GetDeaths());
		Line->SetNumberField(TEXT("won"), Won);
		{
			const TSharedRef<FJsonObject> Used = MakeShared<FJsonObject>();
			int32 Seen = 0;
			if (const TMap<uint8, FGunTally>* Mine = Tally.Find(One)) for (const TPair<uint8, FGunTally>& Each : *Mine)
			{
				Used->SetArrayField(LevelGuns::Key((ELevelGun)Each.Key), { MakeShared<FJsonValueArray>(Row(Each.Value.Kills)), MakeShared<FJsonValueArray>(Row(Each.Value.Heads)) });
				for (const int32 Number : Each.Value.Kills) Seen += Number;
			}
			// Came late and missed one: better say nothing about the guns than something wrong
			if (Seen == Kills) Line->SetObjectField(TEXT("guns"), Used);
			else UE_LOG(LogLevels, Log, TEXT("Saw %d of %d kills of one player"), Seen, Kills);
			TMap<FString, TStaticArray<double, 5>> Hurt;
			for (const FGunDamage& Each : One->GetGunDamage())
			{
				const FString Gun = LevelGuns::Key((ELevelGun)Each.Gun);
				TStaticArray<double, 5>* By = Hurt.Find(Gun);
				if (By == nullptr) By = &Hurt.Add(Gun, TStaticArray<double, 5>(InPlace, 0.));
				(*By)[FMath::Min<uint8>(Each.Worth, 4)] += Each.Amount;
			}
			const TSharedRef<FJsonObject> Damage = MakeShared<FJsonObject>();
			for (const auto& Each : Hurt) Damage->SetArrayField(Each.Key, Row(Each.Value));
			Line->SetObjectField(TEXT("damage"), Damage);
			const TSharedRef<FJsonObject> How = MakeShared<FJsonObject>();
			const FKillsHow Way = Ways.FindRef(One);
			for (int32 i = 0; i < UE_ARRAY_COUNT(Way.Times); ++i) if (Way.Times[i] > 0) How->SetNumberField(KillHow::Names[i], Way.Times[i]);
			How->SetNumberField(TEXT("streak"), Way.Streak);
			How->SetNumberField(TEXT("plants"), One->Plants);
			How->SetNumberField(TEXT("defuses"), One->Defuses);
			Line->SetObjectField(TEXT("how"), How);
		}
		List.Add(MakeShared<FJsonValueObject>(Line));
	}
	Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("match"), Match);
	Report->SetArrayField(TEXT("bots"), Row(Bots));
	Report->SetArrayField(TEXT("people"), List);
	Settling = Match;
	bReportSent = false;
	NextPoll = 0.;
	SettleUntil = FPlatformTime::Seconds() + Levels::SettleFor;
}

void ULevelSubsystem::PostReport()
{
	NextPoll = FPlatformTime::Seconds() + 14.;   // longer than a call may take
	Ask(TEXT("POST"), TEXT("/v1/report"), Report, [this, Which = Settling](int32 Code, const TSharedPtr<FJsonObject>&)
	{
		if (Which != Settling) return;
		bReportSent = Code == 200 || Code == 409;   // 409: it had arrived after all
		NextPoll = FPlatformTime::Seconds() + (bReportSent ? 0.7 : 3.);
		if (Code == 400 || Code == 403 || Code == 404) Settling.Reset();
	});
}

void ULevelSubsystem::AskResult()
{
	NextPoll = FPlatformTime::Seconds() + 14.;
	Ask(TEXT("GET"), TEXT("/v1/result/") + Settling, nullptr, [this, Which = Settling](int32 Code, const TSharedPtr<FJsonObject>& Said)
	{
		if (Which != Settling) return;
		NextPoll = FPlatformTime::Seconds() + 1.2;
		if (Code != 200 || !Said->GetBoolField(TEXT("ready"))) return;
		Settling.Reset();
		const FMyLevel Before = Now;
		const int32 Had = Packs.Have;
		Learn(Said);
		if (Which == Match) { Gained.Reset(); bSettled = true; }   // it is in the server's numbers now
		const int32 Earned = (int32)Said->GetNumberField(TEXT("earned"));
		const FString Why = Said->GetStringField(TEXT("why"));
		TArray<FGunNews> News;
		for (const TSharedPtr<FJsonValue>& Value : Said->GetArrayField(TEXT("news")))
		{
			const TSharedPtr<FJsonObject>& One = Value->AsObject();
			FGunNews& Each = News.AddDefaulted_GetRef();
			Each.Key = One->GetStringField(TEXT("gun"));
			Each.Gun = LevelGuns::Label(Each.Key);
			Each.Xp = (int32)One->GetNumberField(TEXT("xp"));
			Each.From = (int32)One->GetNumberField(TEXT("from"));
			Each.Level = (int32)One->GetNumberField(TEXT("level"));
			for (const TSharedPtr<FJsonValue>& Open : One->GetArrayField(TEXT("opened"))) Each.Opened.Add({ Open->AsObject()->GetStringField(TEXT("id")), Open->AsObject()->GetStringField(TEXT("name")), Open->AsObject()->GetStringField(TEXT("kind")) == TEXT("camo") });
		}
		UE_LOG(LogLevels, Log, TEXT("%d XP (%s), level %d, packs %d to %d"), Earned, *Why, Now.Level, Had, Packs.Have);
		for (const FGunNews& Each : News) UE_LOG(LogLevels, Log, TEXT("  %s +%d, level %d to %d %s"), *Each.Gun, Each.Xp, Each.From, Each.Level, *FString::JoinBy(Each.Opened, TEXT(", "), [](const FOpened& What) { return What.Name; }));
		TArray<FDayTask> Finished;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Said->TryGetArrayField(TEXT("finished"), List)) for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			FDayTask& Each = Finished.AddDefaulted_GetRef();
			Each.Name = Value->AsObject()->GetStringField(TEXT("name"));
			Each.Xp = (int32)Value->AsObject()->GetNumberField(TEXT("xp"));
			Value->AsObject()->TryGetNumberField(TEXT("coins"), Each.Coins);
			UE_LOG(LogLevels, Log, TEXT("  Task done: %s, +%d XP, +%d brass"), *Each.Name, Each.Xp, Each.Coins);
		}
		if (Widget) Widget->ShowEarned(Before, Now, Earned, Why, News, FMath::Max(0, Packs.Have - Had), Finished);
	});
}

// ------------------------------------------------------------ what a kill opens, shown at once. The server has the last word at the end of the match

int32 ULevelSubsystem::GunLevel(int32 Xp) const
{
	int32 Level = 1;
	for (int32 Need = FirstGunLevel; Level < TopGunLevel && Xp >= Need; Need += GunLevelStep) { Xp -= Need; ++Level; }
	return Level;
}

ULevelSubsystem::FGunLevel ULevelSubsystem::GetGun(const FString& Gun) const
{
	const FGunState Has = Guns.FindRef(Gun);
	FGunLevel Out;
	Out.Level = GunLevel(Has.Xp);
	Out.Has = Has;
	if (const FGunState* Fresh = Gained.Find(Gun)) { Out.Has.Kills += Fresh->Kills; Out.Has.Heads += Fresh->Heads; Out.Has.Damage += Fresh->Damage; }
	Out.Into = Has.Xp;
	for (int32 i = 1; i < Out.Level; ++i) Out.Into -= FirstGunLevel + GunLevelStep * (i - 1);
	Out.Need = Out.Level < TopGunLevel ? FirstGunLevel + GunLevelStep * (Out.Level - 1) : 0;
	return Out;
}

const TArray<FUnlock>& ULevelSubsystem::GetTable(const FString& Gun) const
{
	static const TArray<FUnlock> None;
	const TArray<FUnlock>* List = Table.Find(Gun);
	return List ? *List : None;
}

void ULevelSubsystem::Refresh()
{
	if (IsOnline()) Ask(TEXT("GET"), TEXT("/v1/me"), nullptr, [this](int32 Code, const TSharedPtr<FJsonObject>& Said) { if (Code == 200) Learn(Said); });
}

const FSlateBrush& ULevelSubsystem::BrassSign()
{
	if (Sign.GetResourceObject() == nullptr) Sign.SetResourceObject(LoadObject<UTexture2D>(nullptr, TEXT("/Game/BluePrints/HUD/Brass/T_Brass.T_Brass")));
	return Sign;
}

void ULevelSubsystem::OrderBrass(const FOffer& What, TFunction<void(const FString&)> Then)
{
	if (Token.IsEmpty()) { Then(FString()); return; }
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("offer"), What.Id);
	Body->SetNumberField(TEXT("cents"), What.Cents);   // as it was shown
	Ask(TEXT("POST"), TEXT("/v1/order"), Body, [Then = MoveTemp(Then)](int32 Code, const TSharedPtr<FJsonObject>& Said)
	{
		FString Order;
		if (Code == 200) Said->TryGetStringField(TEXT("order"), Order);
		UE_LOG(LogLevels, Log, TEXT("Brass ordered: %d"), Code);
		Then(Order);
	});
}

void ULevelSubsystem::AskOrder(const FString& Order, TFunction<void(const FString&)> Then)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("order"), Order);
	Ask(TEXT("POST"), TEXT("/v1/paid"), Body, [this, Then = MoveTemp(Then)](int32 Code, const TSharedPtr<FJsonObject>& Said)
	{
		FString State;
		if (Code == 200 && Said->TryGetStringField(TEXT("state"), State) && State != TEXT("open")) { Learn(Said); UE_LOG(LogLevels, Log, TEXT("Brass order %s, brass %d"), *State, Packs.Coins); }
		Then(State);
	});
}

void ULevelSubsystem::OpenPack(const FString& Crate, const FString& Gun, TFunction<void(const FPrize*)> Then)
{
	if (bOpening) return;
	const FCrate* What = Packs.Crates.FindByPredicate([&Crate](const FCrate& Each) { return Each.Id == Crate; });
	if (Token.IsEmpty() || What == nullptr || What->Have < 1) { Then(nullptr); return; }
	bOpening = true;
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("crate"), Crate);
	if (What->bPick) Body->SetStringField(TEXT("gun"), Gun);
	Body->SetBoolField(TEXT("knives"), true);   // this game can show one
	Body->SetBoolField(TEXT("gloves"), true);   // and those
	Body->SetBoolField(TEXT("new_guns"), true);   // and knows the Desert Eagle and the Dragunov
	Body->SetBoolField(TEXT("back"), true);     // and brass that comes back
	Body->SetNumberField(TEXT("opened"), Packs.Opened);   // should the answer get lost, asking again gives the same one
	Ask(TEXT("POST"), TEXT("/v1/open"), Body, [this, Then = MoveTemp(Then)](int32 Code, const TSharedPtr<FJsonObject>& Said)
	{
		bOpening = false;
		const TSharedPtr<FJsonObject>* One = nullptr;
		if (Code != 200 || !Said->TryGetObjectField(TEXT("won"), One)) { Then(nullptr); return; }
		Learn(Said);
		FPrize Prize{ (*One)->GetStringField(TEXT("gun")), (*One)->GetStringField(TEXT("id")), (*One)->GetStringField(TEXT("name")), FMath::Min((int32)(*One)->GetNumberField(TEXT("rarity")), 4) };
		(*One)->TryGetNumberField(TEXT("brass"), Prize.Brass);
		UE_LOG(LogLevels, Log, TEXT("Pack: %s for %s, rarity %d, brass %d, %d left"), *Prize.Name, *Prize.Gun, Prize.Rarity, Prize.Brass, Packs.Have);
		Then(&Prize);
	});
}

void ULevelSubsystem::BuyPack(const FString& Crate, int32 Many, TFunction<void(bool)> Then)
{
	const FCrate* What = Packs.Crates.FindByPredicate([&Crate](const FCrate& Each) { return Each.Id == Crate; });
	if (bOpening) return;
	if (Token.IsEmpty() || What == nullptr) { Then(false); return; }
	bOpening = true;
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("crate"), Crate);
	Body->SetNumberField(TEXT("many"), Many);
	Body->SetNumberField(TEXT("price"), What->Price);      // as it was shown: the server refuses if it is another by now
	Body->SetNumberField(TEXT("bought"), Packs.Bought);    // should the answer get lost, asking again does not cost twice
	Ask(TEXT("POST"), TEXT("/v1/buy"), Body, [this, Then = MoveTemp(Then)](int32 Code, const TSharedPtr<FJsonObject>& Said)
	{
		bOpening = false;
		if (Code == 200) Learn(Said);
		else Refresh();   // what was on the screen is not how it is
		UE_LOG(LogLevels, Log, TEXT("Pack bought: %d, brass %d, packs %d"), Code, Packs.Coins, Packs.Have);
		Then(Code == 200);
	});
}

bool ULevelSubsystem::IsOpen(const FString& Gun, const FString& Id) const
{
#if !UE_BUILD_SHIPPING
	static const bool bAll = FParse::Param(FCommandLine::Get(), TEXT("LevelsAll"));   // to try everything out
	if (bAll) return true;
#endif
	return OpenedBy(Gun, Guns.FindRef(Gun)).ContainsByPredicate([&Id](const FOpened& Each) { return Each.Id == Id; });
}

bool ULevelSubsystem::IsFree(const FString& Gun, const FString& Id) const
{
	return OpenedBy(Gun, FGunState()).ContainsByPredicate([&Id](const FOpened& Each) { return Each.Id == Id; });
}

ULevelSubsystem::EOwns ULevelSubsystem::Owns(const FString& Player, const FString& Gun, const FString& Id)
{
#if !UE_BUILD_SHIPPING
	static const bool bAll = FParse::Param(FCommandLine::Get(), TEXT("LevelsAll"));
	if (bAll) return EOwns::Yes;
#endif
	const TMap<FString, FGunState>* Theirs = Others.Find(Player);
	if (Theirs && OpenedBy(Gun, Theirs->FindRef(Gun)).ContainsByPredicate([&Id](const FOpened& Each) { return Each.Id == Id; })) return EOwns::Yes;
	if (IsFree(Gun, Id)) return EOwns::Yes;
	bWantOthers = true;
	if (bool bBefore = false; Wanted.Add(Player + TEXT("|") + Gun + TEXT("|") + Id, &bBefore), !bBefore)   // somebody new, or something else on their gun: soon
	{
		OthersWait = 2.;
		NextOthers = FMath::Min(NextOthers, FMath::Max(FPlatformTime::Seconds() + 0.3, LastOthers + 2.));
	}
	return Theirs ? EOwns::No : EOwns::Unknown;
}

void ULevelSubsystem::AskOthers()
{
	const double Time = FPlatformTime::Seconds();
	if (!bWantOthers || bAskingOthers || !bIn || Match.IsEmpty() || Token.IsEmpty() || Table.Num() == 0 || Time < NextOthers) return;
	bWantOthers = false;
	bAskingOthers = true;
	LastOthers = Time;
	NextOthers = Time + OthersWait;   // a match that has just been settled can still open something, so it is asked again, less and less often
	OthersWait = FMath::Min(OthersWait * 2., 60.);
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("match"), Match);
	Ask(TEXT("POST"), TEXT("/v1/guns"), Body, [this, Of = Watched](int32 Code, const TSharedPtr<FJsonObject>& Said)
	{
		bAskingOthers = false;
		const TSharedPtr<FJsonObject>* Players = nullptr;
		if (Watched != Of || !Watched.IsValid()) return;
		if (Code != 200 || !Said->TryGetObjectField(TEXT("players"), Players)) { bWantOthers = true; return; }
		for (const auto& Each : (*Players)->Values)
		{
			const TSharedPtr<FJsonObject>* Theirs = nullptr;
			if (Each.Value.IsValid() && Each.Value->TryGetObject(Theirs)) Others.Add(FString(Each.Key), ReadGuns(*Theirs));
		}
		UE_LOG(LogLevels, Log, TEXT("What %d players have opened"), Others.Num());
		for (TActorIterator<AWeapon> It(Watched.Get()); It; ++It) It->CamoAnswered();
	});
}

TArray<TSharedPtr<FJsonValue>> ULevelSubsystem::Here(UWorld* World) const
{
	TArray<TSharedPtr<FJsonValue>> Out;
	if (const AGameStateBase* State = World->GetGameState()) for (const APlayerState* Each : State->PlayerArray)
		if (const FString Id = Each && !Each->IsABot() ? IdOf(Each) : FString(); !Id.IsEmpty()) Out.Add(MakeShared<FJsonValueString>(Id));
	return Out;
}

TArray<FOpened> ULevelSubsystem::OpenedBy(const FString& Gun, const FGunState& Has) const
{
	TArray<FOpened> Open;
	const TArray<FUnlock>* List = Table.Find(Gun);
	if (List == nullptr) return Open;
	bool bAllCamos = true;
	for (const FUnlock& Each : *List)
	{
		if (Each.By >= FUnlock::All) continue;
		const bool bOpen = Has.Done(Each.By) + 1e-6 >= Each.Need;
		if (bOpen) Open.Add(Each);
		else if (Each.bCamo) bAllCamos = false;
	}
	if (bAllCamos) for (const FUnlock& Each : *List) if (Each.By == FUnlock::All) Open.Add(Each);
	for (const FUnlock& Each : *List) if (Each.By == FUnlock::Pack && Has.Won.Contains(Each.Id)) Open.Add(Each);
	return Open;
}

void ULevelSubsystem::LookForUnlocks(UWorld* World)
{
	const double Time = FPlatformTime::Seconds();
	if (!bIn || bSettled || Time < NextLook) return;
	NextLook = Time + 0.25;
	const APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController(World);
	const AShooterPlayerState* Me = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	const AGameStateBase* State = World->GetGameState();
	if (Me == nullptr || State == nullptr) return;
	// What this match added so far, by gun
	TMap<uint8, FGunState> New;
	double Sum = 0.;
	if (const TMap<uint8, FGunTally>* Mine = Tally.Find(Me)) for (const TPair<uint8, FGunTally>& Each : *Mine) for (int32 i = 0; i < 5; ++i)
	{
		FGunState& Gun = New.FindOrAdd(Each.Key);
		Gun.Kills += Each.Value.Kills[i] * Worth[i];
		Gun.Heads += Each.Value.Heads[i] * Worth[i];
		Sum += Each.Value.Kills[i] * 1000.;
	}
	for (const FGunDamage& Each : Me->GetGunDamage())
	{
		New.FindOrAdd(Each.Gun).Damage += Each.Amount * Worth[FMath::Min<uint8>(Each.Worth, 4)];
		Sum += Each.Amount;
	}
	if (Sum == Looked) return;
	Looked = Sum;
	int32 People = 0;
	for (const APlayerState* Each : State->PlayerArray) People += Each && !Each->IsOnlyASpectator() && !Each->IsABot();
	if ((People < 2 ? LeftBots : LeftToday) <= 0) return;
	for (const TPair<uint8, FGunState>& Each : New)
	{
		const FString Gun = LevelGuns::Key((ELevelGun)Each.Key);
		Gained.Add(Gun, Each.Value);
		const FGunState Had = Guns.FindRef(Gun);
		const FGunState Has{ Had.Xp, Had.Kills + Each.Value.Kills, Had.Heads + Each.Value.Heads, Had.Damage + Each.Value.Damage, Had.Won };
		const TArray<FOpened> Before = OpenedBy(Gun, Had);
		for (const FOpened& What : OpenedBy(Gun, Has))
		{
			const FString Tag = Gun + TEXT("/") + What.Id;
			if (Told.Contains(Tag) || Before.ContainsByPredicate([&What](const FOpened& Old) { return Old.Id == What.Id; })) continue;
			Told.Add(Tag);
			ShowUnlock(Gun, What);
		}
	}
}

double ULevelSubsystem::GainedFor(const FString& Kind, const AShooterPlayerState* Me, const FString& Mode) const
{
	const TMap<uint8, FGunTally>* Mine = Tally.Find(Me);
	const FKillsHow Way = Ways.FindRef(Me);
	auto Sum = [](const int32 (&By)[5]) { return By[0] + By[1] + By[2] + By[3] + By[4]; };
	auto Count = [&](const FString& What) -> double
	{
		FString Gun, Of;
		const bool bGun = What.Split(TEXT("."), &Gun, &Of);
		if (!bGun) Of = What;
		if (Of == TEXT("kills") || Of == TEXT("heads") || Of == TEXT("damage") || Of == TEXT("guns"))
		{
			double Total = 0.;
			if (Of == TEXT("damage")) { for (const FGunDamage& Each : Me->GetGunDamage()) if (!bGun || Gun == LevelGuns::Key((ELevelGun)Each.Gun)) Total += Each.Amount; }
			else if (Mine) for (const TPair<uint8, FGunTally>& Each : *Mine)
			{
				if (bGun && Gun != LevelGuns::Key((ELevelGun)Each.Key)) continue;
				const int32 Kills = Sum(Each.Value.Kills);
				Total += Of == TEXT("kills") ? Kills : Of == TEXT("heads") ? Sum(Each.Value.Heads) : Kills > 0 && (ELevelGun)Each.Key != ELevelGun::Other ? 1 : 0;
			}
			return Total;
		}
		if (Of == TEXT("assists")) return Me->GetAssists();
		if (Of == TEXT("streak")) return Way.Streak;
		if (Of == TEXT("plants")) return Me->Plants;
		if (Of == TEXT("defuses")) return Me->Defuses;
		for (int32 i = 0; i < UE_ARRAY_COUNT(Way.Times); ++i) if (Of == KillHow::Names[i]) return Way.Times[i];
		return 0.;   // known at the end only: matches, wins, minutes, XP
	};
	double Total = 0.;
	TArray<FString> Parts;
	(Kind.StartsWith(TEXT("best:")) ? Kind.RightChop(5) : Kind).ParseIntoArray(Parts, TEXT("+"));
	for (const FString& Part : Parts)
	{
		FString What = Part, Only;
		if (Part.Split(TEXT("@"), &What, &Only) && Only != Mode) continue;
		Total += Count(What);
	}
	return Total;
}

void ULevelSubsystem::LookForTasks(UWorld* World)
{
	const double Time = FPlatformTime::Seconds();
	if (!bIn || bReported || Time < NextTaskLook || Packs.Tasks.Num() == 0) return;
	NextTaskLook = Time + 0.5;
	const APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController(World);
	const AShooterPlayerState* Me = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	const AGameState* State = World->GetGameState<AGameState>();
	if (Me == nullptr || State == nullptr || State->GetMatchState() != MatchState::InProgress || (Packs.DayEnds > 0. && Time > Packs.DayEnds)) return;
	const FString Mode = ModeOf(World);
	TArray<int32> New;
	for (int32 i = 0; i < Packs.Tasks.Num(); ++i)
	{
		const FDayTask& Each = Packs.Tasks[i];
		if (Each.Done + 1e-3 >= Each.Need || TasksTold.Contains(i)) continue;
		const double Added = GainedFor(Each.Kind, Me, Mode);
		if ((Each.Kind.StartsWith(TEXT("best:")) ? FMath::Max(Each.Done, Added) : Each.Done + Added) + 1e-3 < Each.Need) continue;
		New.Add(i);
	}
	for (const int32 i : New)
	{
		TasksTold.Add(i);
		ShowTask(Packs.Tasks[i]);
	}
}

void ULevelSubsystem::ShowTask(const FDayTask& Task)
{
	UE_LOG(LogLevels, Log, TEXT("Task done: %s"), *Task.Name);
	if (Note == nullptr) Note = CreateWidget<UUnlockNote>(GetGameInstance());
	if (Note == nullptr) return;
	Note->ShowTask(Task.Name, FString::Printf(TEXT("+%d BRASS"), Task.Coins));
	if (!Note->IsInViewport()) Note->AddToViewport(40);
}

void ULevelSubsystem::ShowUnlock(const FString& Gun, const FOpened& What)
{
	UE_LOG(LogLevels, Log, TEXT("Unlocked %s for %s"), *What.Name, *LevelGuns::Label(Gun));
	if (Note == nullptr) Note = CreateWidget<UUnlockNote>(GetGameInstance());
	if (Note == nullptr) return;
	// The last four camos of a gun are the long way: they sound like it
	int32 Later = 0;
	bool bSeen = false;
	for (const FUnlock& Each : GetTable(Gun))
	{
		if (!Each.bCamo || Each.By == FUnlock::Pack) continue;
		if (bSeen) ++Later;
		bSeen |= Each.Id == What.Id;
	}
	Note->Show(Gun, What, What.bCamo && bSeen && Later < 4);
	if (!Note->IsInViewport()) Note->AddToViewport(40);
}

// ------------------------------------------------------------ the screen

void ULevelSubsystem::ShowWidget(UWorld* World)
{
	if (Note && Note->IsInViewport() && !Note->WantsScreen()) Note->RemoveFromParent();
	APlayerController* PC = World ? GetGameInstance()->GetFirstLocalPlayerController(World) : nullptr;
	if (PC == nullptr || !PC->IsLocalController() || !Now.bKnown) return;
	if (Widget == nullptr) Widget = CreateWidget<ULevelWidget>(GetGameInstance());
	if (Widget == nullptr) return;
	Widget->SetInMenu(UGameplayStatics::GetCurrentLevelName(World, true) == Levels::Menu, Now);
	const bool bShow = Widget->WantsScreen() && !bPageOpen;
	if (bShow && !Widget->IsInViewport()) Widget->AddToViewport(60);
	else if (!bShow && Widget->IsInViewport()) Widget->RemoveFromParent();
}
