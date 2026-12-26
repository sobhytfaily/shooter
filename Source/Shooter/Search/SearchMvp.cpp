#include "SearchMvp.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"

FString FSearchMvp::Words() const
{
	if (Reason == EMvpReason::Defused) return TEXT("defused the bomb");
	if (Reason == EMvpReason::Planted) return TEXT("planted the bomb");
	TArray<FString> Parts;
	if (Kills) Parts.Add(FString::Printf(TEXT("%d %s"), Kills, Kills == 1 ? TEXT("kill") : TEXT("kills")));
	else if (Assists) Parts.Add(FString::Printf(TEXT("%d %s"), Assists, Assists == 1 ? TEXT("assist") : TEXT("assists")));
	if (Damage) Parts.Add(FString::Printf(TEXT("%d damage"), Damage));
	return FString::Join(Parts, TEXT(", "));
}

static float FightPoints(const FMvpTally& T)
{
	return T.Kills * MvpWorth::Kill + T.Damage * MvpWorth::Damage + T.Assists * MvpWorth::Assist;
}

static float PlantPoints(const FMvpTally& T, bool bBlast)
{
	return T.bPlanted ? MvpWorth::Plant + (bBlast ? MvpWorth::Blast : 0.f) : 0.f;
}

float FMvpTally::Points(bool bBlast) const
{
	return FightPoints(*this) + PlantPoints(*this, bBlast) + (bDefused ? MvpWorth::Defuse : 0.f) + MateKills * MvpWorth::MateKill + MateDamage * MvpWorth::MateDamage;
}

/** Null when nothing counts now */
static FMvpTally* MvpTallyOf(AShooterPlayerState* Who, bool bGood = true)
{
	const UWorld* World = Who && Who->HasAuthority() ? Who->GetWorld() : nullptr;
	const AShooterGameState* GS = World ? World->GetGameState<AShooterGameState>() : nullptr;
	if (GS == nullptr || (GS->Search.Phase != ESearchPhase::Live && GS->Search.Phase != ESearchPhase::Planted)) return nullptr;
	if (bGood && Who->Mvp.FirstAct == 0.0) Who->Mvp.FirstAct = World->GetTimeSeconds();
	return &Who->Mvp;
}

void SearchMvp::Hurt(AShooterPlayerState* By, const AShooterPlayerState* Whom, float Health)
{
	if (By == nullptr || Whom == nullptr || By == Whom || Health <= 0.f) return;
	const bool bMate = By->IsMateOf(Whom);
	FMvpTally* T = MvpTallyOf(By, !bMate);
	if (T == nullptr) return;
	const AShooterCharacter* Body = Whom->GetPawn<AShooterCharacter>();
	float& Taken = T->Taken.FindOrAdd(Whom);
	const float New = FMath::Clamp((Body ? Body->getMaxHealth() : 100.f) - Taken, 0.f, Health);
	Taken += New;
	(bMate ? T->MateDamage : T->Damage) += New;
}

void SearchMvp::Kill(AShooterPlayerState* By, const AShooterPlayerState* Whom)
{
	if (By == nullptr || Whom == nullptr || By == Whom) return;
	const bool bMate = By->IsMateOf(Whom);
	if (FMvpTally* T = MvpTallyOf(By, !bMate)) ++(bMate ? T->MateKills : T->Kills);
}

void SearchMvp::Assist(AShooterPlayerState* By) { if (FMvpTally* T = MvpTallyOf(By)) ++T->Assists; }
void SearchMvp::Planted(AShooterPlayerState* By) { if (FMvpTally* T = MvpTallyOf(By)) T->bPlanted = true; }
void SearchMvp::Defused(AShooterPlayerState* By) { if (FMvpTally* T = MvpTallyOf(By)) T->bDefused = true; }

static TArray<AShooterPlayerState*> MvpPlayers(const AShooterGameState& GS)
{
	TArray<AShooterPlayerState*> All;
	for (APlayerState* Each : GS.PlayerArray)
	{
		AShooterPlayerState* Who = Cast<AShooterPlayerState>(Each);
		if (Who && !Who->IsInactive() && !Who->IsOnlyASpectator()) All.Add(Who);
	}
	return All;
}

void SearchMvp::StartRound(AShooterGameState& GS, bool bFirst)
{
	GS.RoundMvp = FSearchMvp();
	if (bFirst) GS.MatchMvp = FSearchMvp();
	for (AShooterPlayerState* Who : MvpPlayers(GS))
	{
		Who->Mvp.NewRound();
		if (!bFirst) continue;
		Who->Mvp.Match = 0.f;
		Who->MvpStars = 0;
	}
}

void SearchMvp::EndRound(AShooterGameState& GS, ETeam Winner, bool bBlast)
{
	AShooterPlayerState* Best = nullptr;
	float Most = 0.f;   // nobody who did nothing
	for (AShooterPlayerState* Who : MvpPlayers(GS))
	{
		const FMvpTally& T = Who->Mvp;
		const float Points = T.Points(bBlast);
		Who->Mvp.Match += Points;
#if !UE_BUILD_SHIPPING
		UE_LOG(LogTemp, Log, TEXT("[Mvp] round %d %s %s points %.1f kills %d assists %d damage %.1f plant %d blast %d defuse %d matekills %d matedamage %.1f match %.1f | board kills %d assists %d damage %d plants %d defuses %d lost %d"), GS.Search.Round, Who->GetTeam() == Winner ? TEXT("won ") : TEXT("lost"), *Who->GetPlayerName().Replace(TEXT(" "), TEXT("_")),
			Points, T.Kills, T.Assists, T.Damage, T.bPlanted, T.bPlanted && bBlast, T.bDefused, T.MateKills, T.MateDamage, T.Match, FMath::RoundToInt(Who->GetScore()), Who->GetAssists(), Who->GetDamageDealt(), Who->Plants, Who->Defuses, Who->GetKillsMade() - FMath::RoundToInt(Who->GetScore()));
#endif
		if (Who->GetTeam() != Winner || Points <= 0.f || Points < Most) continue;
		if (Best && Points == Most && (T.Damage < Best->Mvp.Damage || (T.Damage == Best->Mvp.Damage && T.FirstAct >= Best->Mvp.FirstAct))) continue;
		Best = Who;
		Most = Points;
	}
	GS.RoundMvp = FSearchMvp();
	if (Best)
	{
		const FMvpTally& T = Best->Mvp;
		Best->MvpStars = FMath::Min(Best->MvpStars + 1, 255);
		Best->ForceNetUpdate();
		FSearchMvp& Out = GS.RoundMvp;
		Out.Who = Best;
		Out.Name = Best->GetPlayerName();
		Out.Kills = FMath::Min(T.Kills, 255);
		Out.Assists = FMath::Min(T.Assists, 255);
		Out.Damage = FMath::Min(FMath::RoundToInt(T.Damage), 65535);
		Out.Stars = Best->MvpStars;
		Out.Plants = T.bPlanted;
		Out.Defuses = T.bDefused;
		const float Fight = FightPoints(T), Plant = PlantPoints(T, bBlast);
		Out.Reason = T.bDefused ? EMvpReason::Defused : Plant > Fight ? EMvpReason::Planted : EMvpReason::Fight;
	}
	UE_LOG(LogTemp, Log, TEXT("[Mvp] round %d: %s, %s (%.1f)"), GS.Search.Round, Best ? *GS.RoundMvp.Name : TEXT("nobody"), *GS.RoundMvp.Words(), Most);
}

void SearchMvp::EndMatch(AShooterGameState& GS)
{
	const ETeam Winner = GS.GreenTeamScore > GS.GreyTeamScore ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam;
	const AShooterPlayerState* Best = nullptr;
	for (const AShooterPlayerState* Who : MvpPlayers(GS))
	{
		if (Who->GetTeam() != Winner || Who->Mvp.Match <= 0.f) continue;
		if (Best)
		{
			if (Who->Mvp.Match < Best->Mvp.Match) continue;
			if (Who->Mvp.Match == Best->Mvp.Match && (Who->MvpStars < Best->MvpStars || (Who->MvpStars == Best->MvpStars && Who->GetDamageDealt() <= Best->GetDamageDealt()))) continue;
		}
		Best = Who;
	}
	GS.MatchMvp = FSearchMvp();
	if (Best)
	{
		// The numbers of the leaderboard, which stands right under it
		FSearchMvp& Out = GS.MatchMvp;
		Out.Who = const_cast<AShooterPlayerState*>(Best);
		Out.Name = Best->GetPlayerName();
		Out.Kills = FMath::Clamp(FMath::RoundToInt(Best->GetScore()), 0, 255);
		Out.Assists = FMath::Min(Best->GetAssists(), 255);
		Out.Damage = FMath::Min(Best->GetDamageDealt(), 65535);
		Out.Stars = Best->MvpStars;
		Out.Plants = Best->Plants;
		Out.Defuses = Best->Defuses;
	}
	UE_LOG(LogTemp, Log, TEXT("[Mvp] match: %s, %s, %d stars (%.1f)"), Best ? *GS.MatchMvp.Name : TEXT("nobody"), *GS.MatchMvp.Words(), GS.MatchMvp.Stars, Best ? Best->Mvp.Match : 0.f);
}
