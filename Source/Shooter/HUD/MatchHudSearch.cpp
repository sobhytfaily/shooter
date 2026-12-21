// Search and Destroy on the match HUD: sites and bomb in the world, who is left, what to do with the use key, the banners
// between the rounds, and whom a fallen player is watching.

#include "MatchHudWidget.h"
#include "HudPaint.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerInput.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Search/BombSite.h"
#include "Shooter/Search/SpectateCamera.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/HUD/MatchIntro.h"

namespace SearchHud
{
	const FLinearColor Alarm(1.f, 0.16f, 0.10f, 1.f);

	float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return 1.f - FMath::Cube(1.f - T); }

	/** The bomb: a pack with its display and two wires */
	void BombIcon(const FHudPaint& P, int32 L, FVector2f Mid, float H, const FLinearColor& C)
	{
		const FLinearColor Hole(0.03f, 0.03f, 0.045f, 0.95f);
		const float W = H * 1.15f;
		const FSlateRoundedBoxBrush Pack(FLinearColor::White, H * 0.16f);
		for (int32 i = 0; i < 3; ++i) P.Box(L, Mid + FVector2f(-W * 0.5f + i * W * 0.345f, -H * 0.22f), FVector2f(W * 0.31f, H * 0.72f), C, &Pack);
		P.Box(L + 1, Mid + FVector2f(-W * 0.30f, -H * 0.06f), FVector2f(W * 0.60f, H * 0.34f), Hole, FHudPaint::Round());
		P.Box(L + 2, Mid + FVector2f(-W * 0.20f, H * 0.06f), FVector2f(W * 0.12f, H * 0.10f), C);
		P.Box(L + 2, Mid + FVector2f(W * 0.00f, H * 0.06f), FVector2f(W * 0.12f, H * 0.10f), C);
		P.Line(L, { Mid + FVector2f(-W * 0.2f, -H * 0.2f), Mid + FVector2f(-W * 0.12f, -H * 0.5f), Mid + FVector2f(W * 0.22f, -H * 0.5f), Mid + FVector2f(W * 0.28f, -H * 0.2f) }, C, FMath::Max(1.5f, H * 0.07f));
	}

	/** A diamond with a letter, the mark of a site */
	void SiteMark(const FHudPaint& P, int32 L, FVector2f Mid, float R, const FLinearColor& C, const FString& Letter, bool bFull)
	{
		P.Spun(L, Mid, FVector2f(R * 1.55f), UE_PI * 0.25f, FLinearColor(0.f, 0.f, 0.f, 0.55f), FHudPaint::Round());
		P.Spun(L + 1, Mid, FVector2f(R * 1.36f), UE_PI * 0.25f, bFull ? C : C * FLinearColor(1.f, 1.f, 1.f, 0.28f), FHudPaint::Round());
		P.Line(L + 2, { Mid + FVector2f(0.f, -R), Mid + FVector2f(R, 0.f), Mid + FVector2f(0.f, R), Mid + FVector2f(-R, 0.f), Mid + FVector2f(0.f, -R) }, C, 2.f);
		FSlateFontInfo F = FHudPaint::Plain(FMath::RoundToInt(R * 0.82f));
		P.Text(L + 3, Mid, Letter, F, bFull ? FLinearColor(0.04f, 0.03f, 0.02f) : HudColor::White, 0.5f, 0.5f);
	}
}

void UMatchHudWidget::PaintSearch(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const
{
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const AShooterGameState* GS = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	if (PC == nullptr || GS == nullptr || !GS->IsSearch()) return;
	using namespace HudColor;
	using namespace SearchHud;
	FHudPaint P(Geometry, Out, BaseFont, bHasFont);
	const FVector2f S = FVector2f(Geometry.GetLocalSize());
	const FSearchRound& Round = GS->Search;
	const AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>();
	const ETeam MyTeam = Mine ? Mine->GetTeam() : ETeam::ET_NoTeam;
	const bool bAttack = MyTeam == AShooterGameState::Attackers;
	const AShooterCharacter* Me = Cast<AShooterCharacter>(PC->GetPawn());
	const bool bAlive = Me && !Me->IsElimed();
	const AShooterCharacter* Watched = PC->GetWatched();
	const ABomb* Bomb = ABomb::Get(this);
	const float Left = PC->GetPhaseTimeLeft(), Since = float(FPlatformTime::Seconds() - PC->SearchPhaseSince);
	const bool bFighting = Round.Phase == ESearchPhase::Live || Round.Phase == ESearchPhase::Planted;

	// ---- in the world: the sites and the bomb ----
	const float Scale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.01f);
	const FVector Eye = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	const FVector EyeWay = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Vector() : FVector::ForwardVector;
	auto OnScreen = [&](const FVector& World, FVector2f& At)
	{
		// Out of view: waits at the edge of the picture, on the side to turn to
		const FVector Off = World - Eye;
		const FVector2f Mid = S * 0.5f, Room(S.X * 0.5f - 90.f, S.Y * 0.5f - 130.f);
		FVector2D Raw;
		FVector2f Away;
		bool bIn = PC->ProjectWorldLocationToScreen(World, Raw, true) && FVector::DotProduct(Off, EyeWay) > 0.0;
		if (bIn)
		{
			At = FVector2f(Raw / Scale);
			Away = At - Mid;
			if (FMath::Abs(Away.X) <= Room.X && FMath::Abs(Away.Y) <= Room.Y) return true;
		}
		else
		{
			const FVector Local = PC->PlayerCameraManager->GetCameraRotation().UnrotateVector(Off);
			Away = FVector2f(Local.Y >= 0.0 ? 1.f : -1.f, float(FMath::Clamp(-Local.Z / FMath::Max(FMath::Abs(Local.Y), 1.0), -0.6, 0.6)));
			Away *= S.X;
		}
		const float Over = FMath::Max(FMath::Abs(Away.X) / Room.X, FMath::Abs(Away.Y) / Room.Y);
		At = Mid + Away / FMath::Max(Over, 1.f);
		return false;
	};
	auto Meters = [&](const FVector& To) { return FString::Printf(TEXT("%d m"), FMath::RoundToInt(FVector::Dist(Eye, To) / 100.0)); };
	// Nothing in the way of a shot: marks fade near the aim point
	auto Clear = [&](const FVector2f& At) { return FMath::Clamp((FVector2f::Distance(At, S * 0.5f) - 40.f) / 110.f, 0.22f, 1.f); };
	const bool bBombDown = Bomb && Bomb->IsPlanted();
	if (Round.Phase != ESearchPhase::Done && !(IsValid(PC->Intro) && PC->Intro->GetHeightShare() > 0.1f))
	{
		const FLinearColor Tone = bAttack ? Amber : Friend;
		for (TActorIterator<ABombSite> It(GetWorld()); It; ++It)
		{
			if (bBombDown) break;
			const FVector World = It->GetActorLocation() + FVector(0.f, 0.f, 190.f);
			FVector2f At;
			const bool bIn = OnScreen(World, At);
			if (!bIn) At.Y += It->Index == 0 ? -22.f : 22.f;   // both may wait at the same edge
			P.Alpha = Clear(At) * (bIn ? 0.95f : 0.75f);
			SiteMark(P, Layer, At, bIn ? 19.f : 14.f, Tone, It->GetLetter(), Round.Phase == ESearchPhase::Prepare);
			if (bIn) P.Text(Layer + 2, At + FVector2f(0.f, 31.f), Meters(It->GetActorLocation()), FHudPaint::Plain(9), White, 0.5f, 0.5f);
		}
		if (Bomb && (bBombDown || (bAttack && Bomb->GetState() == EBombState::Dropped)))
		{
			const FVector World = Bomb->GetActorLocation() + FVector(0.f, 0.f, 75.f);
			FVector2f At;
			const bool bIn = OnScreen(World, At);
			const float Rate = bBombDown ? FMath::Lerp(5.f, 1.2f, FMath::Clamp(Left / 45.f, 0.f, 1.f)) : 0.8f, Beat = FMath::Frac(float(Now) * Rate);
			const FLinearColor C = bBombDown ? Alarm : Amber;
			P.Alpha = Clear(At);
			P.Ring(Layer, At, 19.f + 15.f * Beat, C * FLinearColor(1.f, 1.f, 1.f, 1.f - Beat), 2.f);
			P.Box(Layer, At - FVector2f(19.f), FVector2f(38.f), FLinearColor(0.f, 0.f, 0.f, 0.62f), FHudPaint::Disc());
			P.Ring(Layer + 1, At, 19.f, C, 2.f);
			BombIcon(P, Layer + 2, At + FVector2f(0.f, 2.f), 17.f, C);
			if (bIn) P.Text(Layer + 2, At + FVector2f(0.f, 32.f), bBombDown ? (bAttack ? FString(TEXT("GUARD")) : FString(TEXT("DEFUSE"))) + TEXT("  ") + Meters(Bomb->GetActorLocation()) : FString(TEXT("GET THE BOMB  ")) + Meters(Bomb->GetActorLocation()), FHudPaint::Plain(9), White, 0.5f, 0.5f);
		}
	}
	P.Alpha = 1.f;

	// ---- who is left: one figure each, under the scores ----
	if (Round.Phase != ESearchPhase::Done)
	{
		for (int32 t = 0; t < 2; ++t)
		{
			const ETeam Team = t == 0 ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam;
			int32 Size = 0;
			for (const APlayerState* Each : GS->PlayerArray) { const AShooterPlayerState* Who = Cast<AShooterPlayerState>(Each); if (Who && Who->GetTeam() == Team) ++Size; }
			const int32 Alive = Round.AliveOf(Team);
			Size = FMath::Max(Size, Alive);
			if (AliveShown[t] > Alive) AlivePop[t] = Now;
			AliveShown[t] = Alive;
			const float Pop = FMath::Clamp(1.f - float(Now - AlivePop[t]) / 0.6f, 0.f, 1.f);
			const float Step = FMath::Min(13.f, 130.f / FMath::Max(Size, 1));
			for (int32 i = 0; i < Size; ++i)
			{
				const bool bUp = i < Alive;
				const FVector2f At(S.X * 0.5f + (t == 0 ? -1.f : 1.f) * (56.f + i * Step), 24.f + 38.f + 14.f);
				const FLinearColor C = bUp ? HudColor::Team(Team) : i == Alive && Pop > 0.f ? FMath::Lerp(FLinearColor(1.f, 1.f, 1.f, 0.16f), Alarm, Pop) : FLinearColor(1.f, 1.f, 1.f, 0.16f);
				P.Box(Layer, At + FVector2f(-3.f, -7.f), FVector2f(6.f), C, FHudPaint::Disc());
				P.Box(Layer, At + FVector2f(-4.5f, 0.f), FVector2f(9.f, 7.f), C, FHudPaint::Round());
			}
		}
	}

	// ---- the use key: plant, defuse, and how far it is ----
	const AShooterCharacter* Who = bAlive ? Me : Watched;
	const float Low = S.Y * 0.735f;
	if (Who && Bomb && bFighting)
	{
		const EBombUse Use = Bomb->WhatCanDo(Who);
		const bool bWorking = Bomb->GetUser() == Who;
		if (bWorking || (Use != EBombUse::None && bAlive))
		{
			const bool bDefuse = Round.Phase == ESearchPhase::Planted;
			const FLinearColor C = bDefuse ? Friend : Amber;
			const FVector2f Card(330.f, 62.f), At((S.X - Card.X) * 0.5f, Low);
			P.Box(Layer, At, Card, FLinearColor(Glass.R, Glass.G, Glass.B, 0.74f), FHudPaint::Round());
			P.Box(Layer + 1, At, FVector2f(3.f, Card.Y), C);
			FString Key = TEXT("F");
			const bool bPad = Me && Me->IsUsingGamepadLook();
			if (PC->PlayerInput)
			{
				for (const FInputActionKeyMapping& Map : PC->PlayerInput->GetKeysForAction(TEXT("Equip"))) if (Map.Key.IsGamepadKey() == bPad) { Key = bPad ? FString(TEXT("Y")) : Map.Key.GetDisplayName(false).ToString().ToUpper(); break; }
			}
			if (bWorking)
			{
				const float Share = Bomb->GetUseShare();
				P.Text(Layer + 2, At + FVector2f(20.f, 20.f), bDefuse ? TEXT("DEFUSING") : TEXT("PLANTING"), P.Font(14, false), White, 0.f, 0.5f);
				P.Text(Layer + 2, At + FVector2f(Card.X - 18.f, 20.f), FString::Printf(TEXT("%.1f"), FMath::Max(0.f, (1.f - Share) * (bDefuse ? Bomb->DefuseSeconds : Bomb->PlantSeconds))), P.Font(14, false), C, 1.f, 0.5f);
				P.Box(Layer + 1, At + FVector2f(20.f, 38.f), FVector2f(Card.X - 38.f, 9.f), FLinearColor(1.f, 1.f, 1.f, 0.12f), FHudPaint::Round());
				P.Box(Layer + 2, At + FVector2f(20.f, 38.f), FVector2f((Card.X - 38.f) * Share, 9.f), C, FHudPaint::Round());
				if (bAlive) P.Text(Layer + 2, At + FVector2f(Card.X * 0.5f, Card.Y + 14.f), TEXT("Let go of ") + Key + TEXT(" to stop and fight"), FHudPaint::Plain(9, false), White * FLinearColor(1.f, 1.f, 1.f, 0.8f), 0.5f, 0.5f);
			}
			else
			{
				const float Press = FMath::Max(0.f, FMath::Sin(float(Now) * 4.f)) * 3.f;
				const FVector2f Cap = At + FVector2f(17.f, 12.f);
				const float KeyW = FMath::Max(38.f, P.Measure(Key, P.Font(16, false)).X + 18.f);
				P.Box(Layer + 1, Cap + FVector2f(0.f, 4.f), FVector2f(KeyW, 36.f), C * FLinearColor(0.35f, 0.33f, 0.3f, 1.f), FHudPaint::Round());
				P.Box(Layer + 2, Cap + FVector2f(0.f, Press), FVector2f(KeyW, 36.f), C, FHudPaint::Round());
				P.Text(Layer + 3, Cap + FVector2f(KeyW * 0.5f, 18.f + Press), Key, P.Font(16, false), FLinearColor(0.05f, 0.04f, 0.03f), 0.5f, 0.5f);
				P.Text(Layer + 2, At + FVector2f(17.f + KeyW + 16.f, 22.f), bDefuse ? TEXT("HOLD TO DEFUSE") : TEXT("HOLD TO PLANT"), P.Font(14, false), White, 0.f, 0.5f);
				P.Text(Layer + 2, At + FVector2f(17.f + KeyW + 16.f, 42.f), bDefuse ? TEXT("Six seconds, hands off the gun") : TEXT("Four seconds, hands off the gun"), FHudPaint::Plain(9, false), Muted, 0.f, 0.5f);
			}
		}
		// Somebody else is at it
		else if (Bomb->GetUser() && bAlive && Round.Phase == ESearchPhase::Planted && !bAttack) P.Text(Layer + 2, FVector2f(S.X * 0.5f, Low + 20.f), TEXT("A TEAMMATE IS DEFUSING"), P.Font(13), Friend, 0.5f, 0.5f);
	}

	// ---- you have it ----
	if (bAlive && Bomb && Bomb->GetCarrier() == Me)
	{
		const FVector2f At(28.f, S.Y - 92.f);
		const float Glow = 0.5f + 0.5f * FMath::Sin(float(Now) * 3.f);
		P.Box(Layer, At, FVector2f(206.f, 52.f), Glass, FHudPaint::Round());
		P.Box(Layer + 1, At, FVector2f(3.f, 52.f), Amber);
		BombIcon(P, Layer + 1, At + FVector2f(34.f, 28.f), 24.f, Amber * FLinearColor(1.f, 1.f, 1.f, 0.75f + 0.25f * Glow));
		P.Text(Layer + 2, At + FVector2f(62.f, 18.f), TEXT("YOU HAVE THE BOMB"), FHudPaint::Plain(10), White, 0.f, 0.5f);
		P.Text(Layer + 2, At + FVector2f(62.f, 35.f), TEXT("Plant it at A or B"), FHudPaint::Plain(9, false), Muted, 0.f, 0.5f);
	}

	// ---- out of the round ----
	if (!bAlive && bFighting && IsValid(PC->Spectator) && !PC->Spectator->IsWithBody())
	{
		const FString Name = Watched && Watched->GetPlayerState() ? Watched->GetPlayerState()->GetPlayerName() : FString();
		if (Name.IsEmpty())
		{
			const FVector2f At(S.X * 0.5f, S.Y - 96.f);
			P.Fade(Layer, FVector2f(At.X - 260.f, At.Y - 30.f), FVector2f(520.f, 66.f), FLinearColor::Black, { 0.f, 0.62f, 0.62f, 0.f });
			P.Text(Layer + 1, At + FVector2f(0.f, -14.f), TEXT("NOBODY LEFT"), P.Font(17), Muted, 0.5f, 0.5f);
			P.Text(Layer + 1, At + FVector2f(0.f, 15.f), TEXT("You are back next round"), FHudPaint::Plain(10, false), White, 0.5f, 0.5f);
		}
		else
		{
			// What a helmet camera writes on its picture
			const FLinearColor Ink = White * FLinearColor(1.f, 1.f, 1.f, 0.85f);
			const FVector2f TL(46.f, 46.f);
			if (FMath::Frac(Now) < 0.62) P.Box(Layer + 1, TL + FVector2f(0.f, 3.f), FVector2f(13.f, 13.f), Red, FHudPaint::Disc());
			P.Text(Layer + 1, TL + FVector2f(22.f, 10.f), TEXT("REC"), P.Font(14), Ink, 0.f, 0.5f);
			const float T = PC->Spectator->GetAge();
			P.Text(Layer + 1, TL + FVector2f(74.f, 10.f), FString::Printf(TEXT("%02d:%02d:%02d"), int32(T) / 60, int32(T) % 60, int32(FMath::Frac(T) * 60.f)), FHudPaint::Plain(13), Ink, 0.f, 0.5f);
			// Whose head it is, and how that head is doing
			const FVector2f Card(300.f, 58.f), At(46.f, S.Y - 46.f - Card.Y);
			P.Panel(Layer, At, Card, FLinearColor(0.f, 0.f, 0.f, 0.62f), FLinearColor(0.f, 0.f, 0.f, 0.28f));
			P.Panel(Layer + 1, At + FVector2f(-3.f, 0.f), FVector2f(4.f, Card.Y), Friend);
			P.Text(Layer + 1, At + FVector2f(20.f, 14.f), TEXT("HELMET CAM"), FHudPaint::Plain(9), Friend, 0.f, 0.5f);
			P.Text(Layer + 1, At + FVector2f(19.f, 33.f), Name.Left(16).ToUpper(), P.Font(16), White, 0.f, 0.5f);
			const float Health = FMath::Clamp(float(Watched->getHealth()) / FMath::Max(float(Watched->getMaxHealth()), 1.f), 0.f, 1.f);
			P.Panel(Layer + 1, At + FVector2f(17.f, 48.f), FVector2f(Card.X - 34.f, 4.f), FLinearColor(1.f, 1.f, 1.f, 0.16f));
			P.Panel(Layer + 2, At + FVector2f(17.f, 48.f), FVector2f((Card.X - 34.f) * Health, 4.f), Health < 0.35f ? Red : White);
			P.Fade(Layer, FVector2f(S.X * 0.5f - 330.f, S.Y - 62.f), FVector2f(660.f, 24.f), FLinearColor::Black, { 0.f, 0.5f, 0.5f, 0.f });
			P.Text(Layer + 1, FVector2f(S.X * 0.5f, S.Y - 50.f), TEXT("Fire: next teammate      Aim: the one before      You are back next round"), FHudPaint::Plain(10, false), White * FLinearColor(1.f, 1.f, 1.f, 0.7f), 0.5f, 0.5f);
			// A thin frame round the middle
			const FVector2f F(S.Y * 0.62f, S.Y * 0.36f), Mid = S * 0.5f;
			for (const float X : { -1.f, 1.f }) for (const float Y : { -1.f, 1.f })
			{
				const FVector2f C = Mid + F * FVector2f(X, Y);
				P.Line(Layer + 1, { C - FVector2f(0.f, Y * 26.f), C, C - FVector2f(X * 26.f, 0.f) }, White * FLinearColor(1.f, 1.f, 1.f, 0.5f), 1.5f);
			}
		}
	}

	// ---- banners ----
	const float Y = S.Y * 0.235f;
	auto Banner = [&](const FString& Word, const FString& Line, const FLinearColor& C, float In, int32 Size)
	{
		P.Alpha = In;
		const float W = 760.f * (0.6f + 0.4f * In);
		P.Fade(Layer, FVector2f(S.X * 0.5f - W * 0.5f, Y - 42.f), FVector2f(W, 108.f), FLinearColor::Black, { 0.f, 0.5f, 0.62f, 0.5f, 0.f });
		P.Fade(Layer + 1, FVector2f(S.X * 0.5f - W * 0.5f, Y - 42.f), FVector2f(W, 2.f), C, { 0.f, 1.f, 0.f });
		P.Fade(Layer + 1, FVector2f(S.X * 0.5f - W * 0.5f, Y + 64.f), FVector2f(W, 2.f), C, { 0.f, 1.f, 0.f });
		P.Text(Layer + 2, FVector2f(S.X * 0.5f, Y), Word, P.Font(Size + FMath::RoundToInt(14.f * (1.f - In))), C, 0.5f, 0.5f);
		P.Text(Layer + 2, FVector2f(S.X * 0.5f, Y + 40.f), Line, FHudPaint::Plain(14), White, 0.5f, 0.5f);
		P.Alpha = 1.f;
	};
	if (Round.Phase == ESearchPhase::Prepare && !(IsValid(PC->Intro)))
	{
		const FString Goal = bAttack ? TEXT("ATTACK    Plant the bomb at A or B") : TEXT("DEFEND    Keep the bomb away from A and B");
		const FLinearColor C = bAttack ? Amber : Friend;
		Banner(Round.bSwitched && Since < 3.2f ? FString(TEXT("SIDES SWITCHED")) : FString::Printf(TEXT("ROUND %d"), Round.Round), Goal, C, Ease(Since / 0.4f), 34);
		if (bAlive && Me->GetCombat())
		{
			const bool bFlash = Me->GetCombat()->HasFlash();
			FString Key = TEXT("X");
			const bool bPad = Me->IsUsingGamepadLook();
			if (PC->PlayerInput) for (const FInputActionKeyMapping& Map : PC->PlayerInput->GetKeysForAction(bPad ? TEXT("ChangeFOV") : TEXT("SwapTactical"))) if (Map.Key.IsGamepadKey() == bPad) { Key = bPad ? FString(TEXT("D-PAD DOWN")) : Map.Key.GetDisplayName(false).ToString().ToUpper(); break; }
			const FVector2f Chip(128.f, 30.f), From(S.X * 0.5f - Chip.X - 3.f, Y + 82.f);
			for (int32 i = 0; i < 2; ++i)
			{
				const bool bOn = (i == 1) == bFlash;
				const FVector2f At = From + FVector2f(i * (Chip.X + 6.f), 0.f);
				P.Panel(Layer + 1, At, Chip, bOn ? FLinearColor(Amber.R, Amber.G, Amber.B, 0.92f) : FLinearColor(0.f, 0.f, 0.f, 0.5f));
				P.Text(Layer + 2, At + Chip * 0.5f, i == 0 ? TEXT("SMOKE") : TEXT("FLASHBANG"), P.Font(13, false), bOn ? FLinearColor(0.04f, 0.03f, 0.02f) : White * FLinearColor(1.f, 1.f, 1.f, 0.6f), 0.5f, 0.5f);
			}
			P.Text(Layer + 2, FVector2f(S.X * 0.5f, From.Y + Chip.Y + 15.f), Key + TEXT(" to change"), FHudPaint::Plain(9, false), Muted, 0.5f, 0.5f);
		}
		// The last seconds count in the middle
		const int32 Whole = FMath::CeilToInt(Left);
		if (Whole > 0 && Whole <= 5)
		{
			const float Kick = FMath::Square(1.f - FMath::Clamp((Whole - Left) / 0.35f, 0.f, 1.f));
			P.Text(Layer + 2, FVector2f(S.X * 0.5f, S.Y * 0.42f), FString::FromInt(Whole), P.Font(54 + FMath::RoundToInt(20.f * Kick)), Whole <= 3 ? C : White, 0.5f, 0.5f);
		}
	}
	else if (Round.Phase == ESearchPhase::Live && Since > 2.f && bAlive && Round.AliveOf(bAttack ? AShooterGameState::Defenders : AShooterGameState::Attackers) == 0) Banner(TEXT("WAITING FOR PLAYERS"), TEXT("The round starts again when somebody joins the other side"), bAttack ? Amber : Friend, Ease((Since - 2.f) / 0.4f), 28);
	else if (Round.Phase == ESearchPhase::Live && Since < 2.f)
	{
		P.Alpha = 1.f - Ease((Since - 1.2f) / 0.8f);
		P.Text(Layer + 2, FVector2f(S.X * 0.5f, Y), TEXT("GO"), P.Font(54 + FMath::RoundToInt(26.f * (1.f - Ease(Since / 0.25f)))), bAttack ? Amber : Friend, 0.5f, 0.5f);
		P.Alpha = 1.f;
	}
	else if (Round.Phase == ESearchPhase::Planted && Since < 3.4f)
	{
		const ABombSite* Site = Bomb ? Bomb->GetSite() : nullptr;
		Banner(FString::Printf(TEXT("BOMB PLANTED AT %s"), Site ? Site->GetLetter() : TEXT("?")), bAttack ? TEXT("Guard it until it goes off") : TEXT("Find it and defuse it"), Alarm, Ease(Since / 0.3f) * (1.f - Ease((Since - 2.8f) / 0.6f)), 32);
	}
	else if (Round.Phase == ESearchPhase::RoundOver)
	{
		const bool bWon = Round.Winner == MyTeam;
		FString Why;
		switch (Round.How)
		{
		case ERoundEnd::Exploded: Why = TEXT("The bomb went off"); break;
		case ERoundEnd::Defused: Why = TEXT("The bomb was defused"); break;
		case ERoundEnd::TimeUp: Why = TEXT("The time ran out"); break;
		default: Why = bWon ? TEXT("The other team is out") : TEXT("Your team is out"); break;
		}
		const int32 Ours = FMath::RoundToInt(MyTeam == ETeam::ET_GreenTeam ? GS->GreenTeamScore : GS->GreyTeamScore), Theirs = FMath::RoundToInt(MyTeam == ETeam::ET_GreenTeam ? GS->GreyTeamScore : GS->GreenTeamScore);
		Banner(bWon ? TEXT("ROUND WON") : TEXT("ROUND LOST"), FString::Printf(TEXT("%s     %d - %d"), *Why, Ours, Theirs), bWon ? Amber : Alarm, Ease(Since / 0.35f), 38);
	}
}

void UMatchHudWidget::PaintSearchMap(const FHudPaint& P, int32 Layer, TFunctionRef<FVector2f(const FVector&)> ToMap, double Now, float Mark) const
{
	const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
	const AShooterPlayerState* Mine = GetOwningPlayer() ? GetOwningPlayer()->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (GS == nullptr || !GS->IsSearch() || Mine == nullptr) return;
	using namespace HudColor;
	const bool bAttack = Mine->GetTeam() == AShooterGameState::Attackers;
	const FLinearColor Tone = bAttack ? Amber : Friend;
	for (TActorIterator<ABombSite> It(GetWorld()); It; ++It)
	{
		const FVector2f At = ToMap(It->GetActorLocation());
		P.Spun(Layer, At, FVector2f(15.f * Mark), UE_PI * 0.25f, FLinearColor(0.02f, 0.02f, 0.03f, 0.85f), FHudPaint::Round());
		P.Line(Layer + 1, { At + FVector2f(0.f, -10.f) * Mark, At + FVector2f(10.f, 0.f) * Mark, At + FVector2f(0.f, 10.f) * Mark, At + FVector2f(-10.f, 0.f) * Mark, At + FVector2f(0.f, -10.f) * Mark }, Tone, 1.6f);
		P.Text(Layer + 2, At, It->GetLetter(), FHudPaint::Plain(FMath::RoundToInt(8.f * Mark)), Tone, 0.5f, 0.5f);
	}
	const ABomb* Bomb = ABomb::Get(this);
	if (Bomb == nullptr || Bomb->IsHidden()) return;
	// Defenders only learn where it is once it ticks
	if (!bAttack && !Bomb->IsPlanted()) return;
	const FVector2f At = ToMap(Bomb->GetActorLocation());
	const FLinearColor C = Bomb->IsPlanted() ? SearchHud::Alarm : Amber;
	const float Beat = FMath::Frac(float(Now) * 1.4f);
	if (Bomb->GetCarrier() == nullptr) P.Ring(Layer + 3, At, 7.f + 9.f * Beat, C * FLinearColor(1.f, 1.f, 1.f, 1.f - Beat), 2.f);
	P.Box(Layer + 3, At - FVector2f(8.f), FVector2f(16.f), FLinearColor(0.f, 0.f, 0.f, 0.8f), FHudPaint::Disc());
	SearchHud::BombIcon(P, Layer + 4, At + FVector2f(0.f, 1.f), 8.f, C);
}
