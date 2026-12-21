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
	if (IsWithBody()) return;
	if (Player->GetViewTarget() != this)
	{
		if (Player->PlayerCameraManager) SetActorLocationAndRotation(Player->PlayerCameraManager->GetCameraLocation(), Player->PlayerCameraManager->GetCameraRotation());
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
			const FRotator Around(-38.f, Age * 9.f, 0.f);
			const FVector Middle = Bomb->GetActorLocation() + FVector(0.f, 0.f, 60.f);
			FHitResult Wall;
			const FVector Want = Middle - Around.Vector() * 900.f;
			const bool bWall = GetWorld()->SweepSingleByChannel(Wall, Middle, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f));
			SetActorLocationAndRotation(bWall ? Wall.Location : Want, Around);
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
