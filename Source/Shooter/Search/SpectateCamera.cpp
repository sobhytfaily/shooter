#include "SpectateCamera.h"
#include "Bomb.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"

ASpectateCamera::ASpectateCamera()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetReplicates(false);
	GetCameraComponent()->bConstrainAspectRatio = false;
	GetCameraComponent()->SetFieldOfView(80.f);
}

void ASpectateCamera::Begin(AShooterPlayerController* Player)
{
	if (Player == nullptr || !Player->IsLocalController()) return;
	if (IsValid(Player->Spectator)) return;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	ASpectateCamera* Cam = Player->GetWorld()->SpawnActor<ASpectateCamera>(Params);
	if (Cam == nullptr) return;
	Cam->Player = Player;
	Player->Spectator = Cam;
	// Joined with nobody to say goodbye to
	const AShooterCharacter* Mine = Cast<AShooterCharacter>(Player->GetPawn());
	if (Mine == nullptr) Cam->Age = BodySeconds;
	const ABomb* Bomb = ABomb::Get(Cam);
	Cam->bFlung = Mine && Mine->GetMesh() && Bomb && Bomb->GetBlastAge() >= 0.f && Bomb->GetBlastAge() < ABomb::KillReach / ABomb::WaveSpeed + 0.6f;
}

bool ASpectateCamera::Fly(float DeltaTime, const AShooterCharacter* Mine)
{
	const ABomb* Bomb = ABomb::Get(this);
	if (Bomb == nullptr || Mine == nullptr || Mine->GetMesh() == nullptr) return false;
	const FVector Body = Mine->GetMesh()->GetBoneLocation(TEXT("pelvis")), Fire = Bomb->GetActorLocation() + FVector(0.f, 0.f, 200.f);
	FCollisionQueryParams Params(NAME_None, false, Mine);
	if (Side.IsZero())
	{
		// Where there is room, now and further along its way; ahead of it and to one side if possible
		Follow = Body;
		const FVector Out = (Body - Fire).GetSafeNormal2D();
		float Best = -1.f;
		for (const float Yaw : { 38.f, -38.f, 62.f, -62.f, 95.f, -95.f, 140.f, -140.f })
		{
			const FVector Way = Out.RotateAngleAxis(Yaw, FVector::UpVector) * 560.f + FVector(0.f, 0.f, 40.f);
			float Free = 0.f;
			for (const float Later : { 0.f, 500.f })
			{
				FHitResult Wall;
				const FVector From = Body + Out * Later + FVector(0.f, 0.f, Later * 0.3f);
				Free += GetWorld()->SweepSingleByChannel(Wall, From, From + Way, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f), Params) ? Wall.Time : 1.f;
			}
			Free += 0.35f * FMath::Cos(FMath::DegreesToRadians(Yaw));
			if (Free > Best) { Best = Free; Side = Way; }
		}
	}
	Follow = FMath::VInterpTo(Follow, Body, DeltaTime, 4.5f);
	FHitResult Wall;
	FVector Want = Follow + Side * (1.f + 0.12f * Age);
	Want.Z = FMath::Max(Want.Z, Mine->GetActorLocation().Z + 70.f);   // not down in the dirt when the body lies
	const bool bWall = GetWorld()->SweepSingleByChannel(Wall, Follow, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f), Params);
	FVector At = bWall ? Wall.Location : Want;
	if (bWall && Player->GetViewTarget() == this && FVector::DistSquared(At, Body) < FMath::Square(300.f)) At = GetActorLocation();   // no room there: stay and look after it
	const FVector Aside = (FVector(Fire.X, Fire.Y, Body.Z) - Body) * 0.10f;   // the fire in the picture too, but never the body out of it
	SetActorLocationAndRotation(At, (Body + Aside.GetClampedToMaxSize(0.4f * FVector::Dist(At, Body)) - At).Rotation());
	GetCameraComponent()->SetFieldOfView(86.f);
	return true;
}

bool ASpectateCamera::AnybodyToWatch(const AShooterPlayerController* Player)
{
	const AShooterGameState* GS = Player ? Player->GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	const AShooterPlayerState* Mine = Player ? Player->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (GS == nullptr || Mine == nullptr || Mine->GetTeam() == ETeam::ET_NoTeam) return false;
	if (GS->Search.Phase != ESearchPhase::Live && GS->Search.Phase != ESearchPhase::Planted) return false;
	return GS->Search.AliveOf(Mine->GetTeam()) > 0;
}

void ASpectateCamera::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(Player) && Player->Spectator == this) Player->Spectator = nullptr;
	Super::EndPlay(Reason);
}

bool ASpectateCamera::CanWatch(const AShooterCharacter* Who) const
{
	if (!IsValid(Who) || Who->IsElimed() || Who == Player->GetPawn()) return false;
	const AShooterPlayerState* Mine = Player->GetPlayerState<AShooterPlayerState>();
	const AShooterPlayerState* Theirs = Who->GetPlayerState<AShooterPlayerState>();
	return Mine && Theirs && Mine->GetTeam() == Theirs->GetTeam();   // never an enemy: that would give them away
}

void ASpectateCamera::Step(int32 Way)
{
	TArray<AShooterCharacter*> Team;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (CanWatch(*It)) Team.Add(*It);
	Team.Sort([](const AShooterCharacter& A, const AShooterCharacter& B) { return (A.GetPlayerState() ? A.GetPlayerState()->GetPlayerId() : 0) < (B.GetPlayerState() ? B.GetPlayerState()->GetPlayerId() : 0); });
	if (Team.Num() == 0) { Watched.Reset(); return; }
	const int32 At = Team.Find(Watched.Get());
	AShooterCharacter* Next = nullptr;
	if (At == INDEX_NONE)
	{
		// The first one: whoever is nearest to where it happened
		const FVector From = Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
		for (AShooterCharacter* Each : Team) if (Next == nullptr || FVector::DistSquared(Each->GetActorLocation(), From) < FVector::DistSquared(Next->GetActorLocation(), From)) Next = Each;
	}
	else Next = Team[(At + Way + Team.Num()) % Team.Num()];
	if (Next == Watched.Get()) return;
	Watched = Next;
	Pivot = FVector(1.e6f);   // cut, do not fly
	Glitch = 1.f;
	LostFor = 0.f;
	if (Player->PlayerCameraManager) Player->PlayerCameraManager->StartCameraFade(0.85f, 0.f, 0.35f, FLinearColor::Black, false, false);
}

void ASpectateCamera::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!IsValid(Player)) { Destroy(); return; }
	Age += DeltaTime;
	// A new round: back into the own boots
	AShooterCharacter* Mine = Cast<AShooterCharacter>(Player->GetPawn());
	if (Mine && !Mine->IsElimed())
	{
		Player->Spectator = nullptr;
		Player->SetViewTarget(Mine);
		Destroy();
		return;
	}
	if (bFlung)
	{
		if (Age < FlungSeconds && Fly(DeltaTime, Mine))
		{
			if (Player->GetViewTarget() == this) return;
			Player->SetViewTarget(this);
			if (Player->PlayerCameraManager) Player->PlayerCameraManager->SetGameCameraCutThisFrame();
			return;
		}
		bFlung = false;
		Age = FMath::Max(Age, BodySeconds);
		GetCameraComponent()->SetFieldOfView(80.f);
	}
	if (IsWithBody()) return;
	if (Player->GetViewTarget() != this)
	{
		if (Player->PlayerCameraManager && !Player->IsViewHeld()) SetActorLocationAndRotation(Player->PlayerCameraManager->GetCameraLocation(), Player->PlayerCameraManager->GetCameraRotation());
		Player->SetViewTarget(this);
	}

	if (!Watched.IsValid()) Step(1);
	else if (!CanWatch(Watched.Get()))
	{
		// A moment with the fallen one, then on
		LostFor += DeltaTime;
		if (LostFor > 1.2f) { Watched.Reset(); Step(1); }
	}
	else if (Player->WasInputKeyJustPressed(EKeys::LeftMouseButton) || Player->WasInputKeyJustPressed(EKeys::Gamepad_RightTrigger) || Player->WasInputKeyJustPressed(EKeys::Gamepad_RightShoulder)) Step(1);
	else if (Player->WasInputKeyJustPressed(EKeys::RightMouseButton) || Player->WasInputKeyJustPressed(EKeys::Gamepad_LeftTrigger) || Player->WasInputKeyJustPressed(EKeys::Gamepad_LeftShoulder)) Step(-1);

	const AShooterCharacter* Who = Watched.Get();
	if (Who == nullptr)
	{
		// Nobody left: watch the bomb, if it lies somewhere, slowly circling
		if (const ABomb* Bomb = ABomb::Get(this); Bomb && Bomb->GetState() != EBombState::Carried)
		{
			const bool bBurns = Bomb->GetBlastAge() >= 0.f;   // from further away
			const FVector Middle = Bomb->GetActorLocation() + FVector(0.f, 0.f, bBurns ? 160.f : 60.f);
			const float Far = bBurns ? 2300.f : 900.f;
			auto Room = [&](float Pitch)
			{
				FHitResult Wall;
				return GetWorld()->SweepSingleByChannel(Wall, Middle, Middle - FRotator(Pitch, Age * 9.f, 0.f).Vector() * Far, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f)) ? Wall.Time * Far : Far;
			};
			float Best = -38.f;
			if (bBurns)
			{
				// Between houses it looks from above, or it would sit in the flames
				float Most = 0.f;
				for (const float Pitch : { -20.f, -42.f, -64.f }) if (const float Free = Room(Pitch); Free > Most + 500.f) { Most = Free; Best = Pitch; }
			}
			const bool bFirst = Off < 0.f;
			Steep = bFirst || !bBurns ? Best : FMath::FInterpTo(Steep, Best, DeltaTime, 1.5f);
			const float Free = Room(Steep);
			Off = bFirst || !bBurns ? Free : FMath::Min(Free, FMath::FInterpTo(Off, Free, DeltaTime, 1.5f));
			const FRotator Around(Steep, Age * 9.f, 0.f);
			SetActorLocationAndRotation(Middle - Around.Vector() * Off, Around);
		}
		return;
	}

	// A small camera clipped to the right side of the helmet: it goes where the head goes, with every step in it
	const USkeletalMeshComponent* Body = Who->GetMesh();
	const FTransform Head = Body->GetSocketTransform(TEXT("head"));
	const FRotator Aim = Who->GetBaseAimRotation();
	const bool bCut = FVector::DistSquared(Pivot, Head.GetLocation()) > FMath::Square(250.f);
	// Eased against the body, not the world: eased in the world it trailed 20 cm behind a running head and sat inside it
	const FVector Base = Body->GetComponentLocation();
	HeadFromBody = bCut ? Head.GetLocation() - Base : FMath::VInterpTo(HeadFromBody, Head.GetLocation() - Base, DeltaTime, 28.f);
	Pivot = Base + HeadFromBody;
	Look = bCut ? Aim : FMath::RInterpTo(Look, Aim, DeltaTime, 16.f);
	// What the head does on top of the aim: its slow part is the pose, the rest is the shake of running and firing
	const FQuat Nod = Aim.Quaternion().Inverse() * Head.GetRotation();
	Pose = bCut ? Nod : FQuat::Slerp(Pose, Nod, FMath::Clamp(DeltaTime * 2.2f, 0.f, 1.f)).GetNormalized();
	FRotator Shake = (Nod * Pose.Inverse()).Rotator();
	Shake = FRotator(FMath::Clamp(Shake.Pitch, -7.0, 7.0), FMath::Clamp(Shake.Yaw, -7.0, 7.0), FMath::Clamp(Shake.Roll, -9.0, 9.0)) * ShakeShare;
	const FQuat View = Look.Quaternion() * Shake.Quaternion();
	FVector Want = Pivot + View.RotateVector(Mount);
	// Never inside the helmet: closer than this the near edge of the picture cut the head open
	const UStaticMeshComponent* Helmet = Who->GetHeadwear();
	const bool bHelmet = Helmet && Helmet->IsVisible() && Helmet->GetStaticMesh();
	const FVector Middle = bHelmet ? Helmet->Bounds.Origin : Head.GetLocation() + FVector(0.f, 0.f, 8.f);
	const float Clear = (bHelmet ? FMath::Clamp((float)Helmet->Bounds.SphereRadius, 12.f, 20.f) : 13.f) + 5.f;   // behind the ear the head is out of the near edge of the picture
	const FVector Out = Want - Middle;
	if (Out.SizeSquared() < FMath::Square(Clear)) Want = Middle + (Out.IsNearlyZero() ? View.GetRightVector() : Out.GetSafeNormal()) * Clear;
	FHitResult Wall;
	FCollisionQueryParams Params(NAME_None, false, Who);
	const bool bWall = GetWorld()->SweepSingleByChannel(Wall, Pivot, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(11.f), Params);
	SetActorLocationAndRotation(bWall ? Wall.Location : Want, View * FRotator(Tilt, 0.f, 0.f).Quaternion());
	// The lens; the picture breaks up for a blink when the view changes
	Glitch = FMath::Max(0.f, Glitch - DeltaTime * 2.6f);
	UCameraComponent* Lens = GetCameraComponent();
	Lens->SetFieldOfView(LensFov);
	FPostProcessSettings& Look2 = Lens->PostProcessSettings;
	Look2.bOverride_SceneFringeIntensity = Look2.bOverride_VignetteIntensity = Look2.bOverride_FilmGrainIntensity = Look2.bOverride_MotionBlurAmount = true;
	Look2.SceneFringeIntensity = 0.6f + 9.f * Glitch;
	Look2.VignetteIntensity = 0.5f;
	Look2.FilmGrainIntensity = 0.12f + 1.5f * Glitch;
	Look2.MotionBlurAmount = 0.06f;
}
