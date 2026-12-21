// The upper part of the match HUD: minimap, time with the scores beside it, and the message about a kill.

#include "MatchHudWidget.h"
#include "HudPaint.h"
#include "MatchBoardWidget.h"
#include "Shooter/Input/ShooterBindings.h"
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
	MapTitle = Map == TEXT("OilTown") ? TEXT("OIL TOWN") : TEXT("AIRFIELD");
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

void UMatchHudWidget::ToggleMap()
{
	if (MapBrush.GetResourceObject() == nullptr) return;
	AShooterCharacter* Mine = Cast<AShooterCharacter>(GetOwningPlayerPawn());
	if (!bMapOpen && Mine && Mine->IsAiming()) return;
	bMapOpen = !bMapOpen;
	MapOpenedAt = GetWorld()->GetTimeSeconds();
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

	// Fighting needs the screen: shooting or aiming puts the big map away
	AShooterCharacter* Mine = Cast<AShooterCharacter>(PC->GetPawn());
	if (bMapOpen && Mine && (Mine->IsAiming() || Mine->GetLastShotTime() > MapOpenedAt)) bMapOpen = false;
	// A spring, so pressing the key again half way turns it round smoothly. A touch too far on the way out, straight home on the way back
	const float Pull = bMapOpen ? 12.5f : 15.f, Calm = bMapOpen ? 0.8f : 1.f;
	for (float Left = Dt; Left > 0.f; Left -= 1.f / 240.f)
	{
		const float Step = FMath::Min(Left, 1.f / 240.f);
		MapPush += (Pull * Pull * ((bMapOpen ? 1.f : 0.f) - MapOpen) - 2.f * Calm * Pull * MapPush) * Step;
		MapOpen += MapPush * Step;
	}
	if (!bMapOpen && MapOpen < 0.002f) { MapOpen = 0.f; MapPush = 0.f; }
	const float K = FMath::Clamp(MapOpen, 0.f, 1.f);
	MapShow = FMath::FInterpConstantTo(MapShow, bMapOpen && MapOpen > 0.6f ? 1.f : 0.f, Dt, bMapOpen ? 1.25f : 7.f);
	auto Late = [&](float From, float To) { const float T = FMath::Clamp((MapShow - From) / (To - From), 0.f, 1.f); return 1.f - FMath::Cube(1.f - T); };

	const FVector2f S = FVector2f(Geometry.GetLocalSize());
	const float Side = FMath::Lerp(Edge, FMath::Min(S.Y * 0.8f, S.X * 0.62f), MapOpen);
	const FVector2f Corner(S.X - Margin - Edge * 0.5f, Margin + Edge * 0.5f);
	const FVector2f Mid = FMath::Lerp(Corner, S * 0.5f + FVector2f(0.f, 12.f), MapOpen) + FVector2f(0.f, 46.f * FMath::Sin(UE_PI * K));   // swings down a little on its way
	const FVector2f Pos = Mid - FVector2f(Side * 0.5f);
	const float Mark = FMath::Lerp(1.f, 1.5f, K);   // the marks grow with it
	if (K > 0.f)
	{
		Layer += 30;   // over everything else on the screen, which goes dark behind it
		P.Box(Layer - 1, FVector2f(-S.X, 0.f), FVector2f(S.X * 3.f, S.Y), FLinearColor(0.004f, 0.004f, 0.007f, 0.62f * K));
	}

	// Round the player and turning with the view in the corner; the whole level with north up when it is open
	const float Range = FMath::Exp(FMath::Lerp(FMath::Loge(MapRange), FMath::Loge(MapSize * 0.5f), K));
	const FVector2D ViewAt = FMath::Lerp(MapAt, MapCenter, double(FMath::SmoothStep(0.f, 1.f, K)));
	const float Scale = Side * 0.5f / Range;
	const float Yaw = FMath::DegreesToRadians(PC->PlayerCameraManager->GetCameraRotation().Yaw);
	const float Turn = -FMath::UnwindRadians(Yaw) * (1.f - K);
	const float Sn = FMath::Sin(Turn), Cs = FMath::Cos(Turn);
	auto ToMap = [&](const FVector2D& World)
	{
		const FVector2f D(float(World.Y - ViewAt.Y) * Scale, -float(World.X - ViewAt.X) * Scale);
		return Mid + FVector2f(D.X * Cs - D.Y * Sn, D.X * Sn + D.Y * Cs);
	};
	auto ToEdge = [&](FVector2f At)
	{
		// A little rounder than the frame, so nothing sticks out of its corners
		const FVector2f D = At - Mid;
		const float Over = FMath::Pow(FMath::Pow(FMath::Abs(D.X), 5.f) + FMath::Pow(FMath::Abs(D.Y), 5.f), 0.2f) / (Side * 0.5f - 10.f);
		return Over > 1.f ? Mid + D / Over : At;
	};

	// Soft shadow, then the map itself: the material turns, rounds and shades it
	for (int32 i = 0; i < 4; ++i)
	{
		const float Soft = (i * 2.f) * (1.f + 3.f * K);
		const FSlateRoundedBoxBrush Shade(FLinearColor::White, 21.f + Soft);
		P.Box(Layer, Pos - FVector2f(1.f + Soft, Soft * 0.75f), FVector2f(Side + 2.f + Soft * 2.f), FLinearColor(0.f, 0.f, 0.f, 0.16f), &Shade);
	}
	if (MapLook)
	{
		const FVector2D From((ViewAt.Y - MapCenter.Y) / MapSize + 0.5, 0.5 - (ViewAt.X - MapCenter.X) / MapSize);
		MapLook->SetVectorParameterValue(TEXT("At"), FLinearColor(From.X, From.Y, 0.f, 0.f));
		MapLook->SetVectorParameterValue(TEXT("Turn"), FLinearColor(Sn, Cs, 0.f, 0.f));
		MapLook->SetScalarParameterValue(TEXT("Span"), Range * 2.f / MapSize);
		MapLook->SetScalarParameterValue(TEXT("Px"), Side);
		MapLook->SetScalarParameterValue(TEXT("Light"), FMath::Lerp(1.f, 1.55f, K));   // easier to read when it is big
	}
	P.Box(Layer, Pos, FVector2f(Side), FLinearColor::White, &MapBrush);
	const FVector2f Here = ToMap(MapAt);
	auto Clip = [&]() { Out.PushClip(FSlateClippingZone(Geometry.MakeChild(FVector2f(Side - 4.f), FSlateLayoutTransform(Pos + FVector2f(2.f))))); };

	if (MapShow > 0.f)
	{
		Clip();
		// Fine squares, drawn from the middle outwards
		const float Drawn = Side * 0.5f * Late(0.f, 0.55f);
		for (int32 i = 1; i < 6; ++i)
		{
			const float At = Side * (i / 6.f - 0.5f);
			const FLinearColor Fine(1.f, 0.96f, 0.9f, 0.075f);
			P.Box(Layer + 1, Mid + FVector2f(At - 0.5f, -Drawn), FVector2f(1.f, Drawn * 2.f), Fine);
			P.Box(Layer + 1, Mid + FVector2f(-Drawn, At - 0.5f), FVector2f(Drawn * 2.f, 1.f), Fine);
		}
		// One scan runs out from the player over the whole level
		const float Scan = Late(0.f, 1.f);
		if (bMapOpen && Scan < 1.f)
		{
			for (int32 i = 0; i < 9; ++i)
			{
				const float R = Side * 1.25f * Scan - i * 7.f;
				if (R > 2.f) P.Ring(Layer + 1, Here, R, Amber * FLinearColor(1.f, 1.f, 1.f, (i == 0 ? 0.75f : 0.17f * (1.f - i / 9.f)) * (1.f - Scan * Scan)), i == 0 ? 2.f : 7.f);
			}
		}
		Out.PopClip();
	}

	// What the player sees
	const float HalfView = FMath::DegreesToRadians(FMath::Clamp(PC->PlayerCameraManager->GetFOVAngle(), 10.f, 120.f) * 0.5f);
	auto Look = [&](float Aside) { return FVector2f(FMath::Sin(Yaw + Turn + Aside), -FMath::Cos(Yaw + Turn + Aside)); };
	for (const float Which : { -1.f, 1.f })
	{
		const FVector2f Way = Look(HalfView * Which);
		P.Line(Layer + 1, { Here + Way * 12.f * Mark, Here + Way * FMath::Lerp(46.f, 84.f, K) }, FLinearColor(1.f, 1.f, 1.f, 0.22f * (1.f - 0.5f * K)), 1.5f);
	}
	if (K > 0.f)
	{
		const FLinearColor Near = Amber * FLinearColor(1.f, 1.f, 1.f, 0.42f * K), Far = Amber * FLinearColor(1.f, 1.f, 1.f, 0.f);
		constexpr int32 Slices = 8;
		for (int32 i = 0; i < Slices; ++i)
		{
			const FVector2f A = Here + Look(HalfView * (2.f * i / Slices - 1.f)) * 92.f, B = Here + Look(HalfView * (2.f * (i + 1) / Slices - 1.f)) * 92.f;
			P.Quad(Layer + 1, { Here, A, B, B }, { Near, Far, Far, Far });
		}
	}

	const AShooterPlayerState* MyState = PC->GetPlayerState<AShooterPlayerState>();
	const ETeam MyTeam = MyState ? MyState->GetTeam() : ETeam::ET_NoTeam;
	auto FlagMark = [&](const FVector& At, ETeam Team, bool bHome)
	{
		const FVector2f M = ToEdge(ToMap(FVector2D(At)));
		const FLinearColor C = Team == ETeam::ET_GreenTeam ? TeamGreen : White;
		if (bHome) { P.Ring(Layer + 1, M, 8.f * Mark, C, 2.f); return; }
		P.Box(Layer + 3, M + FVector2f(-5.f, -9.f) * Mark, FVector2f(2.f, 16.f) * Mark, FLinearColor(0.f, 0.f, 0.f, 0.8f));
		P.Box(Layer + 4, M + FVector2f(-4.f, -8.f) * Mark, FVector2f(11.f, 8.f) * Mark, C);
	};
	for (TActorIterator<AFlagZone> It(GetWorld()); It; ++It) FlagMark(It->GetActorLocation(), It->Team, true);
	for (TActorIterator<AFlag> It(GetWorld()); It; ++It)
	{
		if (!It->IsHidden()) FlagMark(It->GetActorLocation(), It->GetTeam(), false);
	}

	PaintSearchMap(P, Layer + 1, [&](const FVector& At) { return ToEdge(ToMap(FVector2D(At))); }, Now, Mark);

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
			P.Arrow(Layer + 2, M, 13.f * Mark, FMath::DegreesToRadians(Other->GetActorRotation().Yaw) + Turn, FLinearColor(0.f, 0.f, 0.f, 0.75f));
			P.Arrow(Layer + 3, M, 9.f * Mark, FMath::DegreesToRadians(Other->GetActorRotation().Yaw) + Turn, HudColor::Friend);
			if (const float Named = Late(0.35f, 0.8f); Named > 0.f)
			{
				FSlateFontInfo Small = FHudPaint::Plain(9);
				Small.OutlineSettings.OutlineSize = 1;
				Small.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.8f * Named);
				P.Text(Layer + 4, M + FVector2f(0.f, 12.f), PS->GetPlayerName(), Small, White * FLinearColor(1.f, 1.f, 1.f, 0.9f * Named), 0.5f, 0.f);
			}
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
	Clip();
	for (auto It = ShotWaves.CreateIterator(); It; ++It)
	{
		const float T = (World - It->Value.Start) / MatchMap::WaveSeconds;
		if (T < 0.f || T >= 1.f) { if (!It->Key.IsValid()) It.RemoveCurrent(); continue; }
		const FVector2f At = ToMap(It->Value.At);
		const float Reach = MatchMap::WaveReach * Scale;
		const FLinearColor WaveRed(1.f, 0.035f, 0.025f, 1.f);
		if (FMath::Max(FMath::Abs(At.X - Mid.X), FMath::Abs(At.Y - Mid.Y)) > Side * 0.5f + Reach * 0.5f) continue;
		// Soft red haze, then three rings running out of it
		const float Haze = FMath::Sin(UE_PI * FMath::Min(1.f, T * 1.15f));
		for (int32 i = 1; i <= 5; ++i)
		{
			const float R = Reach * 0.62f * i / 5.f;
			P.Box(Layer + 1, At - FVector2f(R), FVector2f(R * 2.f), WaveRed * FLinearColor(1.f, 1.f, 1.f, 0.1f * Haze), FHudPaint::Disc());
		}
		for (int32 i = 0; i < 3; ++i)
		{
			const float Out01 = T * 1.45f - i * 0.2f;
			if (Out01 <= 0.f || Out01 >= 1.f) continue;
			const float Grow = 1.f - FMath::Square(1.f - Out01);
			P.Ring(Layer + 2, At, 3.f + Reach * Grow, WaveRed * FLinearColor(1.f, 1.f, 1.f, (1.f - i * 0.2f) * (1.f - Out01 * Out01)), 2.6f - i * 0.4f);
		}
	}
	Out.PopClip();

	// The player: pointing up in the corner, the way they look on the big map
	if (K > 0.f)
	{
		const float Beat = FMath::Frac(float(Now) * 0.7f);
		P.Ring(Layer + 3, Here, 12.f + 20.f * Beat, Amber * FLinearColor(1.f, 1.f, 1.f, 0.8f * K * FMath::Square(1.f - Beat)), 2.f);
	}
	P.Arrow(Layer + 4, Here, 17.f * Mark, Yaw + Turn, FLinearColor(0.f, 0.f, 0.f, 0.8f));
	P.Arrow(Layer + 5, Here + FVector2f(0.f, 0.5f), 12.f * Mark, Yaw + Turn, Amber);

	// North, riding on the frame
	const FVector2f NorthAt = ToEdge(Mid + FVector2f(Sn, -Cs) * Side);
	P.Box(Layer + 5, NorthAt - FVector2f(8.f), FVector2f(16.f), FLinearColor(0.03f, 0.03f, 0.04f, 0.92f), FHudPaint::Disc());
	P.Text(Layer + 6, NorthAt, TEXT("N"), FHudPaint::Plain(8), White, 0.5f, 0.5f);

	if (MapShow <= 0.f) return;
	// Corners closing in on the frame, the name of the place running in above, what the marks mean below
	const float In = Late(0.f, 0.5f);
	const float Gap = FMath::Lerp(34.f, 9.f, In), Arm = 30.f * In;
	for (const float X : { -1.f, 1.f })
	{
		for (const float Y : { -1.f, 1.f })
		{
			const FVector2f C = Mid + FVector2f(X, Y) * (Side * 0.5f + Gap);
			P.Line(Layer + 5, { C - FVector2f(X * Arm, 0.f), C, C - FVector2f(0.f, Y * Arm) }, Amber * FLinearColor(1.f, 1.f, 1.f, In), 2.5f);
		}
	}
	const float Word = Late(0.12f, 0.6f);
	auto Faded = [&](int32 Size) { FSlateFontInfo F = P.Font(Size); F.OutlineSettings.OutlineColor.A *= Word; return F; };
	const float Top = Pos.Y - 22.f, Bottom = Pos.Y + Side + 24.f;
	P.Text(Layer + 6, FVector2f(Pos.X + 6.f - 40.f * (1.f - Word), Top), MapTitle, Faded(24), White * FLinearColor(1.f, 1.f, 1.f, Word), 0.f, 1.f);
	P.Text(Layer + 6, FVector2f(Pos.X + Side - 6.f + 40.f * (1.f - Word), Top - 3.f), UMatchBoardWidget::ModeName(this), Faded(13), Amber * FLinearColor(1.f, 1.f, 1.f, Word), 1.f, 1.f);

	const float Foot = Late(0.3f, 0.85f);
	const FLinearColor Faint = Muted * FLinearColor(1.f, 1.f, 1.f, Foot);
	const FSlateFontInfo Small = FHudPaint::Plain(10);
	float X = Pos.X + 14.f;
	P.Arrow(Layer + 6, FVector2f(X, Bottom), 11.f, 0.f, Amber * FLinearColor(1.f, 1.f, 1.f, Foot));
	X += 14.f; X += P.Text(Layer + 6, FVector2f(X, Bottom), TEXT("YOU"), Small, Faint, 0.f, 0.5f).X + 26.f;
	if (MyTeam != ETeam::ET_NoTeam)
	{
		P.Arrow(Layer + 6, FVector2f(X, Bottom), 11.f, 0.f, HudColor::Friend * FLinearColor(1.f, 1.f, 1.f, Foot));
		X += 14.f; X += P.Text(Layer + 6, FVector2f(X, Bottom), TEXT("TEAM"), Small, Faint, 0.f, 0.5f).X + 26.f;
	}
	P.Ring(Layer + 6, FVector2f(X, Bottom), 5.f, FLinearColor(1.f, 0.05f, 0.035f, Foot), 2.f);
	X += 14.f; P.Text(Layer + 6, FVector2f(X, Bottom), TEXT("GUNFIRE"), Small, Faint, 0.f, 0.5f);
	const FString Key = ShooterBindings::PromptFor(this, TEXT("Map"));
	const FVector2f Shut = P.Text(Layer + 6, FVector2f(Pos.X + Side - 6.f, Bottom), TEXT("CLOSE"), Small, Faint, 1.f, 0.5f);
	const float Wide = FMath::Max(22.f, P.Measure(Key, Small).X + 12.f);
	const FVector2f Cap(Pos.X + Side - 14.f - Shut.X - Wide, Bottom - 11.f);
	P.Box(Layer + 5, Cap, FVector2f(Wide, 22.f), White * FLinearColor(1.f, 1.f, 1.f, 0.92f * Foot), FHudPaint::Round());
	P.Text(Layer + 6, Cap + FVector2f(Wide * 0.5f, 11.f), Key, Small, FLinearColor(0.02f, 0.02f, 0.03f, Foot), 0.5f, 0.5f);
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
	// One small bar: face, score, time, score, face
	const float Top = 24.f, H = 38.f, TimeW = 100.f, ScoreW = 54.f, FaceR = 25.f;
	const float MidX = S.X * 0.5f, MidY = Top + H * 0.5f;
	const bool bTeams = PC->IsTeamMatch();
	const float HalfW = TimeW * 0.5f + (bTeams ? ScoreW + FaceR : 0.f);
	auto Thin = [](FLinearColor C, float A) { C.A *= A; return C; };
	const FVector2f BarAt(MidX - HalfW, Top), BarSize(HalfW * 2.f, H);
	P.Box(Layer, BarAt, BarSize, FLinearColor(0.02f, 0.02f, 0.03f, 0.74f), FHudPaint::Disc());

	// ---- time ----
	const int32 Left = FMath::Max(0, FMath::CeilToInt(PC->GetPhaseTimeLeft()));
	const bool bBomb = GS->Search.Phase == ESearchPhase::Planted;
	const bool bLast = Left > 0 && (bBomb || (Left <= 30 && GS->Search.Phase != ESearchPhase::Prepare && GS->Search.Phase != ESearchPhase::RoundOver));
	const float Beat = bLast ? 0.5f + 0.5f * FMath::Cos(float(Now) * UE_TWO_PI) : 0.f;
	if (bLast) P.Fade(Layer + 1, FVector2f(MidX - TimeW * 0.5f, Top), FVector2f(TimeW, H), Thin(Red, 0.3f + 0.4f * Beat), { 0.f, 1.f, 1.f, 0.f });
	P.Text(Layer + 3, FVector2f(MidX, MidY), FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60), P.Font(19), bLast ? FMath::Lerp(Red, White, 0.45f + 0.4f * Beat) : White, 0.5f, 0.5f);
	if (!bTeams) return;

	const AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>();
	const ETeam MyTeam = Mine ? Mine->GetTeam() : ETeam::ET_NoTeam;
	const int32 Scores[2] = { FMath::RoundToInt(GS->GreenTeamScore), FMath::RoundToInt(GS->GreyTeamScore) };
	for (int32 i = 0; i < 2; ++i)
	{
		const ETeam Team = i == 0 ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam;
		const FLinearColor C = HudColor::Team(Team);
		const bool bMine = Team == MyTeam, bAhead = Scores[i] >= Scores[1 - i];
		if (TeamShown[i] >= 0 && Scores[i] > TeamShown[i]) TeamPop[i] = Now;
		TeamShown[i] = Scores[i];
		const float Since = float(Now - TeamPop[i]), Pop = FMath::Square(FMath::Clamp(1.f - Since / 0.8f, 0.f, 1.f));
		const float Dir = i == 0 ? -1.f : 1.f, In = MidX + Dir * TimeW * 0.5f, ScoreX = In + Dir * ScoreW * 0.5f;
		const FVector2f Face(In + Dir * (ScoreW + FaceR), MidY);

		// The team's colour comes in from its face and lights up with a point
		P.Fade(Layer + 1, FVector2f(i == 0 ? In - ScoreW - FaceR : In, Top), FVector2f(ScoreW + FaceR, H), Thin(C, 0.42f + 0.5f * Pop), i == 0 ? std::initializer_list<float>{ 1.f, 0.f } : std::initializer_list<float>{ 0.f, 1.f });
		P.Text(Layer + 3, FVector2f(ScoreX - Dir * 2.f, MidY), FString::FromInt(Scores[i]), P.Font(23 + FMath::RoundToInt(8.f * Pop)), bAhead ? White : Thin(White, 0.62f), 0.5f, 0.5f);
		// How close this side is to the leader
		const float Share = float(Scores[i]) / FMath::Max3(1, Scores[0], Scores[1]);
		TeamShare[i] = FMath::FInterpTo(TeamShare[i], Share, FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f), 5.f);
		const float Long = (ScoreW - 8.f) * TeamShare[i];
		if (Long > 1.f) P.Box(Layer + 2, FVector2f(i == 0 ? In - Long : In, Top + H - 2.5f), FVector2f(Long, 2.5f), C);

		// Faces look at each other. Yours has the bright ring
		P.Box(Layer + 2, Face - FVector2f(FaceR + 2.f), FVector2f(FaceR * 2.f + 4.f), FLinearColor(0.02f, 0.02f, 0.03f, 0.92f), FHudPaint::Disc());
		if (TeamFaces[i].GetResourceObject()) P.Portrait(Layer + 3, Face, FaceR, TeamFaces[i], FVector2f(0.68f, i == 0 ? 0.397f : 0.432f), 0.142f, i == 0, bMine ? 1.f : 0.72f);
		P.Ring(Layer + 4, Face, FaceR, bMine ? FMath::Lerp(Amber, White, Pop) : Thin(FMath::Lerp(C, White, Pop), 0.75f), bMine ? 3.f : 2.f);
		if (Since < 0.6f) P.Ring(Layer + 4, Face, FaceR + 16.f * Since / 0.6f, Thin(bMine ? Amber : C, 1.f - Since / 0.6f), 2.f);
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
	P.Text(Layer + 1, At, Hud->bLastKillMate ? TEXT("TEAMMATE KILLED") : Hud->bLastKillHeadShot ? TEXT("+1 HEADSHOT") : TEXT("+1 ELIMINATION"), P.Font(13), Hud->bLastKillMate || Hud->bLastKillHeadShot ? FLinearColor(1.f, 0.25f, 0.2f) : Amber, 1.f, 0.5f);
}
