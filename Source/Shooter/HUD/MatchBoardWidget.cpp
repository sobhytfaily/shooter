#include "MatchBoardWidget.h"
#include "HudPaint.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"

void UMatchBoardWidget::Open()
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
	OpenTime = FPlatformTime::Seconds();
}

void UMatchBoardWidget::ShowResult(EMatchOutcome InOutcome, const FString& InWinner)
{
	bResult = true;
	Outcome = InOutcome;
	Winner = InWinner;
	Open();
}

FString UMatchBoardWidget::ModeName(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	const FString Class = GS && GS->GameModeClass ? GS->GameModeClass->GetName() : FString();
	if (Class.Contains(TEXT("Search"))) return TEXT("SEARCH AND DESTROY");
	if (Class.Contains(TEXT("CTF")) || Class.Contains(TEXT("Flag"))) return TEXT("CAPTURE THE FLAG");
	return Class.Contains(TEXT("Team")) ? TEXT("TEAM DEATHMATCH") : TEXT("FREE FOR ALL");
}

int32 UMatchBoardWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 L = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled) + 1;
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const AShooterGameState* GS = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	if (PC == nullptr || GS == nullptr || !FSlateApplication::IsInitialized()) return L;
	using namespace HudColor;
	FHudPaint P(AllottedGeometry, OutDrawElements, BaseFont, bHasFont);
	const FVector2f S = FVector2f(AllottedGeometry.GetLocalSize());
	const float Age = float(FPlatformTime::Seconds() - OpenTime);
	auto Enter = [Age](float Delay, float Length) { const float T = FMath::Clamp((Age - Delay) / Length, 0.f, 1.f); return 1.f - FMath::Cube(1.f - T); };

	TArray<const AShooterPlayerState*> All;
	for (const APlayerState* PS : GS->PlayerArray)
	{
		const AShooterPlayerState* Each = Cast<AShooterPlayerState>(PS);
		if (Each && !Each->IsOnlyASpectator()) All.Add(Each);
	}
	All.Sort([](const AShooterPlayerState& A, const AShooterPlayerState& B) { return A.GetScore() != B.GetScore() ? A.GetScore() > B.GetScore() : A.GetDeaths() < B.GetDeaths(); });
	const AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>();
	const bool bTeams = PC->IsTeamMatch();

	// ---- background ----
	P.Alpha = Enter(0.f, bResult ? 0.5f : 0.12f);
	P.Box(L, FVector2f::ZeroVector, S, FLinearColor(0.f, 0.f, 0.f, bResult ? 0.74f : 0.5f));

	const float W = FMath::Min(S.X - 60.f, bTeams ? 1240.f : 900.f), X0 = (S.X - W) * 0.5f;
	const float RowH = 38.f, RowStep = 41.f;
	int32 Rows = All.Num();
	if (bTeams)
	{
		int32 Green = 0, Grey = 0;
		for (const AShooterPlayerState* Each : All) (Each->GetTeam() == ETeam::ET_GreenTeam ? Green : Grey)++;
		Rows = FMath::Max(Green, Grey);
	}
	const float TableH = (bTeams ? 128.f : 92.f) + Rows * RowStep;
	const float HeadH = bResult ? 220.f : 0.f;
	float Y = FMath::Max(bResult ? 40.f : 70.f, (S.Y - TableH - HeadH) * 0.42f);

	// ---- the result ----
	if (bResult)
	{
		const FLinearColor C = Outcome == EMatchOutcome::Won ? Amber : Outcome == EMatchOutcome::Lost ? Red : White;
		const TCHAR* Word = Outcome == EMatchOutcome::Won ? TEXT("VICTORY") : Outcome == EMatchOutcome::Lost ? TEXT("DEFEAT") : Outcome == EMatchOutcome::Draw ? TEXT("DRAW") : TEXT("MATCH OVER");
		const float Land = Enter(0.1f, 0.35f);
		P.Alpha = Land;
		// Light band behind the word, opening from the middle
		const float Band = S.X * Enter(0.05f, 0.5f);
		P.Fade(L, FVector2f((S.X - Band) * 0.5f, Y - 4.f), FVector2f(Band, 118.f), C, { 0.f, 0.05f, 0.2f, 0.05f, 0.f });
		P.Text(L + 2, FVector2f(S.X * 0.5f, Y + 55.f), Word, P.Font(FMath::RoundToInt(FMath::Lerp(112.f, 66.f, Land))), C, 0.5f, 0.5f);
		const float LineW = 320.f * Enter(0.35f, 0.4f);
		P.Box(L + 2, FVector2f(S.X * 0.5f - LineW * 0.5f, Y + 113.f), FVector2f(LineW, 3.f), C);

		P.Alpha = Enter(0.45f, 0.35f);
		FString Line = Winner.ToUpper();
		if (Outcome == EMatchOutcome::Lost && !bTeams && Mine)
		{
			const int32 Place = FMath::Max(1, All.Find(Mine) + 1);   // as in the table below
			Line += FString::Printf(TEXT("     YOU FINISHED %d%s"), Place, Place % 10 == 1 && Place != 11 ? TEXT("ST") : Place % 10 == 2 && Place != 12 ? TEXT("ND") : Place % 10 == 3 && Place != 13 ? TEXT("RD") : TEXT("TH"));
		}
		P.Text(L + 2, FVector2f(S.X * 0.5f, Y + 144.f), Line, FHudPaint::Plain(18), White, 0.5f, 0.5f);
		Y += HeadH - 24.f;
	}

	// ---- header ----
	const float Start = bResult ? 0.7f : 0.f;
	P.Alpha = Enter(Start, 0.18f);
	const int32 Left = FMath::Max(0, FMath::CeilToInt(PC->GetPhaseTimeLeft()));
	P.Text(L + 1, FVector2f(X0 + 4.f, Y + 16.f), ModeName(this), P.Font(20), White, 0.f, 0.5f);
	P.Text(L + 1, FVector2f(X0 + W - 4.f, Y + 16.f), FString::Printf(TEXT("%02d:%02d"), Left / 60, Left % 60), P.Font(20), Amber, 1.f, 0.5f);
	P.Text(L + 1, FVector2f(X0 + W - 4.f - P.Measure(TEXT("00:00"), P.Font(20)).X - 24.f, Y + 17.f), bResult ? TEXT("NEXT MATCH IN") : TEXT("TIME LEFT"), FHudPaint::Plain(10), Muted, 1.f, 0.5f);
	// The host of a private match reads the code to friends from here
	const UMultiplayerSessionsSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr;
	const FString Code = Sessions ? Sessions->GetHostedCode() : FString();
	if (!Code.IsEmpty()) P.Text(L + 1, FVector2f(X0 + W * 0.5f, Y + 17.f), TEXT("PRIVATE MATCH     CODE  ") + Code, FHudPaint::Plain(13), Amber, 0.5f, 0.5f);
	P.Box(L + 1, FVector2f(X0, Y + 38.f), FVector2f(W * Enter(Start, 0.3f), 2.f), Amber);
	Y += 48.f;

	auto Table = [&](const TArray<const AShooterPlayerState*>& List, float X, float TW, const FLinearColor& Tone, float Top)
	{
		const bool bNarrow = TW < 700.f;
		const float Step = bNarrow ? 72.f : 92.f;
		const float PingR = X + TW - 16.f, KdR = PingR - (bNarrow ? 84.f : 108.f), DamageR = KdR - Step, DeathR = DamageR - Step, KillR = DeathR - Step;
		const FSlateFontInfo Head = FHudPaint::Plain(9);
		P.Alpha = Enter(Start, 0.2f);
		P.Text(L + 2, FVector2f(X + 58.f, Top + 14.f), TEXT("PLAYER"), Head, Muted, 0.f, 0.5f);
		for (const TPair<float, const TCHAR*>& Col : { TPair<float, const TCHAR*>(KillR, TEXT("KILLS")), TPair<float, const TCHAR*>(DeathR, TEXT("DEATHS")), TPair<float, const TCHAR*>(DamageR, TEXT("DAMAGE")), TPair<float, const TCHAR*>(KdR, TEXT("K/D")), TPair<float, const TCHAR*>(PingR, TEXT("PING")) })
		{
			P.Text(L + 2, FVector2f(Col.Key, Top + 14.f), Col.Value, Head, Muted, 1.f, 0.5f);
		}
		Top += 28.f;
		for (int32 i = 0; i < List.Num(); ++i)
		{
			const AShooterPlayerState* Each = List[i];
			const float In = Enter(Start + 0.04f + i * 0.025f, 0.2f);
			P.Alpha = In;
			const FVector2f At(X + (1.f - In) * -18.f, Top + i * RowStep);
			const bool bMe = Each == Mine;
			const int32 Kills = FMath::RoundToInt(Each->GetScore()), Deaths = Each->GetDeaths();
			P.Box(L + 1, At, FVector2f(TW, RowH), bMe ? Amber * FLinearColor(1.f, 1.f, 1.f, 0.20f) : FLinearColor(0.05f, 0.05f, 0.065f, i % 2 ? 0.72f : 0.86f), FHudPaint::Round());
			P.Box(L + 2, At, FVector2f(3.f, RowH), bMe ? Amber : Tone * FLinearColor(1.f, 1.f, 1.f, 0.8f));
			const float MidY = At.Y + RowH * 0.5f;

			// Place: medals for the first three once there is something to win
			static const FLinearColor Medals[] = { FLinearColor(1.f, 0.72f, 0.16f), FLinearColor(0.72f, 0.76f, 0.82f), FLinearColor(0.72f, 0.42f, 0.22f) };
			if (i < 3 && Kills > 0)
			{
				P.Box(L + 2, FVector2f(At.X + 18.f, MidY - 11.f), FVector2f(22.f), Medals[i], FHudPaint::Disc());
				P.Text(L + 3, FVector2f(At.X + 29.f, MidY), FString::FromInt(i + 1), FHudPaint::Plain(11), FLinearColor(0.05f, 0.04f, 0.03f), 0.5f, 0.5f);
			}
			else P.Text(L + 3, FVector2f(At.X + 29.f, MidY), FString::FromInt(i + 1), FHudPaint::Plain(11), Muted, 0.5f, 0.5f);

			// Name, cut to what fits
			const FSlateFontInfo NameFont = FHudPaint::Plain(14);
			FString Name = Each->GetPlayerName();
			const bool bBot = Each->IsABot();
			const float Room = KillR - 60.f - (At.X + 58.f) - (bBot || bMe ? 44.f : 0.f);
			if (P.Measure(Name, NameFont).X > Room)
			{
				while (Name.Len() > 1 && P.Measure(Name + TEXT(".."), NameFont).X > Room) Name.LeftChopInline(1);
				Name += TEXT("..");
			}
			const float NameW = P.Text(L + 3, FVector2f(At.X + 58.f, MidY), Name, NameFont, bMe ? Amber : White, 0.f, 0.5f).X;
			if (bBot || bMe)
			{
				const FVector2f Tag(At.X + 58.f + NameW + 9.f, MidY - 8.f);
				P.Box(L + 2, Tag, FVector2f(32.f, 16.f), bMe ? Amber : FLinearColor(1.f, 1.f, 1.f, 0.12f), FHudPaint::Round());
				P.Text(L + 3, Tag + FVector2f(16.f, 8.f), bMe ? TEXT("YOU") : TEXT("BOT"), FHudPaint::Plain(8), bMe ? FLinearColor(0.05f, 0.04f, 0.03f) : Muted, 0.5f, 0.5f);
			}

			const FSlateFontInfo NumFont = FHudPaint::Plain(14);
			P.Text(L + 3, FVector2f(KillR, MidY), FString::FromInt(Kills), NumFont, White, 1.f, 0.5f);
			P.Text(L + 3, FVector2f(DeathR, MidY), FString::FromInt(Deaths), NumFont, Muted, 1.f, 0.5f);
			P.Text(L + 3, FVector2f(DamageR, MidY), FString::FromInt(Each->GetDamageDealt()), NumFont, Muted, 1.f, 0.5f);
			P.Text(L + 3, FVector2f(KdR, MidY), FString::Printf(TEXT("%.1f"), Kills / float(FMath::Max(Deaths, 1))), NumFont, Muted, 1.f, 0.5f);

			// Connection: bars and the number
			const float Ping = Each->GetPingInMilliseconds();
			if (bBot || GetWorld()->GetNetMode() == NM_Standalone || (Ping < 1.f && !Each->bIsHost)) P.Text(L + 3, FVector2f(PingR, MidY), TEXT("-"), NumFont, Muted, 1.f, 0.5f);
			else if (Each->bIsHost) P.Text(L + 3, FVector2f(PingR, MidY), TEXT("HOST"), FHudPaint::Plain(10), Muted, 1.f, 0.5f);
			else
			{
				const int32 Bars = Ping < 50.f ? 4 : Ping < 90.f ? 3 : Ping < 150.f ? 2 : 1;
				const FLinearColor C = Bars >= 3 ? TeamGreen : Bars == 2 ? Amber : Red;
				const float TextW = P.Text(L + 3, FVector2f(PingR, MidY), FString::FromInt(FMath::RoundToInt(Ping)), FHudPaint::Plain(12), C, 1.f, 0.5f).X;
				for (int32 b = 0; b < 4; ++b)
				{
					const float BH = 4.f + b * 3.f;
					P.Box(L + 3, FVector2f(PingR - TextW - 28.f + b * 5.f, MidY + 6.5f - BH), FVector2f(3.f, BH), b < Bars ? C : FLinearColor(1.f, 1.f, 1.f, 0.15f));
				}
			}
		}
	};

	if (!bTeams)
	{
		Table(All, X0, W, Muted, Y);
		return L + 4;
	}
	const float Gap = 16.f, TW = (W - Gap) * 0.5f;
	const int32 Scores[2] = { FMath::RoundToInt(GS->GreenTeamScore), FMath::RoundToInt(GS->GreyTeamScore) };
	for (int32 t = 0; t < 2; ++t)
	{
		const ETeam Team = t == 0 ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam;
		const FLinearColor C = HudColor::Team(Team);
		const float X = X0 + t * (TW + Gap);
		P.Alpha = Enter(Start, 0.2f);
		P.Box(L + 1, FVector2f(X, Y), FVector2f(TW, 46.f), FLinearColor(0.04f, 0.04f, 0.055f, 0.85f), FHudPaint::Round());
		P.Fade(L + 2, FVector2f(X, Y), FVector2f(TW, 46.f), C, { 0.34f, 0.1f, 0.f, 0.f });
		P.Text(L + 3, FVector2f(X + 18.f, Y + 23.f), t == 0 ? TEXT("GREEN TEAM") : TEXT("GREY TEAM"), P.Font(16), C, 0.f, 0.5f);
		P.Text(L + 3, FVector2f(X + TW - 16.f, Y + 23.f), FString::FromInt(Scores[t]), P.Font(24), Scores[t] >= Scores[1 - t] ? White : Muted, 1.f, 0.5f);
		Table(All.FilterByPredicate([Team](const AShooterPlayerState* Each) { return (Each->GetTeam() == ETeam::ET_GreenTeam) == (Team == ETeam::ET_GreenTeam); }), X, TW, C, Y + 50.f);
	}
	return L + 4;
}
