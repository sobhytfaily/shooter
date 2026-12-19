// The upper part of the match HUD: minimap, time with the scores beside it, and the message about a kill.

#include "MatchHudWidget.h"
#include "HudPaint.h"
#include "CharacterOverlay.h"
#include "Components/TextBlock.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/CaptureTheFlag/FlagZone.h"
#include "Shooter/Flag.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterHud.h"

namespace MatchMap
{
	// A picture of the level from straight above, north (+X) up. The three match levels are built on the same town.
	const FVector2D Center(-8950.0, 800.0);
	constexpr float Size = 21000.f;
	// Gunfire gives away an area, not a spot: a wave spreads from somewhere near the shooter and does not follow them
	constexpr float WaveSeconds = 1.9f;
	constexpr float WaveReach = 1500.f;    // how far it spreads
	constexpr float MissNear = 350.f;      // its middle is this far off the shooter at least, and at most
	constexpr float MissFar = 950.f;
	// The Search and Destroy map has its own
	const FVector2D OilCenter(0.0, 0.0);
	constexpr float OilSize = 12000.f;
	bool HasPicture(const FString& Map) { return Map == TEXT("ShooterMap") || Map == TEXT("Teams") || Map == TEXT("CaptureTheFlag"); }
}

void UMatchHudWidget::LoadMap()
{
	const FString Map = UGameplayStatics::GetCurrentLevelName(this, true);
	UMaterialInterface* Look = MatchMap::HasPicture(Map) ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BluePrints/HUD/Minimap/M_Minimap.M_Minimap")) : nullptr;
	MapLook = Look ? UMaterialInstanceDynamic::Create(Look, this) : nullptr;
	MapCenter = MatchMap::Center;
	MapSize = MatchMap::Size;
	if (Map == TEXT("OilTown"))
	{
		UMaterialInterface* Oil = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BluePrints/HUD/Minimap/MI_Minimap_OilTown.MI_Minimap_OilTown"));
		MapLook = Oil ? UMaterialInstanceDynamic::Create(Oil, this) : nullptr;
		MapCenter = MatchMap::OilCenter;
		MapSize = MatchMap::OilSize;
	}
	MapBrush = FSlateBrush();
	if (MapLook) MapBrush.SetResourceObject(MapLook);
	MapBrush.ImageSize = FVector2D(Edge);
	MapBrush.DrawAs = ESlateBrushDrawType::Image;
	// The faces on the score bar, from the pictures of the choice screen
	for (int32 i = 0; i < 2; ++i)
	{
		TeamPictures[i] = LoadObject<UTexture2D>(nullptr, i == 0 ? TEXT("/Game/BluePrints/HUD/Teams/T_Side_Soldiers.T_Side_Soldiers") : TEXT("/Game/BluePrints/HUD/Teams/T_Side_Locals.T_Side_Locals"));
		if (TeamPictures[i]) TeamFaces[i].SetResourceObject(TeamPictures[i]);
	}
}

void UMatchHudWidget::PaintMinimap(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const
{
	const APlayerController* PC = GetOwningPlayer();
	const APawn* Eye = PC ? PC->GetPawn() : nullptr;
	// Out of the round: the map goes along with whoever is being watched
	const AShooterPlayerController* Viewer = Cast<AShooterPlayerController>(PC);
	if (Viewer && Viewer->GetWatched()) Eye = Viewer->GetWatched();
	if (MapBrush.GetResourceObject() == nullptr || PC == nullptr || PC->PlayerCameraManager == nullptr) return;
	const FHudPaint P(Geometry, Out, BaseFont, bHasFont);
	using namespace HudColor;

	if (Eye) MapAt = FVector2D(Eye->GetActorLocation());
	const AShooterCharacter* Me = Cast<AShooterCharacter>(Eye);
	const float Dt = FMath::Clamp((float)(Now - MapTime), 0.f, 0.1f);
	MapTime = Now;
	// Runs show more of what is ahead
	MapRange = FMath::FInterpTo(MapRange, Me && Me->IsSprinting() ? 5200.f : 4200.f, Dt, 2.5f);

	const FVector2f Pos(Geometry.GetLocalSize().X - Margin - Edge, Margin), Mid = Pos + FVector2f(Edge * 0.5f);
	const float Scale = Edge * 0.5f / MapRange;
	const float Turn = -FMath::DegreesToRadians(PC->PlayerCameraManager->GetCameraRotation().Yaw);
	const float Sn = FMath::Sin(Turn), Cs = FMath::Cos(Turn);
	auto ToMap = [&](const FVector2D& World)
	{
		const FVector2f D(float(World.Y - MapAt.Y) * Scale, -float(World.X - MapAt.X) * Scale);
		return Mid + FVector2f(D.X * Cs - D.Y * Sn, D.X * Sn + D.Y * Cs);
	};
	auto ToEdge = [&](FVector2f At)
	{
		// A little rounder than the frame, so nothing sticks out of its corners
		const FVector2f D = At - Mid;
		const float Over = FMath::Pow(FMath::Pow(FMath::Abs(D.X), 5.f) + FMath::Pow(FMath::Abs(D.Y), 5.f), 0.2f) / (Edge * 0.5f - 10.f);
		return Over > 1.f ? Mid + D / Over : At;
	};

	// Soft shadow, then the map itself: the material turns, rounds and shades it
	for (int32 i = 0; i < 4; ++i)
	{
		const FSlateRoundedBoxBrush Shade(FLinearColor::White, 21.f + i * 2.f);
		P.Box(Layer, Pos - FVector2f(1.f + i * 2.f, 0.f + i * 1.5f), FVector2f(Edge + 2.f + i * 4.f, Edge + 2.f + i * 4.f), FLinearColor(0.f, 0.f, 0.f, 0.16f), &Shade);
	}
	if (MapLook)
	{
		const FVector2D From((MapAt.Y - MapCenter.Y) / MapSize + 0.5, 0.5 - (MapAt.X - MapCenter.X) / MapSize);
		MapLook->SetVectorParameterValue(TEXT("At"), FLinearColor(From.X, From.Y, 0.f, 0.f));
		MapLook->SetVectorParameterValue(TEXT("Turn"), FLinearColor(Sn, Cs, 0.f, 0.f));
		MapLook->SetScalarParameterValue(TEXT("Span"), MapRange * 2.f / MapSize);
		MapLook->SetScalarParameterValue(TEXT("Px"), Edge);
	}
	P.Box(Layer, Pos, FVector2f(Edge), FLinearColor::White, &MapBrush);

	// What the player sees
	const float HalfView = FMath::DegreesToRadians(FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 10.f, 120.f) * 0.5f);
	for (const float Side : { -1.f, 1.f })
	{
		const FVector2f Way(FMath::Sin(HalfView * Side), -FMath::Cos(HalfView * Side));
		P.Line(Layer + 1, { Mid + Way * 12.f, Mid + Way * 46.f }, FLinearColor(1.f, 1.f, 1.f, 0.22f), 1.5f);
	}

	const AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>();
	const ETeam MyTeam = Mine ? Mine->GetTeam() : ETeam::ET_NoTeam;
	auto FlagMark = [&](const FVector& At, ETeam Team, bool bHome)
	{
		const FVector2f M = ToEdge(ToMap(FVector2D(At)));
		const FLinearColor C = Team == ETeam::ET_GreenTeam ? TeamGreen : White;
		if (bHome) { P.Ring(Layer + 1, M, 8.f, C, 2.f); return; }
		P.Box(Layer + 3, M + FVector2f(-5.f, -9.f), FVector2f(2.f, 16.f), FLinearColor(0.f, 0.f, 0.f, 0.8f));
		P.Box(Layer + 4, M + FVector2f(-4.f, -8.f), FVector2f(11.f, 8.f), C);
	};
	for (TActorIterator<AFlagZone> It(GetWorld()); It; ++It) FlagMark(It->GetActorLocation(), It->Team, true);
	for (TActorIterator<AFlag> It(GetWorld()); It; ++It)
	{
		if (!It->IsHidden()) FlagMark(It->GetActorLocation(), It->GetTeam(), false);
	}

	PaintSearchMap(P, Layer + 1, [&](const FVector& At) { return ToEdge(ToMap(FVector2D(At))); }, Now);

	const float World = GetWorld()->GetTimeSeconds();
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const AShooterCharacter* Other = *It;
		if (Other == Eye || Other->IsElimed()) continue;
		const AShooterPlayerState* PS = Other->GetPlayerState<AShooterPlayerState>();
		const FVector2f At = ToMap(FVector2D(Other->GetActorLocation()));
		if (PS && MyTeam != ETeam::ET_NoTeam && PS->GetTeam() == MyTeam)
		{
			// Friends always show, also from the edge
			const FVector2f M = ToEdge(At);
			P.Arrow(Layer + 2, M, 13.f, FMath::DegreesToRadians(Other->GetActorRotation().Yaw) + Turn, FLinearColor(0.f, 0.f, 0.f, 0.75f));
			P.Arrow(Layer + 3, M, 9.f, FMath::DegreesToRadians(Other->GetActorRotation().Yaw) + Turn, HudColor::Friend);
			continue;
		}
		// Enemies only give themselves away by shooting. One wave at a time each
		FShotWave& Wave = ShotWaves.FindOrAdd(Other);
		if (Other->GetLastShotTime() > Wave.Start && World - Wave.Start > MatchMap::WaveSeconds && World - Other->GetLastShotTime() < 0.5f)
		{
			Wave.Start = World;
			Wave.At = FVector2D(Other->GetActorLocation()) + FVector2D(1.0, 0.0).GetRotated(FMath::FRandRange(0.f, 360.f)) * FMath::FRandRange(MatchMap::MissNear, MatchMap::MissFar);
		}
	}
	Out.PushClip(FSlateClippingZone(Geometry.MakeChild(FVector2f(Edge - 4.f), FSlateLayoutTransform(Pos + FVector2f(2.f)))));
	for (auto It = ShotWaves.CreateIterator(); It; ++It)
	{
		const float T = (World - It->Value.Start) / MatchMap::WaveSeconds;
		if (T < 0.f || T >= 1.f) { if (!It->Key.IsValid()) It.RemoveCurrent(); continue; }
		const FVector2f At = ToMap(It->Value.At);
		const float Reach = MatchMap::WaveReach * Scale;
		const FLinearColor WaveRed(1.f, 0.035f, 0.025f, 1.f);
		if (FMath::Max(FMath::Abs(At.X - Mid.X), FMath::Abs(At.Y - Mid.Y)) > Edge * 0.5f + Reach * 0.5f) continue;
		// Soft red haze, then three rings running out of it
		const float Haze = FMath::Sin(UE_PI * FMath::Min(1.f, T * 1.15f));
		for (int32 i = 1; i <= 5; ++i)
		{
			const float R = Reach * 0.62f * i / 5.f;
			P.Box(Layer + 1, At - FVector2f(R), FVector2f(R * 2.f), WaveRed * FLinearColor(1.f, 1.f, 1.f, 0.1f * Haze), FHudPaint::Disc());
		}
		for (int32 i = 0; i < 3; ++i)
		{
			const float K = T * 1.45f - i * 0.2f;
			if (K <= 0.f || K >= 1.f) continue;
			const float Grow = 1.f - FMath::Square(1.f - K);
			P.Ring(Layer + 2, At, 3.f + Reach * Grow, WaveRed * FLinearColor(1.f, 1.f, 1.f, (1.f - i * 0.2f) * (1.f - K * K)), 2.6f - i * 0.4f);
		}
	}
	Out.PopClip();

	// The player, always pointing up
	P.Arrow(Layer + 4, Mid, 17.f, 0.f, FLinearColor(0.f, 0.f, 0.f, 0.8f));
	P.Arrow(Layer + 5, Mid + FVector2f(0.f, 0.5f), 12.f, 0.f, Amber);

	// North, riding on the frame
	const FVector2f NorthAt = ToEdge(Mid + FVector2f(Sn, -Cs) * Edge);
	P.Box(Layer + 5, NorthAt - FVector2f(8.f), FVector2f(16.f), FLinearColor(0.03f, 0.03f, 0.04f, 0.92f), FHudPaint::Disc());
	P.Text(Layer + 6, NorthAt, TEXT("N"), FHudPaint::Plain(8), White, 0.5f, 0.5f);
}

void UMatchHudWidget::PaintStats(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const
{
	const AShooterPlayerState* Mine = GetOwningPlayer() ? GetOwningPlayer()->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (Mine == nullptr) return;
	using namespace HudColor;
	const FHudPaint P(Geometry, Out, BaseFont, bHasFont);
	const bool bMap = MapBrush.GetResourceObject() != nullptr;
	const FVector2f At(Geometry.GetLocalSize().X - Margin - Edge, Margin + (bMap ? Edge + 8.f : 0.f));
	const int32 Kills = FMath::RoundToInt(Mine->GetScore());
	if (StatKills >= 0 && Kills > StatKills) StatPop = Now;
	StatKills = Kills;
	const float Pop = FMath::Clamp(1.f - float(Now - StatPop) / 0.6f, 0.f, 1.f);

	const FVector2f Card((Edge - 6.f) * 0.5f, StatsH);
	for (int32 i = 0; i < 2; ++i)
	{
		const FVector2f C0(At.X + i * (Card.X + 6.f), At.Y);
		const FString Value = FString::FromInt(i == 0 ? Kills : Mine->GetDeaths());
		const FSlateFontInfo NumFont = P.Font(16 + (i == 0 ? FMath::RoundToInt(4.f * Pop) : 0));
		const float Whole = 20.f + 11.f + P.Measure(Value, NumFont).X;
		const FVector2f C = C0 + FVector2f((Card.X + 3.f - Whole) * 0.5f + 10.f, StatsH * 0.5f);   // icon and number, centred as one
		const FLinearColor Tone = i == 0 ? Amber : Red;
		P.Box(Layer, C0, Card, Glass, FHudPaint::Round());
		if (i == 0 && Pop > 0.f) P.Box(Layer, C0, Card, Amber * FLinearColor(1.f, 1.f, 1.f, 0.35f * Pop), FHudPaint::Round());
		P.Box(Layer + 1, C0, FVector2f(3.f, StatsH), Tone);
		if (i == 0)
		{
			P.Ring(Layer + 1, C, 7.f, Amber, 1.8f);
			for (const FVector2f D : { FVector2f(1, 0), FVector2f(-1, 0), FVector2f(0, 1), FVector2f(0, -1) }) P.Line(Layer + 1, { C + D * 4.f, C + D * 10.f }, Amber, 1.8f);
		}
		else P.Skull(Layer + 1, C - FVector2f(7.f, 8.f), 16.f, FLinearColor(0.95f, 0.42f, 0.40f));
		P.Text(Layer + 2, FVector2f(C.X + 21.f, C.Y), Value, NumFont, White, 0.f, 0.5f);
	}
}

void UMatchHudWidget::PaintScore(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const
{
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const AShooterGameState* GS = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	if (PC == nullptr || GS == nullptr) return;
	const FHudPaint P(Geometry, Out, BaseFont, bHasFont);
	using namespace HudColor;
	const FVector2f S = FVector2f(Geometry.GetLocalSize());
	const float Top = 20.f, H = 58.f, TimeW = 150.f, Gap = 5.f, Foot = 4.f;
	const FVector2f TimeAt(S.X * 0.5f - TimeW * 0.5f, Top);
	const FLinearColor Plate(0.018f, 0.018f, 0.026f, 0.8f);
	auto Thin = [](FLinearColor C, float A) { C.A *= A; return C; };

	// ---- time ----
	const int32 Left = FMath::Max(0, FMath::CeilToInt(PC->GetPhaseTimeLeft()));
	const bool bBomb = GS->Search.Phase == ESearchPhase::Planted;
	const bool bLast = Left > 0 && (bBomb || (Left <= 30 && GS->Search.Phase != ESearchPhase::Prepare && GS->Search.Phase != ESearchPhase::RoundOver));
	const float Beat = bLast ? 0.5f + 0.5f * FMath::Cos(float(Now) * UE_TWO_PI) : 0.f;
	P.Panel(Layer, TimeAt, FVector2f(TimeW, H), Plate);
	if (bLast) P.Panel(Layer + 1, TimeAt, FVector2f(TimeW, H), Thin(Red, 0.12f + 0.3f * Beat));
	P.Panel(Layer + 1, FVector2f(TimeAt.X - H * FHudPaint::Slant * 0.5f, Top + H), FVector2f(TimeW, Foot), bLast ? Red : Amber);
	P.Text(Layer + 3, TimeAt + FVector2f(TimeW, H) * 0.5f, FString::Printf(TEXT("%02d:%02d"), Left / 60, Left % 60), P.Font(29), bLast ? FMath::Lerp(Red, White, 0.35f + 0.4f * Beat) : White, 0.5f, 0.5f);
	if (!PC->IsTeamMatch()) return;

	const AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>();
	const ETeam MyTeam = Mine ? Mine->GetTeam() : ETeam::ET_NoTeam;
	const int32 Scores[2] = { FMath::RoundToInt(GS->GreenTeamScore), FMath::RoundToInt(GS->GreyTeamScore) };
	const float W = 262.f, FaceW = 66.f, ScoreW = 92.f;
	for (int32 i = 0; i < 2; ++i)
	{
		const ETeam Team = i == 0 ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam;
		const FLinearColor C = HudColor::Team(Team);
		const bool bMine = Team == MyTeam, bAhead = Scores[i] >= Scores[1 - i];
		if (TeamShown[i] >= 0 && Scores[i] > TeamShown[i]) TeamPop[i] = Now;
		TeamShown[i] = Scores[i];
		const float Since = float(Now - TeamPop[i]), Pop = FMath::Square(FMath::Clamp(1.f - Since / 0.8f, 0.f, 1.f));
		// From the clock outwards: score, name, face
		const float In = i == 0 ? TimeAt.X - Gap : TimeAt.X + TimeW + Gap, Dir = i == 0 ? -1.f : 1.f;
		auto Part = [&](float From, float Width) { return FVector2f(i == 0 ? In - From - Width : In + From, Top); };
		auto Sides = [&](int32 L, float From, float Width, const FLinearColor& Inner, const FLinearColor& Outer) { P.Panel(L, Part(From, Width), FVector2f(Width, H), i == 0 ? Outer : Inner, i == 0 ? Inner : Outer); };

		Sides(Layer, 0.f, W - FaceW, Plate, Thin(Plate, 0.72f));
		Sides(Layer + 1, 0.f, W - FaceW, Thin(C, 0.34f + 0.5f * Pop), Thin(C, 0.04f));
		// The number stands on its own plate in the team's colour, full when it is yours
		Sides(Layer + 2, 0.f, ScoreW, Thin(C, bMine ? 0.62f : 0.3f), Thin(C, bMine ? 0.22f : 0.1f));
		P.Text(Layer + 4, Part(0.f, ScoreW) + FVector2f(ScoreW * 0.5f, H * 0.5f), FString::FromInt(Scores[i]), P.Font(34 + FMath::RoundToInt(12.f * Pop)), bAhead ? White : Thin(White, 0.66f), 0.5f, 0.5f);
		const float TextX = In + Dir * (ScoreW + 14.f);
		P.Text(Layer + 4, FVector2f(TextX, Top + H * 0.5f - (bMine ? 8.f : 0.f)), i == 0 ? TEXT("GREEN") : TEXT("GREY"), P.Font(17), FMath::Lerp(C, White, 0.25f), i == 0 ? 1.f : 0.f, 0.5f);
		if (bMine) P.Text(Layer + 4, FVector2f(TextX - Dir * 1.f, Top + H * 0.5f + 13.f), !GS->IsSearch() ? TEXT("YOUR TEAM") : Team == AShooterGameState::Attackers ? TEXT("YOU ATTACK") : TEXT("YOU DEFEND"), FHudPaint::Plain(9), Amber, i == 0 ? 1.f : 0.f, 0.5f);

		// Face, looking at the other side
		const FVector2f FaceAt = Part(W - FaceW + 3.f, FaceW - 3.f);
		const FVector2f FaceSize(FaceW - 3.f, H);
		P.Panel(Layer, FaceAt, FaceSize, Plate);
		if (TeamFaces[i].GetResourceObject())
		{
			const float O = H * FHudPaint::Slant / FaceSize.X * 0.5f;
			const float V0 = i == 0 ? 0.262f : 0.297f, Size = 0.27f, U0 = 0.545f;
			auto UV = [&](float X, float Y) { return FVector2f(U0 + Size * (i == 0 ? 1.f - X : X), V0 + Size * Y); };
			const FVector2f UVs[] = { UV(O, 0.f), UV(1.f + O, 0.f), UV(-O, 1.f), UV(1.f - O, 1.f) };
			P.Panel(Layer + 1, FaceAt, FaceSize, FLinearColor::White, FLinearColor::White, &TeamFaces[i], UVs);
		}
		P.Panel(Layer + 2, FaceAt, FaceSize, Thin(C, i == 0 ? 0.05f : 0.3f), Thin(C, i == 0 ? 0.3f : 0.05f));

		// Foot: how close this side is to the leader
		const float Share = float(Scores[i]) / FMath::Max3(1, Scores[0], Scores[1]);
		TeamShare[i] = FMath::FInterpTo(TeamShare[i], Share, FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f), 5.f);
		const float Shift = H * FHudPaint::Slant * 0.5f, Long = W * TeamShare[i];
		P.Panel(Layer + 1, FVector2f((i == 0 ? In - W : In) - Shift, Top + H), FVector2f(W, Foot), Thin(C, 0.22f));
		if (Long > 1.f) P.Panel(Layer + 2, FVector2f((i == 0 ? In - Long : In) - Shift, Top + H), FVector2f(Long, Foot), C);

		// A point: light runs outwards over the whole wing
		if (Since < 0.6f)
		{
			const float At = FMath::Lerp(-60.f, W, Since / 0.6f), From = FMath::Max(At, 0.f), To = FMath::Min(At + 60.f, W);
			if (To > From) Sides(Layer + 3, From, To - From, Thin(White, 0.f), Thin(White, 0.45f * (1.f - Since / 0.6f)));
		}
	}
}

void UMatchHudWidget::PaintKill(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const
{
	const AShooterHud* Hud = GetOwningPlayer() ? Cast<AShooterHud>(GetOwningPlayer()->GetHUD()) : nullptr;
	const float Age = Hud ? float(FPlatformTime::Seconds() - Hud->LastKillTime) : 100.f;
	if (Age > 1.8f || Age < 0.f) return;
	using namespace HudColor;
	FHudPaint P(Geometry, Out, BaseFont, bHasFont);
	P.Alpha = FMath::Clamp(Age < 0.15f ? Age / 0.15f : 1.f - (Age - 1.3f) / 0.5f, 0.f, 1.f);
	// Right under the kills and deaths
	const float Bottom = Margin + (MapBrush.GetResourceObject() ? Edge + 8.f : 0.f) + StatsH;
	const FVector2f At(Geometry.GetLocalSize().X - Margin, Bottom + 17.f);
	P.Text(Layer + 1, At, Hud->bLastKillHeadShot ? TEXT("+1 HEADSHOT") : TEXT("+1 ELIMINATION"), P.Font(13), Hud->bLastKillHeadShot ? FLinearColor(1.f, 0.25f, 0.2f) : Amber, 1.f, 0.5f);
}
