#include "MatchBoardWidget.h"
#include "Shooter/Search/PlayerPurse.h"
#include "HudPaint.h"
#include "MvpPaint.h"
#include "CharacterOverlay.h"
#include "MatchHudWidget.h"
#include "Shooter/ShooterHud.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "Misc/App.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Shooter/Chat/MatchChat.h"
#include "Shooter/Chat/VoiceSign.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/ShooterCharacter.h"

void UMatchBoardWidget::Open()
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
	OpenTime = FApp::GetCurrentTime();
	DownShown.Reset();
}

void UMatchBoardWidget::ShowResult(EMatchOutcome InOutcome, const FString& InWinner)
{
	SettleAt = IsInViewport() ? 1.0 : 0.0;   // whoever holds it open keeps it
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
	if (Class.Contains(TEXT("Range"))) return TEXT("SHOOTING RANGE");
	if (Class.Contains(TEXT("Search"))) return TEXT("SEARCH AND DESTROY");
	if (Class.Contains(TEXT("CTF")) || Class.Contains(TEXT("Flag"))) return TEXT("CAPTURE THE FLAG");
	return Class.Contains(TEXT("Team")) ? TEXT("TEAM DEATHMATCH") : TEXT("FREE FOR ALL");
}

TArray<const AShooterPlayerState*> UMatchBoardWidget::Sorted(const UWorld* World)
{
	TArray<const AShooterPlayerState*> All;
	const AGameStateBase* Everybody = World ? World->GetGameState() : nullptr;
	if (Everybody == nullptr) return All;
	for (const APlayerState* PS : Everybody->PlayerArray)
	{
		const AShooterPlayerState* Each = Cast<AShooterPlayerState>(PS);
		if (Each && !Each->IsOnlyASpectator()) All.Add(Each);
	}
	// Kills decide; only between equals the assists count, then the fewer deaths
	All.Sort([](const AShooterPlayerState& A, const AShooterPlayerState& B)
	{
		if (A.GetScore() != B.GetScore()) return A.GetScore() > B.GetScore();
		return A.GetAssists() != B.GetAssists() ? A.GetAssists() > B.GetAssists() : A.GetDeaths() < B.GetDeaths();
	});
	return All;
}

static uint64 BoardPaintedIn = 0;   // number of the frame, a slow one may take long
static float BoardRight = 0.f;
static float BoardAlpha = 0.f;
static uint64 MomentPaintedIn = 0;

bool UMatchBoardWidget::IsMoment()
{
	return MomentPaintedIn && GFrameCounter <= MomentPaintedIn + 2;
}

float UMatchBoardWidget::RightEdge()
{
	return GFrameCounter <= BoardPaintedIn + 2 ? BoardRight : 0.f;
}

float UMatchBoardWidget::Presence()
{
	return GFrameCounter <= BoardPaintedIn + 2 ? BoardAlpha : 0.f;
}

int32 UMatchBoardWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 L = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled) + 1;
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const AGameStateBase* Everybody = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	const AShooterGameState* GS = Cast<AShooterGameState>(Everybody);   // the shooting range has none
	if (PC == nullptr || Everybody == nullptr || !FSlateApplication::IsInitialized()) return L;
	using namespace HudColor;
	FHudPaint P(AllottedGeometry, OutDrawElements, BaseFont, bHasFont);
	const FVector2f S = FVector2f(AllottedGeometry.GetLocalSize());
	const float Age = float(FApp::GetCurrentTime() - OpenTime);
	auto Enter = [Age](float Delay, float Length) { const float T = FMath::Clamp((Age - Delay) / Length, 0.f, 1.f); return 1.f - FMath::Cube(1.f - T); };

	const TArray<const AShooterPlayerState*> All = Sorted(GetWorld());
	const AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>();
	const bool bTeams = GS && PC->IsTeamMatch();
	const UMatchChat* Chat = UMatchChat::Of(PC);
	const AShooterPlayerState* Chosen = Chat && Chat->IsChoosing() ? Chat->GetChosen() : nullptr;

	// After rounds: the result alone, then its best player, then the table
	constexpr float MvpAt = 1.25f, MvpStays = 4.2f;
	const bool bMvp = bResult && GS && GS->MatchMvp.IsSet(), bRounds = bResult && GS && GS->IsSearch();
	if (bRounds && SettleAt <= 0.0)
	{
		const bool bLate = Age > 0.5f && GS->Search.Phase == ESearchPhase::Done && Age + PC->GetPhaseTimeLeft() < MvpAt + MvpStays + 4.f;
		if (bLate || Age > MvpAt + (bMvp ? MvpStays : 0.f)) SettleAt = FApp::GetCurrentTime();
		else MomentPaintedIn = GFrameCounter;
	}
	const float Settling = !bRounds ? 1.f : SettleAt > 0.0 ? FMath::Clamp(float(FApp::GetCurrentTime() - SettleAt) / 0.65f, 0.f, 1.f) : 0.f;
	const float Settled = FMath::InterpEaseInOut(0.f, 1.f, Settling, 3.f);

	// ---- background ----
	P.Alpha = Enter(0.f, bResult ? 0.5f : 0.12f);
	P.Box(L, FVector2f::ZeroVector, S, FLinearColor(0.f, 0.f, 0.f, bResult ? FMath::Lerp(0.58f, 0.74f, Settled) : 0.5f));

	const float W = FMath::Min(S.X - 60.f, bTeams ? 1340.f : 940.f), X0 = (S.X - W) * 0.5f;
	BoardPaintedIn = GFrameCounter;
	BoardRight = X0 + W;
	BoardAlpha = FMath::Clamp(P.Alpha, 0.f, 1.f);
	int32 Rows = All.Num();
	if (bTeams)
	{
		int32 Green = 0, Grey = 0;
		for (const AShooterPlayerState* Each : All) (Each->GetTeam() == ETeam::ET_GreenTeam ? Green : Grey)++;
		Rows = FMath::Max(Green, Grey);
	}
	const float HeadH = bResult ? bMvp ? 254.f : 220.f : 0.f, Above = bTeams ? 128.f : 92.f;
	// Twenty names after a match: the rows move closer together so that the last one is still on the screen
	const float RowStep = FMath::Clamp((S.Y - HeadH - Above - (bResult ? 70.f : 110.f)) / FMath::Max(Rows, 1), 27.f, 41.f), RowH = RowStep - 3.f;
	const float TableH = Above + Rows * RowStep;
	float Y = FMath::Max(bResult ? 40.f : 70.f, (S.Y - TableH - HeadH) * 0.42f);

	// ---- the result ----
	const float Start = bRounds ? SettleAt > 0.0 ? float(SettleAt - OpenTime) + 0.3f : 1e6f : bResult ? 0.7f : 0.f;
	if (bResult)
	{
		const float Place = Y, Grow = FMath::Lerp(90.f / 66.f, 1.f, Settled);
		Y = FMath::Lerp(S.Y * 0.29f - 55.f * Grow, Place, Settled);
		const FLinearColor C = Outcome == EMatchOutcome::Won ? Amber : Outcome == EMatchOutcome::Lost ? Red : White;
		const TCHAR* Word = Outcome == EMatchOutcome::Won ? TEXT("VICTORY") : Outcome == EMatchOutcome::Lost ? TEXT("DEFEAT") : Outcome == EMatchOutcome::Draw ? TEXT("DRAW") : TEXT("MATCH OVER");
		const float Land = Enter(0.1f, 0.35f);
		P.Alpha = Land;
		// Light band behind the word, opening from the middle
		const float Band = S.X * Enter(0.05f, 0.5f);
		P.Fade(L, FVector2f((S.X - Band) * 0.5f, Y - 4.f * Grow), FVector2f(Band, 118.f * Grow), C, { 0.f, 0.05f, 0.2f, 0.05f, 0.f });
		// Grows without going from one size of letters to the next
		const FSlateFontInfo Letters = P.Font(Settling < 1.f ? 90 : 66);
		const FVector2f WordSize = P.Measure(Word, Letters);
		FSlateFontInfo Faded = Letters;
		Faded.OutlineSettings.OutlineColor.A *= Land;
		FSlateDrawElement::MakeText(OutDrawElements, L + 2, AllottedGeometry.ToPaintGeometry(WordSize, FSlateLayoutTransform(FVector2f(S.X * 0.5f, Y + 55.f * Grow) - WordSize * 0.5f),
			FSlateRenderTransform(66.f * Grow / Letters.Size * FMath::Lerp(1.7f, 1.f, Land)), FVector2f(0.5f, 0.5f)), Word, Faded, ESlateDrawEffect::None, P.A(C));
		const float LineW = 320.f * Enter(0.35f, 0.4f);
		P.Box(L + 2, FVector2f(S.X * 0.5f - LineW * 0.5f, Y + 113.f * Grow), FVector2f(LineW, 3.f), C);

		P.Alpha = Enter(0.45f, 0.35f);
		FString Line = Winner.ToUpper();
		if (Outcome == EMatchOutcome::Lost && !bTeams && Mine)
		{
			const int32 Rank = FMath::Max(1, All.Find(Mine) + 1);   // as in the table below
			Line += FString::Printf(TEXT("     YOU FINISHED %d%s"), Rank, Rank % 10 == 1 && Rank != 11 ? TEXT("ST") : Rank % 10 == 2 && Rank != 12 ? TEXT("ND") : Rank % 10 == 3 && Rank != 13 ? TEXT("RD") : TEXT("TH"));
		}
		P.Text(L + 2, FVector2f(S.X * 0.5f, Y + 114.f * Grow + 30.f), Line, FHudPaint::Plain(18), White, 0.5f, 0.5f);
		if (bMvp)
		{
			const bool bMe = Mine && GS->MatchMvp.Who == Mine;
			const AShooterHud* Hud = Cast<AShooterHud>(PC->GetHUD());
			const UMatchHudWidget* Faces = Hud && Hud->CharaterOverlay ? Hud->CharaterOverlay->GetMatchHud() : nullptr;
			const FTeamFace Face = Faces ? Faces->FaceOf(GS->GreenTeamScore > GS->GreyTeamScore ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam) : FTeamFace();
			MvpPaint::Card(P, L + 2, FVector2f(S.X * 0.5f, Y + 114.f * Grow + 148.f), GS->MatchMvp, Face, bMe, true, 1.f, Age - MvpAt, 1.f - FMath::Clamp(Settling * 2.2f, 0.f, 1.f));
			P.Alpha = Enter(Start, 0.4f);
			MvpPaint::Line(P, L + 2, FVector2f(S.X * 0.5f, Y + 114.f * Grow + 71.f), GS->MatchMvp, bMe);
		}
		if (Age <= Start) return L + 9;
		Y = Place + HeadH - 24.f + (bRounds ? 30.f * (1.f - Enter(Start, 0.5f)) : 0.f);
	}

	// ---- header ----
	P.Alpha = Enter(Start, 0.18f);
	const int32 Left = FMath::Max(0, FMath::CeilToInt(PC->GetPhaseTimeLeft()));
	P.Text(L + 1, FVector2f(X0 + 4.f, Y + 16.f), ModeName(this), P.Font(20), White, 0.f, 0.5f);
	if (!ARangeGameMode::Is(this))   // no end there
	{
		P.Text(L + 1, FVector2f(X0 + W - 4.f, Y + 16.f), FString::Printf(TEXT("%02d:%02d"), Left / 60, Left % 60), P.Font(20), Amber, 1.f, 0.5f);
		P.Text(L + 1, FVector2f(X0 + W - 4.f - P.Measure(TEXT("00:00"), P.Font(20)).X - 24.f, Y + 17.f), bResult ? TEXT("NEXT MATCH IN") : TEXT("TIME LEFT"), FHudPaint::Plain(10), Muted, 1.f, 0.5f);
	}
	// The host of a private match reads the password to friends from here
	const UMultiplayerSessionsSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr;
	const FString Code = Sessions ? Sessions->GetHostedCode() : FString();
	if (!Code.IsEmpty()) P.Text(L + 1, FVector2f(X0 + W * 0.5f, Y + 17.f), TEXT("PRIVATE MATCH     PASSWORD  ") + Code, FHudPaint::Plain(13), Amber, 0.5f, 0.5f);
	P.Box(L + 1, FVector2f(X0, Y + 38.f), FVector2f(W * Enter(Start, 0.3f), 2.f), Amber);
	Y += 48.f;

	auto Table = [&](const TArray<const AShooterPlayerState*>& List, float X, float TW, const FLinearColor& Tone, float Top)
	{
		const bool bNarrow = TW < 700.f;
		const bool bShop = !bResult && SearchShop::IsHere(GetWorld());   // one column more, a little closer together
		const float Step = bNarrow ? bShop ? 58.f : 67.f : 82.f;
		const float PingR = X + TW - 16.f, KdR = PingR - (bNarrow ? bShop ? 62.f : 70.f : 108.f), DamageR = KdR - Step, DeathR = DamageR - Step, AssistR = DeathR - Step, KillR = bTeams ? AssistR - Step : AssistR;   // no assists without teams
		// What the own team has to spend
		const UPlayerPurse* Purse = bShop && Mine && List.Num() && List[0]->GetTeam() == Mine->GetTeam() ? UPlayerPurse::Of(PC) : nullptr;
		const float MoneyR = KillR - (bNarrow ? 54.f : 82.f), NamesR = Purse ? MoneyR - 12.f : KillR;
		const FSlateFontInfo Head = FHudPaint::Plain(9);
		P.Alpha = Enter(Start, 0.2f);
		P.Text(L + 2, FVector2f(X + 58.f, Top + 14.f), TEXT("PLAYER"), Head, Muted, 0.f, 0.5f);
		for (const TPair<float, const TCHAR*>& Col : { TPair<float, const TCHAR*>(KillR, TEXT("KILLS")), TPair<float, const TCHAR*>(AssistR, TEXT("ASSISTS")), TPair<float, const TCHAR*>(DeathR, TEXT("DEATHS")), TPair<float, const TCHAR*>(DamageR, TEXT("DAMAGE")), TPair<float, const TCHAR*>(KdR, TEXT("K/D")), TPair<float, const TCHAR*>(PingR, TEXT("PING")) })
		{
			if (bTeams || FCString::Strcmp(Col.Value, TEXT("ASSISTS")) != 0) P.Text(L + 2, FVector2f(Col.Key, Top + 14.f), Col.Value, Head, Muted, 1.f, 0.5f);
		}
		if (Purse) P.Text(L + 2, FVector2f(MoneyR, Top + 14.f), TEXT("MONEY"), Head, Muted, 1.f, 0.5f);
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
			if (Each == Chosen) P.Box(L + 1, At, FVector2f(TW, RowH), FLinearColor(1.f, 1.f, 1.f, 0.10f), FHudPaint::Round());
			P.Box(L + 2, At, FVector2f(3.f, RowH), bMe ? Amber : Tone * FLinearColor(1.f, 1.f, 1.f, 0.8f));
			const float MidY = At.Y + RowH * 0.5f;

			// Dead: the row steps back and a small skull stands before the name, until they live again. Not in the result, there it says nothing
			const bool bDown = !bResult && Each->IsDown();
			float& Down = DownShown.FindOrAdd(Each, bDown ? 1.f : 0.f);
			Down = FMath::FInterpConstantTo(Down, bDown ? 1.f : 0.f, FMath::Min(float(FApp::GetDeltaTime()), 0.05f), 5.f);
			const float NameX = At.X + 58.f + 21.f * Down;
			if (Down > 0.f)
			{
				P.Alpha = In * 0.75f * Down;
				P.Skull(L + 3, FVector2f(At.X + 57.f, MidY - 7.f), 14.f, FLinearColor(0.95f, 0.42f, 0.40f));
			}
			P.Alpha = In * (1.f - 0.5f * Down);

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
			const int32 Stars = GS && GS->IsSearch() ? Each->MvpStars : 0;
			const float Room = NamesR - 48.f - (At.X + 58.f) - (bDown ? 21.f : 0.f) - (bBot || bMe ? 44.f : 0.f) - (bBot ? 0.f : 22.f) - (Stars ? MvpPaint::StarsRoom : 0.f);
			if (P.Measure(Name, NameFont).X > Room)
			{
				while (Name.Len() > 1 && P.Measure(Name + TEXT(".."), NameFont).X > Room) Name.LeftChopInline(1);
				Name += TEXT("..");
			}
			const float NameW = P.Text(L + 3, FVector2f(NameX, MidY), Name, NameFont, bMe ? Amber : White, 0.f, 0.5f).X;
			if (bBot || bMe)
			{
				const FVector2f Tag(NameX + NameW + 9.f, MidY - 8.f);
				P.Box(L + 2, Tag, FVector2f(32.f, 16.f), bMe ? Amber : FLinearColor(1.f, 1.f, 1.f, 0.12f), FHudPaint::Round());
				P.Text(L + 3, Tag + FVector2f(16.f, 8.f), bMe ? TEXT("YOU") : TEXT("BOT"), FHudPaint::Plain(8), bMe ? FLinearColor(0.05f, 0.04f, 0.03f) : Muted, 0.5f, 0.5f);
			}
			const float AfterName = NameX + NameW + (bBot || bMe ? 50.f : 10.f);
			MvpPaint::Stars(P, L + 3, FVector2f(AfterName, MidY), Stars);
			// Talking, or muted. Faint for whoever the wheel stands on
			const bool bMuted = UMatchChat::IsMuted(Each), bTalks = Chat && Chat->IsTalking(Each);
			if (bMuted || bTalks || Each == Chosen) VoiceSign::Draw(P, L + 3, FVector2f(AfterName + (Stars ? MvpPaint::StarsRoom + 4.f : 0.f), MidY), 12.f, bMuted ? FLinearColor(0.95f, 0.42f, 0.40f) : bTalks ? White : Muted * FLinearColor(1.f, 1.f, 1.f, 0.5f), bMuted);

			const FSlateFontInfo NumFont = FHudPaint::Plain(14);
			P.Text(L + 3, FVector2f(KillR, MidY), FString::FromInt(Kills), NumFont, White, 1.f, 0.5f);
			if (const FMatesPurse* Has = Purse ? Purse->Find(Each) : nullptr) P.Text(L + 3, FVector2f(MoneyR, MidY), SearchShop::Write(Has->Money), NumFont, Amber, 1.f, 0.5f);
			if (bTeams) P.Text(L + 3, FVector2f(AssistR, MidY), FString::FromInt(Each->GetAssists()), NumFont, Muted, 1.f, 0.5f);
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

	if (Chat && Chat->IsChoosing())
	{
		const AShooterCharacter* Body = Cast<AShooterCharacter>(PC->GetPawn());
		const bool bPad = Body && Body->IsUsingGamepad();
		const FString Next = bPad ? ShooterBindings::KeyName(EKeys::Gamepad_FaceButton_Top) : FString(TEXT("WHEEL")), Press = ShooterBindings::KeyName(bPad ? EKeys::Gamepad_FaceButton_Left : EKeys::MiddleMouseButton);
		P.Alpha = Enter(Start + 0.2f, 0.3f);
		P.Text(L + 2, FVector2f(X0 + W - 4.f, Y + (bTeams ? 50.f : 0.f) + 28.f + Rows * RowStep + 14.f), Next + TEXT("  CHOOSE     ") + Press + (UMatchChat::IsMuted(Chosen) ? TEXT("  UNMUTE") : TEXT("  MUTE")), FHudPaint::Plain(9), Muted, 1.f, 0.5f);
	}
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
		const float X = X0 + ((t == 1) != GS->ShowsGreyFirst(Mine ? Mine->GetTeam() : ETeam::ET_NoTeam) ? TW + Gap : 0.f);
		P.Alpha = Enter(Start, 0.2f);
		P.Box(L + 1, FVector2f(X, Y), FVector2f(TW, 46.f), FLinearColor(0.04f, 0.04f, 0.055f, 0.85f), FHudPaint::Round());
		P.Fade(L + 2, FVector2f(X, Y), FVector2f(TW, 46.f), C, { 0.34f, 0.1f, 0.f, 0.f });
		P.Text(L + 3, FVector2f(X + 18.f, Y + 23.f), t == 0 ? TEXT("GREEN TEAM") : TEXT("GREY TEAM"), P.Font(16), C, 0.f, 0.5f);
		P.Text(L + 3, FVector2f(X + TW - 16.f, Y + 23.f), FString::FromInt(Scores[t]), P.Font(24), Scores[t] >= Scores[1 - t] ? White : Muted, 1.f, 0.5f);
		Table(All.FilterByPredicate([Team](const AShooterPlayerState* Each) { return (Each->GetTeam() == ETeam::ET_GreenTeam) == (Team == ETeam::ET_GreenTeam); }), X, TW, C, Y + 50.f);
	}
	return L + 4;
}
