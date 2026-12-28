#include "MatchIntro.h"
#include "CharacterOverlay.h"
#include "HudPaint.h"
#include "MatchBoardWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameState.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/CaptureTheFlag/FlagZone.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Loadout/GunClasses.h"
#include "Shooter/Loadout/PlayerGuns.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Search/SpectateCamera.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterHud.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"

namespace MatchIntro
{
	// The look at the town from above: a slow turn around its middle
	const FVector Middle(-10000.0, -3300.0, 0.0);
	constexpr float Distance = 11800.f;
	constexpr float Pitch = -45.f;
	constexpr float Yaw = 258.f;
	constexpr float YawSpeed = 2.2f;
	constexpr float Fov = 58.f;

	FString Goal(const FString& Mode)
	{
		if (Mode.Contains(TEXT("DESTROY"))) return TEXT("First to 6. One life per round. Friendly fire is on");
		if (Mode.Contains(TEXT("FLAG"))) return TEXT("Steal the enemy flag and bring it to your base");
		return TEXT("Most kills wins");
	}
	float Smooth(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * T * (T * (T * 6.f - 15.f) + 10.f); }
}

AMatchIntroCamera::AMatchIntroCamera()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;   // after the soldier has moved
	SetReplicates(false);
	GetCameraComponent()->bConstrainAspectRatio = false;
	// The fall is fast enough to smear the whole picture
	GetCameraComponent()->PostProcessSettings.bOverride_MotionBlurAmount = true;
	GetCameraComponent()->PostProcessSettings.MotionBlurAmount = 0.12f;
}

AMatchIntroCamera* AMatchIntroCamera::Begin(AShooterPlayerController* Player)
{
	if (Player == nullptr || !Player->IsLocalController() || FParse::Param(FCommandLine::Get(), TEXT("NoIntro"))) return nullptr;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	AMatchIntroCamera* Cam = Player->GetWorld()->SpawnActor<AMatchIntroCamera>(Params);
	if (Cam == nullptr) return nullptr;
	Cam->Player = Player;
	Cam->FrameTown();
	Cam->Tick(0.f);
	Cam->MakeScreen();
	return Cam;
}

void AMatchIntroCamera::BeginRespawn(AShooterPlayerController* Player)
{
	if (Player == nullptr || !Player->IsLocalController() || FParse::Param(FCommandLine::Get(), TEXT("NoIntro"))) return;
	// Killed while still diving
	if (IsValid(Player->Intro)) Player->Intro->Finish();
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	AMatchIntroCamera* Cam = Player->GetWorld()->SpawnActor<AMatchIntroCamera>(Params);
	if (Cam == nullptr) return;
	Cam->Player = Player;
	Cam->bRespawn = true;
	Cam->DiveLength = RespawnDiveSeconds;
	Cam->HeightShare = 0.f;
	Cam->FrameTown();
	// Of the two long sides of the town the one that needs less turning
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Cam->LookYaw, Player->GetControlRotation().Yaw)) > 90.f) Cam->LookYaw += 180.f;
	Player->Intro = Cam;
}

void AMatchIntroCamera::FrameTown()
{
	Middle = MatchIntro::Middle;
	Distance = MatchIntro::Distance;
	LookPitch = MatchIntro::Pitch;
	LookYaw = MatchIntro::Yaw;
	if (UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("OilTown"))
	{
		Middle = FVector::ZeroVector;
		Distance = 17000.f;
		LookPitch = -55.f;
		LookYaw = 180.f;
		return;
	}
	if (UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("BlackIce"))
	{
		// Flat enough for the mountains and the sky behind the station
		Middle = FVector(0.f, -300.f, 0.f);
		Distance = 15500.f;
		LookPitch = -38.f;
		LookYaw = 180.f;
		return;
	}
	if (UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("Airfield"))
	{
		// From the runway over the hangars to the town, the canyon behind it
		Middle = FVector(-9300.f, 1400.f, 0.f);
		Distance = 17500.f;
		LookPitch = -40.f;
		LookYaw = -90.f;
		return;
	}
	if (UGameplayStatics::GetCurrentLevelName(this, true) == TEXT("LaunchSite"))
	{
		// From the south, over the pad to the rail line
		Middle = FVector(4400.f, 3600.f, 0.f);
		Distance = 18500.f;
		LookPitch = -40.f;
		LookYaw = 0.f;
		return;
	}
	// With flags to steal, both bases belong in the picture
	TArray<AActor*> Bases;
	UGameplayStatics::GetAllActorsOfClass(this, AFlagZone::StaticClass(), Bases);
	if (Bases.Num() < 2) return;
	const FVector A = Bases[0]->GetActorLocation(), B = Bases[1]->GetActorLocation();
	Middle = (A + B) * 0.5;
	Distance = FMath::Max(Distance, FVector::Dist2D(A, B) * 1.12f);
	LookPitch = -54.f;
	// From the side, so one base is left and the other right
	LookYaw = (B - A).Rotation().Yaw + 90.f;
}

void AMatchIntroCamera::MakeScreen()
{
	Screen = CreateWidget<UMatchIntroWidget>(Player, UMatchIntroWidget::StaticClass());
	if (Screen == nullptr) return;
	Screen->Camera = this;
	if (UObject* Letters = LoadObject<UObject>(nullptr, TEXT("/Game/Fonts/SpaceMission-rgyw9_Font.SpaceMission-rgyw9_Font")))
	{
		Screen->BaseFont = FSlateFontInfo(Letters, 20);
		Screen->bHasFont = true;
	}
	Screen->SetVisibility(ESlateVisibility::HitTestInvisible);
	Screen->AddToViewport(5);
}

void AMatchIntroCamera::HideHud(bool bHide) const
{
	AShooterHud* Hud = Cast<AShooterHud>(Player->GetHUD());
	if (Hud && Hud->CharaterOverlay) Hud->CharaterOverlay->SetVisibility(bHide ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
}

void AMatchIntroCamera::WatchFrom(float Seconds)
{
	FromRotation = FRotator(LookPitch, LookYaw + Seconds * MatchIntro::YawSpeed, 0.f);
	FromLocation = Middle - FromRotation.Vector() * Distance;
	FromFov = MatchIntro::Fov;
}

void AMatchIntroCamera::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!IsValid(Player)) { Destroy(); return; }
	Age += DeltaTime;
	if (!IsDiving()) ChooseClass();
	if (bRespawn && !bWatching)
	{
		// A moment with the body first
		if (Age < BodySeconds) return;
		if (Player->PlayerCameraManager) BodyView = Player->PlayerCameraManager->GetCameraCacheView();
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Rise"), 0.4f);
		MakeScreen();
	}
	bWatching = true;
	if (Player->GetViewTarget() != this) Player->SetViewTarget(this);
	HideHud(true);
	SpotEnemies();

	if (!IsDiving())
	{
		WatchFrom(Age);
		const float Rise = bRespawn ? FMath::Clamp((Age - BodySeconds) / RiseSeconds, 0.f, 1.f) : 1.f;
		if (Rise < 1.f) Fly(BodyView, 1.f - Rise);
		else
		{
			HeightShare = 1.f;
			SetActorLocationAndRotation(FromLocation, FromRotation);
			GetCameraComponent()->SetFieldOfView(FromFov);
		}

		const int32 Left = FMath::CeilToInt(bRespawn ? GetRespawnLeft() : Player->GetPhaseTimeLeft());
		if (!bRespawn && Left != LastBeep && Left > 0 && Left <= 3)
		{
			if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Round_Count"), 1.15f - 0.15f * Left);
		}
		LastBeep = Left;
		AShooterCharacter* Mine = Cast<AShooterCharacter>(Player->GetPawn());
		if (Mine && !Mine->IsElimed()) StartDive(Mine);
		// Came in the middle of a round: after a look at the town, watch a teammate until the next one
		else if (!bRespawn && Age > 4.5f && Player->SideChoice == nullptr && Player->GetPawn() == nullptr && ASpectateCamera::AnybodyToWatch(Player))
		{
			AShooterPlayerController* Viewer = Player;
			Finish();
			ASpectateCamera::Begin(Viewer);
		}
		return;
	}

	AShooterCharacter* Pawn = Cast<AShooterCharacter>(Soldier.Get());
	DiveTime += DeltaTime;
	// In a hurry: jump drops straight into the soldier
	const bool bSkip = bRespawn && DiveTime > 0.1f && (Player->WasInputKeyJustPressed(EKeys::SpaceBar) || Player->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom));
	if (Pawn == nullptr || Pawn != Player->GetPawn() || Pawn->IsElimed() || bSkip || DiveTime >= DiveLength) { Finish(); return; }

	// Where the soldier's own camera is right now: that is where this ends
	FMinimalViewInfo End;
	Pawn->CalcCamera(DeltaTime, End);
	Fly(End, GetDive());
	// Into first person the last metres go through the own head: the body and the guns it carries leave this view before the camera gets there.
	// Over the shoulder the soldier is what the dive ends on, and stays in sight all the way
	const bool bOwnEyes = Pawn->IsInFirstPersonView();
	if (!bOwnEyes && HiddenNear.Num() > 0)
	{
		for (const TWeakObjectPtr<AActor>& Each : HiddenNear) Player->HiddenActors.Remove(Each.Get());
		HiddenNear.Reset();
	}
	if (bOwnEyes && HiddenNear.Num() == 0 && GetDive() > 0.84f)
	{
		TArray<AActor*> Carried;
		Pawn->GetAttachedActors(Carried, true, true);
		Carried.Add(Pawn);
		for (AActor* Each : Carried)
		{
			Player->HiddenActors.AddUnique(Each);
			HiddenNear.Add(Each);
		}
	}
}

void AMatchIntroCamera::ChooseClass()
{
	UGunClasses* Classes = UPlayerGuns::HasClasses(Player) && !Player->bShowMouseCursor ? UGunClasses::Get(this) : nullptr;
	if (Classes == nullptr) return;
	const int32 Was = Classes->GetChosen();
	static const FKey Numbers[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five };
	for (int32 i = 0; i < GunClasses::Num; ++i) if (Player->WasInputKeyJustPressed(Numbers[i])) Classes->Choose(i);
	const int32 Step = int32(Player->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Right) || Player->WasInputKeyJustPressed(EKeys::Right)) - int32(Player->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Left) || Player->WasInputKeyJustPressed(EKeys::Left));
	if (Step) Classes->Choose((Classes->GetChosen() + Step + GunClasses::Num) % GunClasses::Num);
	if (Was == Classes->GetChosen()) return;
	if (UPlayerGuns* Guns = Player->FindComponentByClass<UPlayerGuns>()) Guns->TellClass();
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Cook_Tick"), 0.6f);
}

void AMatchIntroCamera::Fly(const FMinimalViewInfo& Low, float T)
{
	// Each moment covers the same share of the height that is left, as when zooming a map; the last metres ease out
	const float Top = FMath::Max(FromLocation.Z - Low.Location.Z, 1000.f), Near = 260.f;
	const float S = MatchIntro::Smooth(T);
	const float Height = Top * FMath::Pow(Near / Top, S) - Near * S;
	HeightShare = FMath::Clamp(Height / Top, 0.f, 1.f);
	const float Side = (1.f - MatchIntro::Smooth(T / 0.62f)) * (Height / Top);
	FVector At = Low.Location + (FromLocation - Low.Location) * Side;
	At.Z = Low.Location.Z + Height;
	// Look straight down on the soldier first, then lift the eyes to the battlefield
	const float Down = MatchIntro::Smooth(T / 0.45f), Up = MatchIntro::Smooth((T - 0.62f) / 0.38f);
	const float LowPitch = FRotator::NormalizeAxis(Low.Rotation.Pitch);
	const float PitchNow = FMath::Lerp(FMath::Lerp(FromRotation.Pitch, -88.f, Down), LowPitch, Up);
	const float YawNow = FromRotation.Yaw + FMath::FindDeltaAngleDegrees(FromRotation.Yaw, Low.Rotation.Yaw) * MatchIntro::Smooth(T / 0.8f);
	SetActorLocationAndRotation(At, FRotator(PitchNow, YawNow, 0.f));
	GetCameraComponent()->SetFieldOfView(FMath::Lerp(FromFov, Low.FOV, MatchIntro::Smooth((T - 0.35f) / 0.65f)));
}

void AMatchIntroCamera::SpotEnemies()
{
	// Like on the minimap: an enemy who fires gives away roughly where, never exactly
	const float Now = GetWorld()->GetTimeSeconds();
	const AShooterPlayerState* Mine = Player->GetPlayerState<AShooterPlayerState>();
	const ETeam MyTeam = Mine ? Mine->GetTeam() : ETeam::ET_NoTeam;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const AShooterPlayerState* Other = It->GetPlayerState<AShooterPlayerState>();
		if (*It == Player->GetPawn() || It->IsElimed() || Now - It->GetLastShotTime() > 0.5f) continue;
		if (MyTeam != ETeam::ET_NoTeam && Other && Other->GetTeam() == MyTeam) continue;
		FSpotted& Wave = Spotted.FindOrAdd(*It);
		if (Now - Wave.Start < WaveSeconds) continue;
		Wave.Start = Now;
		Wave.At = It->GetActorLocation() + FVector(1.0, 0.0, 0.0).RotateAngleAxis(FMath::FRandRange(0.f, 360.f), FVector::UpVector) * FMath::FRandRange(300.f, 800.f);
	}
}

void AMatchIntroCamera::StartDive(APawn* Pawn)
{
	Soldier = Pawn;
	DiveTime = 0.f;
	FromLocation = GetActorLocation();
	FromRotation = GetActorRotation();
	FromFov = GetCameraComponent()->FieldOfView;
	Pawn->DisableInput(Player);
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(bRespawn ? TEXT("SW_Dive") : TEXT("SW_Round_Drop"), bRespawn ? 0.28f : 0.7f, 1.7f / DiveLength);
}

void AMatchIntroCamera::Finish()
{
	if (APawn* Pawn = Player->GetPawn())
	{
		Pawn->EnableInput(Player);
		Player->SetViewTarget(Pawn);
		// The own arms do not pop in: the gun comes up from below, as after the bomb
		if (const AShooterCharacter* Mine = Cast<AShooterCharacter>(Pawn); Mine && Mine->FirstPersonRig && HiddenNear.Num() > 0) Mine->FirstPersonRig->ComeUp();
	}
	for (const TWeakObjectPtr<AActor>& Each : HiddenNear) Player->HiddenActors.Remove(Each.Get());
	HiddenNear.Reset();
	HideHud(false);
	if (Screen) Screen->RemoveFromParent();
	Destroy();
}

int32 UMatchIntroWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 L = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled) + 1;
	const AMatchIntroCamera* Cam = Camera.Get();
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (Cam == nullptr || PC == nullptr || GS == nullptr) return L;
	using namespace HudColor;
	FHudPaint P(AllottedGeometry, OutDrawElements, BaseFont, bHasFont);
	const FVector2f S = FVector2f(AllottedGeometry.GetLocalSize());
	const bool bRespawn = Cam->IsRespawn();
	const float Age = Cam->GetAge(), Dive = Cam->IsDiving() ? Cam->GetDive() : 0.f;
	const float High = Cam->GetHeightShare();
	const float Side = FMath::Max(56.f, (S.X - S.Y * 16.f / 9.f) * 0.5f + 56.f);
	auto OnScreen = [&](const FVector& World, FVector2f& Out)
	{
		FVector2D At;
		if (!PC->ProjectWorldLocationToScreen(World, At, true)) return false;
		Out = FVector2f(At / FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.01f));
		return true;
	};

	// Shade at the top and bottom, like the bars of a film; it opens up with the dive
	const float Shade = bRespawn ? MatchIntro::Smooth(High / 0.5f) * 0.9f : 1.f - MatchIntro::Smooth(Dive / 0.7f);
	auto Bar = [&](float Y, float H, bool bTop)
	{
		TArray<FSlateGradientStop> Stops;
		Stops.Emplace(FVector2D(0.0, 0.0), FLinearColor(0.f, 0.f, 0.f, (bTop ? 0.75f : 0.f) * Shade));
		Stops.Emplace(FVector2D(0.0, H), FLinearColor(0.f, 0.f, 0.f, (bTop ? 0.f : 0.88f) * Shade));
		FSlateDrawElement::MakeGradient(OutDrawElements, L, AllottedGeometry.ToPaintGeometry(FVector2f(S.X, H), FSlateLayoutTransform(FVector2f(0.f, Y))), Stops, Orient_Horizontal);
	};
	Bar(0.f, 170.f, true);
	Bar(S.Y - 330.f, 330.f, false);

	const float In = MatchIntro::Smooth(bRespawn ? (Age - AMatchIntroCamera::BodySeconds - 0.35f) / 0.45f : (Age - 0.35f) / 0.7f), Out = 1.f - MatchIntro::Smooth(Dive / 0.28f);
	const FString Mode = UMatchBoardWidget::ModeName(this);

	// ---- the bases, where there are flags to steal ----
	for (TActorIterator<AFlagZone> It(GetWorld()); It; ++It)
	{
		FVector2f At;
		if (!OnScreen(It->GetActorLocation() + FVector(0.f, 0.f, 300.f), At)) continue;
		P.Alpha = In * Out;
		const FLinearColor C = HudColor::Team(It->Team);
		const float Beat = FMath::Frac(Age * 0.6f);
		P.Ring(L + 1, At, 10.f + 22.f * Beat, C * FLinearColor(1.f, 1.f, 1.f, 1.f - Beat), 2.f);
		P.Ring(L + 1, At, 10.f, C, 2.5f);
		P.Box(L + 1, At + FVector2f(-4.f, -5.f), FVector2f(2.f, 10.f), White);
		P.Box(L + 1, At + FVector2f(-2.f, -5.f), FVector2f(7.f, 5.f), C);
		P.Text(L + 2, At + FVector2f(0.f, -30.f), It->Team == ETeam::ET_GreenTeam ? TEXT("GREEN BASE") : TEXT("GREY BASE"), P.Font(13), C, 0.5f, 0.5f);
	}

	// ---- the fight from above: friends where they are, enemies where they fired ----
	const AShooterPlayerState* Me = PC->GetPlayerState<AShooterPlayerState>();
	const ETeam MyTeam = PC->IsTeamMatch() && Me ? Me->GetTeam() : ETeam::ET_NoTeam;
	const float Now = GetWorld()->GetTimeSeconds();
	const float Radar = FMath::Clamp((High - 0.08f) / 0.2f, 0.f, 1.f);
	if (Radar > 0.f)
	{
		// Waves run over the ground, so they are rings lying flat in the town
		auto GroundRing = [&](const FVector& Centre, float Radius, const FLinearColor& C, float Thick)
		{
			TArray<FVector2f> Points;
			for (int32 i = 0; i <= 48; ++i)
			{
				FVector2f At;
				const float A = UE_TWO_PI * i / 48.f;
				if (OnScreen(Centre + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * Radius, At)) Points.Add(At);
			}
			if (Points.Num() > 2) FSlateDrawElement::MakeLines(OutDrawElements, L + 1, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, P.A(C), true, Thick);
		};
		const FLinearColor WaveRed(1.f, 0.05f, 0.035f, 1.f);
		for (const TPair<TWeakObjectPtr<AShooterCharacter>, AMatchIntroCamera::FSpotted>& Each : Cam->GetSpotted())
		{
			const float T = (Now - Each.Value.Start) / AMatchIntroCamera::WaveSeconds;
			if (T < 0.f || T >= 1.f) continue;
			FVector2f At, Rim;
			if (!OnScreen(Each.Value.At, At) || !OnScreen(Each.Value.At + FVector(700.f, 0.f, 0.f), Rim)) continue;
			P.Alpha = Radar * FMath::Min(1.f, (1.f - T) * 2.f);
			const float Glow = FMath::Max(FVector2f::Distance(At, Rim), 12.f);
			for (int32 i = 1; i <= 4; ++i) P.Box(L + 1, At - FVector2f(Glow * i / 4.f), FVector2f(Glow * i / 2.f), WaveRed * FLinearColor(1.f, 1.f, 1.f, 0.10f), FHudPaint::Disc());
			for (int32 i = 0; i < 3; ++i)
			{
				const float R = T * 1.35f - i * 0.17f;
				if (R > 0.f && R < 1.f) GroundRing(Each.Value.At, 150.f + 1400.f * R, WaveRed * FLinearColor(1.f, 1.f, 1.f, 1.f - R), 4.f);
			}
		}
		// About to spawn: from the last second above the town until it is close, every enemy shows
		const float Reveal = Radar * (Cam->IsDiving() ? (bRespawn ? 1.f : MatchIntro::Smooth(Dive / 0.12f)) : bRespawn ? MatchIntro::Smooth((1.25f - Cam->GetRespawnLeft()) / 0.35f) : 0.f);
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It && Reveal > 0.f; ++It)
		{
			const AShooterPlayerState* Other = It->GetPlayerState<AShooterPlayerState>();
			FVector2f At;
			if (*It == PC->GetPawn() || It->IsElimed() || Other == nullptr || (MyTeam != ETeam::ET_NoTeam && Other->GetTeam() == MyTeam) || !OnScreen(It->GetActorLocation(), At)) continue;
			if (At.X < 0.f || At.Y < 0.f || At.X > S.X || At.Y > S.Y) continue;
			const float Beat = FMath::Frac(Age * 1.1f + (Other->GetPlayerId() % 7) * 0.14f);
			P.Alpha = Reveal;
			P.Ring(L + 2, At, 13.f + 30.f * Beat, WaveRed * FLinearColor(1.f, 1.f, 1.f, 1.f - Beat), 2.5f);
			P.Box(L + 2, At - FVector2f(27.f), FVector2f(54.f), WaveRed * FLinearColor(1.f, 1.f, 1.f, 0.3f), FHudPaint::Disc());
			P.Box(L + 2, At - FVector2f(13.f), FVector2f(26.f), FLinearColor(0.12f, 0.f, 0.f, 0.9f), FHudPaint::Disc());
			P.Box(L + 3, At - FVector2f(10.f), FVector2f(20.f), WaveRed, FHudPaint::Disc());
		}
		const FLinearColor Blue = HudColor::Friend;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It && MyTeam != ETeam::ET_NoTeam; ++It)
		{
			const AShooterPlayerState* Other = It->GetPlayerState<AShooterPlayerState>();
			FVector2f At;
			if (*It == PC->GetPawn() || It->IsElimed() || Other == nullptr || Other->GetTeam() != MyTeam || !OnScreen(It->GetActorLocation(), At)) continue;
			// Out of the picture: waits at its edge
			At = FVector2f(FMath::Clamp(At.X, 40.f, S.X - 40.f), FMath::Clamp(At.Y, 40.f, S.Y - 50.f));
			const float Beat = FMath::Frac(Age * 0.75f + (Other->GetPlayerId() % 7) * 0.14f);
			P.Alpha = Radar;
			P.Ring(L + 2, At, 10.f + 20.f * Beat, Blue * FLinearColor(1.f, 1.f, 1.f, (1.f - Beat) * 0.8f), 2.f);
			P.Box(L + 2, At - FVector2f(16.f), FVector2f(32.f), Blue * FLinearColor(1.f, 1.f, 1.f, 0.25f), FHudPaint::Disc());
			P.Box(L + 2, At - FVector2f(10.f), FVector2f(20.f), FLinearColor(0.f, 0.03f, 0.1f, 0.85f), FHudPaint::Disc());
			P.Box(L + 3, At - FVector2f(7.5f), FVector2f(15.f), Blue, FHudPaint::Disc());
			P.Text(L + 3, At + FVector2f(0.f, 25.f), Other->GetPlayerName(), FHudPaint::Plain(12), FLinearColor(0.75f, 0.88f, 1.f), 0.5f, 0.5f);
		}
	}

	// ---- what is played, or who it was, bottom left ----
	const AGameState* Phase = Cast<AGameState>(GS);
	const bool bPlaying = Phase == nullptr || Phase->GetMatchState() == MatchState::InProgress;
	const float Slide = (1.f - In) * -40.f - (1.f - Out) * 60.f;
	P.Alpha = In * Out;
	P.Box(L + 1, FVector2f(Side + Slide, S.Y - 158.f), FVector2f(4.f, 92.f * In), bRespawn && !(PC->HasJustChangedSide() && MyTeam != ETeam::ET_NoTeam) ? Red : Amber);
	const bool bNewTeam = bRespawn && PC->HasJustChangedSide() && MyTeam != ETeam::ET_NoTeam;
	const FString Title = bNewTeam ? FString(MyTeam == ETeam::ET_GreenTeam ? TEXT("GREEN TEAM") : TEXT("GREY TEAM")) : bRespawn ? (PC->GetLastKiller().IsEmpty() ? FString(TEXT("YOU DIED")) : PC->GetLastKiller().ToUpper()) : Mode;
	const FString Line = bNewTeam ? FString(TEXT("You changed teams")) : !bRespawn ? MatchIntro::Goal(Mode) : PC->GetLastKiller().IsEmpty() ? FString(TEXT("")) : PC->WasLastHeadShot() ? FString(TEXT("Headshot")) : FString(TEXT(""));
	P.Text(L + 2, FVector2f(Side + 22.f + Slide, S.Y - 134.f), Title, P.Font(40), White, 0.f, 0.5f);
	P.Text(L + 2, FVector2f(Side + 23.f + Slide, S.Y - 86.f), Line, FHudPaint::Plain(15, false), FLinearColor(0.85f, 0.84f, 0.82f), 0.f, 0.5f);

	// ---- which class comes next, bottom middle ----
	const UGunClasses* Classes = UPlayerGuns::HasClasses(PC) && !Cam->IsDiving() && bPlaying == bRespawn ? UGunClasses::Get(this) : nullptr;
	for (int32 i = 0; Classes && i < GunClasses::Num; ++i)
	{
		const FGunClass& Each = Classes->At(i);
		const bool bThis = i == Classes->GetChosen();
		constexpr float Wide = 150.f;
		const float X = S.X * 0.5f + (i - (GunClasses::Num - 1) * 0.5f) * Wide;
		P.Alpha = In * (bThis ? 1.f : 0.6f);
		P.Text(L + 2, FVector2f(X, S.Y - 134.f), FString::FromInt(i + 1), FHudPaint::Plain(11), bThis ? Amber : Muted, 0.5f, 0.5f);
		P.Text(L + 2, FVector2f(X, S.Y - 111.f), Each.Name, FHudPaint::Plain(14), bThis ? White : Muted, 0.5f, 0.5f);
		P.Text(L + 2, FVector2f(X, S.Y - 89.f), LevelGuns::Label(Each.Big), FHudPaint::Plain(11, false), Muted, 0.5f, 0.5f);
		if (bThis) P.Box(L + 2, FVector2f(X - 22.f, S.Y - 74.f), FVector2f(44.f, 2.f), Amber);
	}

	// ---- when it starts, bottom right ----
	if (!Cam->IsDiving() && bPlaying == bRespawn)
	{
		const float Left = bRespawn ? Cam->GetRespawnLeft() : FMath::Max(0.f, PC->GetPhaseTimeLeft());
		const int32 Whole = FMath::Max(FMath::CeilToInt(Left), bRespawn ? 1 : 0);
		const bool bLast = !bRespawn && Whole <= 3;
		const float Kick = bLast ? FMath::Square(1.f - FMath::Clamp((Whole - Left) / 0.35f, 0.f, 1.f)) : 0.f;
		const float X = S.X - Side - (1.f - In) * -40.f;
		P.Alpha = In;
		P.Text(L + 2, FVector2f(X, S.Y - 116.f), FString::FromInt(Whole), P.Font(62 + FMath::RoundToInt(22.f * Kick)), bLast ? Amber : White, 1.f, 0.5f);
		const float NumW = P.Measure(TEXT("00"), P.Font(62)).X;
		P.Text(L + 2, FVector2f(X - NumW - 18.f, S.Y - 128.f), bRespawn ? TEXT("RESPAWN IN") : TEXT("MATCH STARTS IN"), FHudPaint::Plain(14), White, 1.f, 0.5f);
		const int32 Count = GS->PlayerArray.Num();
		if (bRespawn) P.Text(L + 2, FVector2f(X - NumW - 18.f, S.Y - 103.f), TEXT("Jump to skip"), FHudPaint::Plain(12, false), Muted, 1.f, 0.5f);
		else if (GetWorld()->GetNetMode() != NM_Standalone) P.Text(L + 2, FVector2f(X - NumW - 18.f, S.Y - 103.f), Count == 1 ? FString(TEXT("1 player here")) : FString::Printf(TEXT("%d players here"), Count), FHudPaint::Plain(12, false), Muted, 1.f, 0.5f);
	}
	// Arrived in the middle of a round: with one life each there is no way in before the next
	else if (const AShooterGameState* Rounds = Cast<AShooterGameState>(GS); Rounds && Rounds->IsSearch() && !Cam->IsDiving() && PC->GetPawn() == nullptr)
	{
		P.Alpha = In;
		P.Text(L + 2, FVector2f(S.X - Side, S.Y - 128.f), TEXT("ROUND IN PROGRESS"), P.Font(26), Amber, 1.f, 0.5f);
		P.Text(L + 2, FVector2f(S.X - Side, S.Y - 98.f), TEXT("You join next round"), FHudPaint::Plain(14), White, 1.f, 0.5f);
	}
	// ---- the dive: rings close in on the player's soldier ----
	else if (const APawn* Soldier = Cam->IsDiving() ? PC->GetPawn() : nullptr)
	{
		const bool bTeams = MyTeam != ETeam::ET_NoTeam;
		const FLinearColor C = bTeams ? HudColor::Team(MyTeam) : Amber;
		FVector2f At;
		const float Fade = FMath::Clamp(Dive / 0.08f, 0.f, 1.f) * (1.f - MatchIntro::Smooth((Dive - 0.45f) / 0.2f));
		if (Fade > 0.f && OnScreen(Soldier->GetActorLocation(), At))
		{
			P.Alpha = Fade;
			const float Close = MatchIntro::Smooth(Dive / 0.3f);
			P.Ring(L + 1, At, FMath::Lerp(150.f, 26.f, Close), C * FLinearColor(1.f, 1.f, 1.f, 0.6f), 2.f);
			P.Ring(L + 1, At, FMath::Lerp(60.f, 16.f, Close), C, 3.f);
			P.Arrow(L + 2, At + FVector2f(0.f, -38.f), 15.f, UE_PI, C);
			P.Text(L + 2, At + FVector2f(0.f, -62.f), bTeams ? (MyTeam == ETeam::ET_GreenTeam ? TEXT("YOU - GREEN TEAM") : TEXT("YOU - GREY TEAM")) : TEXT("YOU"), P.Font(15), C, 0.5f, 0.5f);
		}
	}

	// Out of black at the start
	P.Alpha = bRespawn ? 0.f : 1.f - MatchIntro::Smooth(Age / 0.8f);
	if (P.Alpha > 0.f) P.Box(L + 4, FVector2f::ZeroVector, S, FLinearColor::Black);
	return L + 5;
}
