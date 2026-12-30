#include "PlaytestSubsystem.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "TextureResource.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/SceneCapture2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Shooter/Loadout/PlayerGuns.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "Shooter/HUD/MatchHudWidget.h"
#include "Shooter/HUD/MatchIntro.h"
#include "Shooter/Weapon/HeadshotDamage.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Flag.h"
#include "Shooter/Spawn/FallenBody.h"
#include "Shooter/Spawn/SpawnDrone.h"
#include "Kismet/GameplayStatics.h"
#include "AudioMixerBlueprintLibrary.h"
#include "AudioMixerDevice.h"
#include "AudioDevice.h"
#include "ActiveSound.h"
#include "AudioThread.h"
#include "GameFramework/GameStateBase.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/PickUps/AmmoPickUp.h"
#include "Shooter/Loadout/WeaponsPage.h"
#include "Menu.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/Weapon.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotBrainComponent.h"
#include "Shooter/AI/BotAimComponent.h"
#include "NavigationSystem.h"
#include "Shooter/Search/Bomb.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"
#include "NavigationPath.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Components/WidgetComponent.h"
#include "Shooter/AI/ShooterNavLinkProxy.h"
#include "NavLinkCustomComponent.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/SkeletalMeshActor.h"
#include "Animation/AnimSequence.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Shooter/PlayerStart/TeamPlayerStart.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Props/SmashProps.h"
#include "Shooter/Weapon/Projectile.h"
#include "Shooter/Weapon/ProjectileBullet.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Engine/DemoNetDriver.h"
#include "Components/CapsuleComponent.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Async/Async.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Modules/ModuleManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Shooter/Loadout/GunStage.h"
#include "Shooter/Loadout/GunPaint.h"

DEFINE_LOG_CATEGORY_STATIC(LogPlaytest, Log, All);

/** Pictures of a film written by other threads, so the game does not wait for each of them */
namespace FastFrames
{
	static std::atomic<int32> Open{ 0 };
	static void Take(int32 W, int32 H, const TArray<FColor>& Pixels)
	{
		const FString To = FPaths::ChangeExtension(FScreenshotRequest::GetFilename(), TEXT("jpg"));
		while (Open > 40) FPlatformProcess::Sleep(0.002f);   // no more of them than fit into memory
		++Open;
		Async(EAsyncExecution::ThreadPool, [To, W, H, Copy = TArray<FColor>(Pixels)]()
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
			if (!FImageUtils::SaveImageByExtension(*To, FImageView(Copy.GetData(), W, H), 98)) UE_LOG(LogPlaytest, Warning, TEXT("[PT] picture not written: %s"), *To);
			--Open;
		});
	}
	static void Begin()
	{
		FModuleManager::Get().LoadModuleChecked(TEXT("ImageWrapper"));
		if (!UGameViewportClient::OnScreenshotCaptured().IsBound()) UGameViewportClient::OnScreenshotCaptured().AddStatic(&Take);
	}
	static void Finish() { while (Open > 0) FPlatformProcess::Sleep(0.01f); }
}

static const UStaticMesh* H_Mesh(const FHitResult& H) { const UStaticMeshComponent* C = Cast<UStaticMeshComponent>(H.GetComponent()); return C ? C->GetStaticMesh() : nullptr; }

bool UPlaytestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	FString File;
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Value(FCommandLine::Get(), TEXT("Playtest="), File) && Super::ShouldCreateSubsystem(Outer);
#endif
}

TStatId UPlaytestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPlaytestSubsystem, STATGROUP_Tickables);
}

#if !UE_BUILD_SHIPPING
// -DeterministicAudio renders one step of sound a frame and asks only once, before the first frame, how long a step is
static struct FSilentRecorder
{
	FSilentRecorder()
	{
		if (!FCommandLine::IsInitialized()) return;   // a packaged test build runs this before main
		float Fps = 0.f;
		if (FParse::Param(FCommandLine::Get(), TEXT("DeterministicAudio")) && FParse::Value(FCommandLine::Get(), TEXT("fps="), Fps) && Fps > 1.f) FApp::SetDeltaTime(1.0 / Fps);
	}
} SilentRecorder;
#endif

// It also tells the mixer it has eight speakers but writes only two: every sound with a place in the world went to the missing six.
// An explicit template instantiation may name private members, which is the only way to them without a changed engine
template <typename Tag, typename Tag::Type Member> struct TReach { friend typename Tag::Type Reach(Tag) { return Member; } };
struct FSpeakers { using Type = Audio::FAudioPlatformDeviceInfo Audio::FMixerDevice::*; friend Type Reach(FSpeakers); };
struct FAngles { using Type = TArray<Audio::FChannelPositionInfo> Audio::FMixerDevice::*; friend Type Reach(FAngles); };
template struct TReach<FSpeakers, &Audio::FMixerDevice::PlatformInfo>;
template struct TReach<FAngles, &Audio::FMixerDevice::DeviceChannelAzimuthPositions>;

static void TwoSpeakers(UWorld* World)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("DeterministicAudio"))) return;
	FAudioThreadSuspendContext Hold;
	Audio::FMixerDevice* Mixer = static_cast<Audio::FMixerDevice*>(World->GetAudioDeviceRaw());
	if (Mixer == nullptr) return;
	const auto IsMissing = [](EAudioMixerChannel::Type Channel) { return Channel != EAudioMixerChannel::FrontLeft && Channel != EAudioMixerChannel::FrontRight; };
	(Mixer->*Reach(FSpeakers())).OutputChannelArray.RemoveAll(IsMissing);
	(Mixer->*Reach(FAngles())).RemoveAll([&IsMissing](const Audio::FChannelPositionInfo& Speaker) { return IsMissing(Speaker.Channel); });
}

void UPlaytestSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FString File;
	TArray<FString> Lines;
	FParse::Value(FCommandLine::Get(), TEXT("Playtest="), File);
	if (!FFileHelper::LoadFileToStringArray(Lines, *File))
	{
		UE_LOG(LogPlaytest, Error, TEXT("cannot read %s"), *File);
		return;
	}
	Tag = FPaths::GetBaseFilename(File);
	FString Section;   // "[MapName]": the lines below only count on that map
	for (FString Line : Lines)
	{
		Line.TrimStartAndEndInline();
		if (Line.StartsWith(TEXT("[")) && Line.EndsWith(TEXT("]")))
		{
			Section = Line.Mid(1, Line.Len() - 2);
			continue;
		}
		if (!Section.IsEmpty() && !InWorld.GetMapName().EndsWith(Section)) continue;
		FString Time, Rest;
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#")) || !Line.Split(TEXT(" "), &Time, &Rest)) continue;
		FStep Step;
		Step.Time = FCString::Atof(*Time);
		Rest.TrimStartInline();
		if (!Rest.Split(TEXT(" "), &Step.Command, &Step.Args)) Step.Command = Rest;
		Steps.Add(Step);
	}
	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
	UE_LOG(LogPlaytest, Display, TEXT("[PT] %s: %d steps in %s"), *Tag, Steps.Num(), *InWorld.GetMapName());
}

void UPlaytestSubsystem::SetSquad(const TArray<FString>& A)
{
	if (A.Num() > 0 && A[0] == TEXT("run"))
	{
		SquadFrom = Clock;
		for (const FSquadMan& Man : Squad) if (Man.Who.IsValid()) Man.Who->SprintButtonPressed();
		return;
	}
	if (A.Num() < 7) return;
	auto Num = [&A](int32 i) { return A.IsValidIndex(i) ? FCString::Atof(*A[i]) : 0.f; };
	// squad 0|1 x y yaw gap depth perrow [gun gun ...]: the bots of a team stand in rows, the first row at x y, and have no mind of their own
	const FRotator Yaw(0.f, Num(3), 0.f);
	SquadWay = Yaw.Vector(); SquadFrom = -1.f; Squad.Reset();
	const FVector Side = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	const int32 PerRow = FMath::Max(1, (int32)Num(6));
	TArray<AShooterCharacter*> Men;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (!It->IsPlayerControlled() && !It->IsElimed() && (int32)It->GetTeam() == (int32)Num(0)) Men.Add(*It);
	Men.Sort([](const AShooterCharacter& X, const AShooterCharacter& Y) { return X.GetUniqueID() < Y.GetUniqueID(); });
	for (int32 k = 0; k < Men.Num(); ++k)
	{
		AShooterCharacter* Man = Men[k];
		const int32 Row = k / PerRow, InRow = FMath::Min(PerRow, Men.Num() - Row * PerRow);
		const FVector Slot = FVector(Num(1), Num(2), Man->GetActorLocation().Z + 5.f) - SquadWay * Row * Num(5) + Side * ((k % PerRow) - (InRow - 1) * 0.5f + (Row % 2 ? 0.12f : -0.12f)) * Num(4);
		if (AShooterAIController* Mind = Cast<AShooterAIController>(Man->GetController()))
		{
			Mind->StopMovement();
			Mind->SetActorTickEnabled(false);
			for (UActorComponent* Part : Mind->GetComponents()) if (Part) Part->SetComponentTickEnabled(false);
			Mind->SetControlRotation(Yaw);
		}
		Man->TeleportTo(Slot, Yaw, false, true);
		Squad.Add({ Man, Slot, 0.05f * Row + 0.035f * ((k * 3) % 4) });
		if (A.Num() > 7)
		{
			const FString& Name = A[7 + k % (A.Num() - 7)];
			UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *Name, *Name));
			AWeapon* Gun = Class ? GetWorld()->SpawnActor<AWeapon>(Class, Man->GetActorTransform()) : nullptr;
			if (Man->GetCombat() && Gun) Man->GetCombat()->EquipWeapon(Gun);
		}
	}
}

void UPlaytestSubsystem::RunSquad()
{
	// Everybody keeps the own lane and the own place in the row: whoever is ahead of the others takes it a little slower
	const FVector Side = FVector::CrossProduct(FVector::UpVector, SquadWay);
	float Mean = 0.f; int32 Num = 0;
	for (const FSquadMan& Man : Squad) if (Man.Who.IsValid()) { Mean += (Man.Who->GetActorLocation() - Man.Slot) | SquadWay; ++Num; }
	Mean /= FMath::Max(1, Num);
	for (const FSquadMan& Man : Squad)
	{
		AShooterCharacter* Who = Man.Who.Get();
		if (Who == nullptr || Clock < SquadFrom + Man.Wait) continue;
		const FVector Way = Who->GetActorLocation() - Man.Slot;
		const float Aside = Way | Side, Ahead = (Way | SquadWay) - Mean;
		Who->AddMovementInput((SquadWay - Side * FMath::Clamp(Aside * 0.01f, -0.3f, 0.3f)).GetSafeNormal(), FMath::Clamp(1.f - Ahead / 400.f, 0.85f, 1.f));
		if (Who->GetController()) Who->GetController()->SetControlRotation(SquadWay.Rotation());
	}
}

void UPlaytestSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Next >= Steps.Num() && !bEvLive) return;   // the live log goes on after the last step
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC == nullptr || !PC->IsLocalController()) return;
	AShooterCharacter* Me = Cast<AShooterCharacter>(PC->GetPawn());
	if (Me == nullptr && GetWorld()->IsPlayingReplay()) Me = ReplayHero();
	if (Clock < 0.f)
	{
		const bool bFromLoad = FParse::Param(FCommandLine::Get(), TEXT("PlaytestFromLoad"));   // also film the opening
		if (Me == nullptr && !bFromLoad) return;
		Clock = 0.f;
		if (Me) LogState(TEXT("first pawn"), PC, Me);
	}
	if (bWaitOther)
	{
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (*It != Me && It->IsPlayerControlled() && It->GetEqiuppedWeapon()) bWaitOther = false;
		if (bWaitOther) return;
	}
	if (bSync)
	{
		const FVector Here = Me ? Me->GetActorLocation() : SyncFrom;
		bSync = FVector::Dist(Here, SyncFrom) < 300.f;
		SyncFrom = Here;
	}
	if (!bSync) Clock += DeltaTime;
	if (Me && Cam.IsValid())
	{
		// From outside, always looking at the chest
		const FRotator Yaw(0.f, Me->GetActorRotation().Yaw, 0.f);
		const FVector Target = Me->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		const FVector At = Target + Yaw.RotateVector(CamOffset);
		Cam->SetActorLocationAndRotation(At, (Target + Yaw.RotateVector(CamLook) - At).Rotation());
	}
	while (!bSync && Next < Steps.Num() && Steps[Next].Time <= Clock) Run(Steps[Next++], PC, Me);
	for (const TPair<FKey, float>& Stick : Sticks) PC->InputKey(FInputKeyEventArgs::CreateSimulated(Stick.Key, IE_Axis, Stick.Value, 1));
	if (Dummy.IsValid() && Clock < LockUntil) PC->SetControlRotation((Dummy->GetMesh()->GetBoneLocation(LockBone) - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
	if (Me && Dummy.IsValid() && Thumb > 0.f)
	{
		const FRotator To = (Dummy->GetMesh()->GetComponentLocation() + FVector(0.f, 0.f, 110.f) - PC->PlayerCameraManager->GetCameraLocation()).Rotation();
		const FRotator Aim = PC->GetControlRotation();
		Seen.Insert(FVector2D(FMath::FindDeltaAngleDegrees(Aim.Yaw, To.Yaw), FMath::FindDeltaAngleDegrees(Aim.Pitch, To.Pitch)), 0);
		const int32 Late = FMath::Max(1, FMath::RoundToInt(0.2f / DeltaTime));
		if (Seen.Num() > Late) Seen.SetNum(Late);
		const FVector2D Shake(FMath::Sin(Clock * 7.f) + FMath::Sin(Clock * 12.7f), FMath::Sin(Clock * 8.3f) + FMath::Sin(Clock * 14.1f));
		const FVector2D Push = Seen.Last() * Thumb + Shake * 0.09f;
		auto Real = [](double V) { return FMath::Abs(V) < 0.02 ? 0.f : float(FMath::Sign(V) * (0.25 + 0.75 * FMath::Min(FMath::Abs(V), 1.0))); };   // past the dead zone
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightX, IE_Axis, Real(Push.X), 1));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightY, IE_Axis, Real(Push.Y), 1));
	}
	if (bWatchBodies)
	{
		int32 Dead = 0, Lying = 0;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) Dead += It->IsElimed();
		for (TActorIterator<AFallenBody> It(GetWorld()); It; ++It) ++Lying;
		if (Dead != BodiesDead || Lying != BodiesLying) UE_LOG(LogPlaytest, Display, TEXT("[LIE] at %.1f: %d just died, %d lying"), Clock, Dead, Lying);
		BodiesDead = Dead; BodiesLying = Lying;
		// Every fallen body, 1.4 s after its death: where it went, whether it lies still, on the ground and in one piece
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			USkeletalMeshComponent* Body = It->GetMesh();
			if (!It->IsElimed() || !Body) continue;
			FBodyWatch& W = Watched.FindOrAdd(*It);
			const FVector Hips = Body->GetBoneLocation(TEXT("pelvis"));
			if (W.Since < 0.f) { W.Since = Clock; W.From = Hips; }
			const float Speed = Body->GetPhysicsLinearVelocity(TEXT("pelvis")).Size();
			W.Fastest = FMath::Max(W.Fastest, Speed);
			for (const TCHAR* Part : { TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("head") }) W.Longest = FMath::Max(W.Longest, (float)FVector::Dist(Hips, Body->GetBoneLocation(Part)));
			if (W.bTold || Clock - W.Since < 1.4f) continue;
			W.bTold = true;
			FHitResult Ground;
			const FCollisionQueryParams Params(NAME_None, true, *It);
			const bool bGround = GetWorld()->LineTraceSingleByChannel(Ground, Hips + FVector(0.f, 0.f, 15.f), Hips - FVector(0.f, 0.f, 3000.f), ECC_Visibility, Params);
			UE_LOG(LogPlaytest, Display, TEXT("[BODY] %s sim=%d moved %.0f down %.0f over ground %.0f fastest %.0f now %.0f reach %.0f turn %.0f"), *It->GetName(), Body->IsSimulatingPhysics(), FVector::Dist2D(W.From, Hips), W.From.Z - Hips.Z,
				bGround ? Hips.Z - Ground.ImpactPoint.Z : -1.f, W.Fastest, Speed, W.Longest, Body->GetPhysicsAngularVelocityInDegrees(TEXT("pelvis")).Size());
		}
	}
	if (bWatchGuns)
	{
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			AWeapon* Gun = It->GetEqiuppedWeapon();
			if (It->IsElimed() || !Gun || !Gun->GetWeaponMesh() || !It->GetMesh()) continue;
			// Which way the chest points and which way the barrel does (gun meshes: +Y)
			const FVector Across = It->GetMesh()->GetBoneLocation(TEXT("upperarm_r")) - It->GetMesh()->GetBoneLocation(TEXT("upperarm_l"));
			const float Off = FMath::FindDeltaAngleDegrees(Across.Rotation().Yaw - 90.f, Gun->GetWeaponMesh()->GetRightVector().Rotation().Yaw);
			FGunWatch& W = GunsWatched.FindOrAdd(*It);
			++W.Frames;
			if (FMath::Abs(Off) > FMath::Abs(W.Worst)) W.Worst = Off;
			if (FMath::Abs(Off) > 100.f)
			{
				++W.Through;
				if (W.Since < 0.f) UE_LOG(LogPlaytest, Display, TEXT("[GUN] at %.2f %s off %.0f ao %.0f speed %.0f mode %d gun %s"), Clock, *It->GetName(), Off, It->GetAO_Yaw(), It->GetVelocity().Size(), (int32)It->GetCharacterMovement()->MovementMode, *Gun->GetName());
				if (W.Since < 0.f) W.Since = Clock;
				W.Longest = FMath::Max(W.Longest, Clock - W.Since);
			}
			else W.Since = -1.f;
		}
	}
	if (Dummy.IsValid() && DummyWalk != 0.f) Dummy->AddMovementInput(FVector(0.f, FMath::Sin(Clock * 2.4f) > 0.f ? 1.f : -1.f, 0.f), DummyWalk);
	if (SquadFrom >= 0.f) RunSquad();
	if (Me && Clock < FaceUntil)
	{
		// Which way the picture, the controls and the hips point
		const USkeletalMeshComponent* Body = Me->GetMesh();
		const FVector Across = Body->GetBoneLocation(TEXT("thigh_r")) - Body->GetBoneLocation(TEXT("thigh_l"));
		const FRotator Shown = PC->PlayerCameraManager->GetCameraRotation();
		UE_LOG(LogPlaytest, Display, TEXT("[FACE] %.2f cam %.0f/%.0f control %.0f actor %.0f hips %.0f ao %.0f own=%d up=%.0f gun=%s"), Clock, Shown.Yaw, Shown.Pitch, FRotator::NormalizeAxis(PC->GetControlRotation().Yaw), Me->GetActorRotation().Yaw,
			FRotator::NormalizeAxis(Across.Rotation().Yaw - 90.f), Me->GetAO_Yaw(), PC->GetViewTarget() == Me, PC->PlayerCameraManager->GetCameraLocation().Z - Me->GetActorLocation().Z, *GetNameSafe(Me->GetEqiuppedWeapon()));
	}
	if (Me && Dummy.IsValid() && Clock < AimUntil)
	{
		const FRotator To = (Dummy->GetMesh()->GetComponentLocation() + FVector(0.f, 0.f, 88.f) - PC->PlayerCameraManager->GetCameraLocation()).Rotation();
		const FRotator Aim = PC->GetControlRotation();
		UE_LOG(LogPlaytest, Display, TEXT("[AIM] %.3f yaw=%.3f off=%.3f,%.3f weight=%.2f slow=%.2f aim=%d dist=%.0f"), Clock, Aim.Yaw, FMath::FindDeltaAngleDegrees(Aim.Yaw, To.Yaw), FMath::FindDeltaAngleDegrees(Aim.Pitch, To.Pitch),
			Me->GetAimAssist().GetWeight(), Me->GetAimAssist().GetSlowdown(), Me->IsAiming(), Me->GetDistanceTo(Dummy.Get()));
	}
	if (Me && Clock < TrackUntil) LogState(TEXT("track"), PC, Me);
	if (Clock < StepsUntil) for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)   // how the bodies go over stairs: where they are, where they are seen
	{
		const UCharacterMovementComponent* Legs = It->GetCharacterMovement();
		if (*It == Me || It->GetVelocity().SizeSquared2D() > 100.) UE_LOG(LogPlaytest, Display, TEXT("[STEP] %.4f %s mode %d feet %.2f mesh %.2f pelvis %.2f cam %.2f speed %.0f"), GetWorld()->GetTimeSeconds(), *It->GetName(), (int32)Legs->MovementMode,
			It->GetActorLocation().Z - It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), It->GetMesh()->GetComponentLocation().Z, It->GetMesh()->GetBoneLocation(TEXT("pelvis")).Z, *It == Me ? PC->PlayerCameraManager->GetCameraLocation().Z : 0., It->GetVelocity().Size2D());
	}
	if (Me && Clock < WallUntil && !WallOut.IsZero())
	{
		float Deepest = 1000.f;
		FName Which;
		for (int32 i = 1; i < Me->GetMesh()->GetNumBones(); ++i)
		{
			const FName Bone = Me->GetMesh()->GetBoneName(i);
			const FString Name = Bone.ToString();
			if (Name.StartsWith(TEXT("ik_")) || Name.Contains(TEXT("weapon")) || Name.Contains(TEXT("interaction")) || Name.Contains(TEXT("center_of_mass"))) continue;
			const float Off = FVector::DotProduct(Me->GetMesh()->GetBoneLocation(Bone) - LastSmash, WallOut);
			if (Off < Deepest) { Deepest = Off; Which = Bone; }
		}
		auto Off = [&](const TCHAR* Bone) { return FVector::DotProduct(Me->GetMesh()->GetBoneLocation(Bone) - LastSmash, WallOut); };
		UE_LOG(LogPlaytest, Display, TEXT("[WALL] %.3f middle %.1f eye %.1f boom %.1f deepest %.1f %s | head %.1f chest %.1f pelvis %.1f feet %.1f %.1f | view %.0f body %.0f speed %.0f first %d crouch %d"), Clock,
			FVector::DotProduct(Me->GetActorLocation() - LastSmash, WallOut), FVector::DotProduct(PC->PlayerCameraManager->GetCameraLocation() - LastSmash, WallOut), FVector::DotProduct(Me->FindComponentByClass<USpringArmComponent>()->GetComponentLocation() - LastSmash, WallOut),
			Deepest, *Which.ToString(), Off(TEXT("head")), Off(TEXT("spine_03")), Off(TEXT("pelvis")), Off(TEXT("foot_l")), Off(TEXT("foot_r")),
			PC->GetControlRotation().Yaw, Me->GetActorRotation().Yaw, Me->GetVelocity().Size2D(), Me->IsInFirstPersonView(), Me->bIsCrouched);
	}
	if (Clock < LegsUntil) for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const UCharacterMovementComponent* Move = It->GetCharacterMovement();
		if (!It->IsPlayerControlled() || Move == nullptr) continue;
		const FVector L = It->GetActorLocation();
		UE_LOG(LogPlaytest, Display, TEXT("[LEGS] %.3f %s %.0f %.0f feet %.1f v %.0f %.0f mode %d.%d crouch %d ladder %d climbs %d over %d first %d aim %d shield %.2f hp %.0f out %d shift %.1f"), Clock, *It == Me ? TEXT("me") : TEXT("other"), L.X, L.Y,
			L.Z - It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), It->GetVelocity().Size2D(), It->GetVelocity().Z, (int32)Move->MovementMode.GetValue(), (int32)Move->CustomMovementMode, It->bIsCrouched, It->IsOnLadderState(), It->IsClimbing(),
			It->IsClimbingOver(), It->IsInFirstPersonView(), It->IsAimingConst(), It->GetSpawnProtectionLeft(), It->getHealth(), It->IsElimed(), It->GetWallShift());
	}
	Film(PC, Me);
}

void UPlaytestSubsystem::Film(APlayerController* PC, AShooterCharacter* Me)
{
	// Real time, also in slow motion
	const float Delta = FApp::GetDeltaTime();
	if (bHideTags)
	{
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			TInlineComponentArray<UWidgetComponent*> Tags(*It);
			for (UWidgetComponent* Each : Tags) { Each->SetVisibility(false); Each->SetHiddenInGame(true); }
		}
	}
	if (bGod && Me) Me->SetCanBeDamaged(false);
	if (bChaseMe && Me && Chased.Get() != Me && (!Chased.IsValid() || Chased->IsElimed() || GetWorld()->IsPlayingReplay()))
	{
		// A jump in a replay makes everybody again, and the player comes back after dying: the camera goes with them
		Chased = Me; bOrbitFresh = true;
	}

	if (FlyCam.IsValid() && FlyAt.Num() > 1)
	{
		FlyAge += Delta;
		const float T = FMath::Clamp(FlyAge / FMath::Max(FlySecs, 0.01f), 0.f, 1.f);
		const float At = T * (FlyAt.Num() - 1);
		const int32 i = FMath::Clamp(FMath::FloorToInt(At), 0, FlyAt.Num() - 2);
		const float F = At - i;
		auto P = [this](int32 k) { return FlyAt[FMath::Clamp(k, 0, FlyAt.Num() - 1)]; };
		auto Q = [this](int32 k) { const FRotator& R = FlyLook[FMath::Clamp(k, 0, FlyLook.Num() - 1)]; return FVector(R.Pitch, R.Yaw, R.Roll); };
		auto Spline = [F, i](auto Get) { const FVector A = Get(i - 1), B = Get(i), C = Get(i + 1), D = Get(i + 2); return 0.5f * ((2.f * B) + (C - A) * F + (2.f * A - 5.f * B + 4.f * C - D) * F * F + (3.f * B - A - 3.f * C + D) * F * F * F); };
		const FVector R = Spline(Q);
		FlyCam->SetActorLocationAndRotation(Spline(P), FRotator(R.X, R.Y, R.Z));
		if (ACameraActor* Lens = Cast<ACameraActor>(FlyCam.Get())) Lens->GetCameraComponent()->SetFieldOfView(FMath::Lerp(FlyFov.X, FlyFov.Y, T));
	}
	else if (FlyCam.IsValid() && Chased.IsValid() && bOrbit)
	{
		// Round and round them, in real time also in slow motion
		OrbitYaw += OrbitSpeed * Delta;
		OrbitCenter = bOrbitFresh ? Chased->GetActorLocation() : FMath::VInterpTo(OrbitCenter, Chased->GetActorLocation(), Delta, 5.f);
		// Walls and cars come between: the camera moves in, quickly, and back out slowly
		const FVector Look = OrbitCenter + FVector(0.f, 0.f, OrbitLookZ);
		const FVector Want = OrbitCenter + FRotator(0.f, OrbitYaw, 0.f).Vector() * OrbitRadius + FVector(0.f, 0.f, OrbitHeight);
		FHitResult Hit;
		FCollisionQueryParams Params(NAME_None, false, Chased.Get());
		const float Free = GetWorld()->SweepSingleByChannel(Hit, Look, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(18.f), Params) ? FMath::Max(0.25f, Hit.Time - 0.05f) : 1.f;
		OrbitReach = bOrbitFresh || Free < OrbitReach ? FMath::FInterpTo(OrbitReach, Free, Delta, bOrbitFresh ? 1000.f : 18.f) : FMath::FInterpTo(OrbitReach, Free, Delta, 2.5f);
		const FVector At = Look + (Want - Look) * OrbitReach;
		FlyCam->SetActorLocationAndRotation(At, (Look - At).Rotation());
		bOrbitFresh = false;
	}
	else if (FlyCam.IsValid() && Chased.IsValid() && bWatch)
	{
		// A camera on a stand that pans after them
		WatchRot = FMath::RInterpTo(WatchRot, (Chased->GetActorLocation() + FVector(0.f, 0.f, OrbitLookZ) - WatchAt).Rotation(), Delta, 4.f);
		FlyCam->SetActorLocationAndRotation(WatchAt, WatchRot);
	}
	else if (FlyCam.IsValid() && Chased.IsValid())
	{
		// Behind somebody, with a calm hand
		const float Swing = FMath::FindDeltaAngleDegrees(ChaseYaw, Chased->GetActorRotation().Yaw) * FMath::Min(1.f, Delta * 1.5f);
		ChaseYaw += FMath::Clamp(Swing, -45.f * Delta, 45.f * Delta);
		const FRotator Yaw(0.f, ChaseYaw, 0.f);
		const FVector Want = Chased->GetActorLocation() + Yaw.RotateVector(ChaseOffset);
		const FVector At = FVector::DistSquared(Want, FlyCam->GetActorLocation()) > FMath::Square(900.f) ? Want : FMath::VInterpTo(FlyCam->GetActorLocation(), Want, Delta, 4.f);
		FlyCam->SetActorLocationAndRotation(At, (Chased->GetActorLocation() + Yaw.RotateVector(ChaseLook) - At).Rotation());
	}

	if (FillLight.IsValid()) FillLight->SetActorLocation(PC->PlayerCameraManager->GetCameraLocation() + PC->PlayerCameraManager->GetCameraRotation().RotateVector(FVector(-30.f, -45.f, 40.f)));

	if (SwarmCount > 0 && Me && (SwarmAge += GetWorld()->GetDeltaSeconds()) > 0.35f)
	{
		// Always somebody round the next corner: far ones come closer, unseen on both ends
		SwarmAge = 0.f;
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
		const FVector Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
		auto InView = [&](const FVector& At)
		{
			FHitResult Hit;
			FCollisionQueryParams Params(NAME_None, true, Me);
			return ((At - Eye).GetSafeNormal2D() | Ahead) > 0.35f && !GetWorld()->LineTraceSingleByChannel(Hit, Eye, At, ECC_WorldStatic, Params);
		};
		int32 Close = 0;
		AShooterCharacter* Far = nullptr;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Me || It->IsElimed() || (Me->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Me->GetTeam())) continue;
			const FVector To = It->GetActorLocation() - Eye;
			if (To.Size2D() < SwarmReach && (To.GetSafeNormal2D() | Ahead) > 0.3f) ++Close;
			else if (!InView(It->GetActorLocation())) Far = *It;
		}
		for (int32 Try = 0; Far && Nav && Close < SwarmCount && Try < 24; ++Try)
		{
			const FVector Way = FRotator(0.f, FMath::FRandRange(-42.f, 42.f), 0.f).RotateVector(Ahead);
			FNavLocation On;
			if (!Nav->ProjectPointToNavigation(Me->GetActorLocation() + Way * FMath::FRandRange(0.4f, 0.95f) * SwarmReach, On, FVector(150.f, 150.f, 250.f))) continue;
			const FVector At = On.Location + FVector(0.f, 0.f, 95.f);
			if (InView(At) || InView(At + FVector(0.f, 0.f, 70.f))) continue;
			if (Far->TeleportTo(At, (Me->GetActorLocation() - At).Rotation())) break;
		}
	}

	if (HuntLeft > 0.f && Me && !Me->IsElimed())
	{
		HuntLeft -= DeltaHunt(PC, Me);
		if (HuntLeft <= 0.f && bTrigger) { bTrigger = false; PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Released, 0.f)); }
	}

	if ((RecLeft > 0 || bEvLive) && bRecEvents) LogEvents(PC, Me);
	if (RecLeft > 0)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Trailer") / RecName / FString::Printf(TEXT("%05d.png"), RecFrame++), bRecUI, false);
		if (--RecLeft == 0) UE_LOG(LogPlaytest, Display, TEXT("[PT] rec %s done, %d pictures"), *RecName, RecFrame);
	}
}

void UPlaytestSubsystem::LogEvents(APlayerController* PC, AShooterCharacter* Me)
{
	// One line per thing that makes a sound, on the picture it shows in: [EV] take picture what detail distance mine
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	auto Say = [&](const TCHAR* What, const FString& Detail, const FVector& Where, bool bMine)
	{
		if (bEvLive)
		{
			// While playing: the replay's clock and the wall clock, to find the moment in the replay and on the screen recording
			const UDemoNetDriver* Demo = GetWorld()->GetDemoNetDriver();
			if (FCString::Strcmp(What, TEXT("shot")) == 0 && !bMine) return;
			UE_LOG(LogPlaytest, Display, TEXT("[EVL] %.3f %s %s %s %.0f %d"), Demo ? Demo->GetDemoCurrentTime() : -1.f, *FDateTime::Now().ToString(TEXT("%H:%M:%S.%s")), What, *Detail, FVector::Dist(Eye, Where), bMine ? 1 : 0);
			return;
		}
		UE_LOG(LogPlaytest, Display, TEXT("[EV] %s %d %s %s %.0f %d"), *RecName, RecFrame, What, *Detail, FVector::Dist(Eye, Where), bMine ? 1 : 0);
	};
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		AShooterCharacter* Who = *It;
		const TWeakObjectPtr<AShooterCharacter> Key(Who);
		const bool bMine = Who == Me;
		AWeapon* Gun = Who->GetEqiuppedWeapon();
		const int32 Ammo = Gun ? Gun->GetAmmo() : -1;
		if (const TPair<TWeakObjectPtr<AWeapon>, int32>* Was = EvAmmo.Find(Key); Was && Gun && Was->Key.Get() == Gun && Ammo < Was->Value)
		{
			for (int32 i = Ammo; i < Was->Value; ++i) Say(TEXT("shot"), Gun->GetClass()->GetName(), Who->GetActorLocation(), bMine);
		}
		EvAmmo.Add(Key, TPair<TWeakObjectPtr<AWeapon>, int32>(Gun, Ammo));
		const float Health = Who->getHealth();
		if (const float* Was = EvHealth.Find(Key); Was && Health < *Was - 0.5f && !Who->IsElimed()) Say(TEXT("hit"), FString::Printf(TEXT("%.0f"), *Was - Health), Who->GetActorLocation(), bMine);
		EvHealth.Add(Key, Health);
		if (bAirScan)
		{
			// How far the feet are above whatever is below them; long or high air time is the "flying bots" bug
			const float Half = Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FVector Feet = Who->GetActorLocation() - FVector(0.f, 0.f, Half);
			FHitResult Floor;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(AirScan), false, Who);
			const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, Feet, Feet - FVector(0.f, 0.f, 5000.f), ECC_Visibility, Params);
			const float Gap = bFloor ? Feet.Z - Floor.Location.Z : 5000.f;
			const UCharacterMovementComponent* Move = Who->GetCharacterMovement();
			const UDemoNetDriver* Demo = GetWorld()->GetDemoNetDriver();
			const float T = Demo ? Demo->GetDemoCurrentTime() : Clock;
			FVector2f& Air = AirTime.FindOrAdd(Key, FVector2f(0.f, -10.f));
			Air.X = (Gap > 60.f && !Who->IsElimed()) ? Air.X + GetWorld()->GetDeltaSeconds() : 0.f;
			if (Air.X > 0.6f && T - Air.Y > 0.5f)
			{
				Air.Y = T;
				UE_LOG(LogPlaytest, Display, TEXT("[AIR] %.2f %s gap=%.0f air=%.1fs vel=%s mode=%d loc=%s"), T, *Who->GetName(), Gap, Air.X,
					Move ? *Move->Velocity.ToCompactString() : TEXT("-"), Move ? (int32)Move->MovementMode.GetValue() : -1, *Who->GetActorLocation().ToCompactString());
			}
			if (Who->IsElimed() && !EvDead.Contains(Key))
				UE_LOG(LogPlaytest, Display, TEXT("[AIRDEATH] %.2f %s gap=%.0f vel=%s mode=%d loc=%s"), T, *Who->GetName(), Gap,
					Move ? *Move->Velocity.ToCompactString() : TEXT("-"), Move ? (int32)Move->MovementMode.GetValue() : -1, *Who->GetActorLocation().ToCompactString());
		}
		if (Who->IsElimed() && !EvDead.Contains(Key)) { EvDead.Add(Key); Say(TEXT("kill"), Who->GetName(), Who->GetActorLocation(), bMine); }
		else if (!Who->IsElimed()) EvDead.Remove(Key);
	}
	// The player's own kills: their score goes up
	if (APlayerState* Own = GetWorld()->IsPlayingReplay() ? (Me ? Me->GetPlayerState() : nullptr) : PC->PlayerState.Get(); Own && bEvLive)
	{
		if (EvScore >= 0.f && Own->GetScore() > EvScore) Say(TEXT("mykill"), FString::Printf(TEXT("%.0f"), Own->GetScore()), Me ? Me->GetActorLocation() : Eye, true);
		EvScore = Own->GetScore();
	}
	if (Me)
	{
		const bool bReload = Me->GetCombatState() == ECombatState::ECS_Reloading;
		if (bReload && !bEvReload) Say(TEXT("reload"), GetNameSafe(Me->GetEqiuppedWeapon() ? Me->GetEqiuppedWeapon()->GetClass() : nullptr), Me->GetActorLocation(), true);
		bEvReload = bReload;
	}
	TSet<TWeakObjectPtr<AActor>> Alive;
	for (TActorIterator<AProjectile> It(GetWorld()); It; ++It)
	{
		if (It->IsA<AProjectileBullet>()) continue;
		const TWeakObjectPtr<AActor> Key(*It);
		Alive.Add(Key);
		if (!EvShells.Contains(Key)) Say(TEXT("launch"), It->GetClass()->GetName(), It->GetActorLocation(), It->GetOwner() == Me || It->GetInstigator() == Me);
		EvShells.Add(Key, It->GetActorLocation());
	}
	for (auto Shell = EvShells.CreateIterator(); Shell; ++Shell)
	{
		if (Alive.Contains(Shell->Key)) continue;
		Say(TEXT("boom"), TEXT("-"), Shell->Value, false);
		Shell.RemoveCurrent();
	}
	if (const ABomb* Bomb = ABomb::Get(this))
	{
		const int32 State = (int32)Bomb->GetState();
		if (EvBomb >= 0 && State != EvBomb) Say(TEXT("bomb"), FString::FromInt(State), Bomb->GetActorLocation(), false);
		EvBomb = State;
	}
}

AShooterCharacter* UPlaytestSubsystem::ReplayHero() const
{
	// In a replay nobody belongs to this machine: the player is whoever is not a bot, alive before dead
	AShooterCharacter* Best = nullptr;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const APlayerState* Who = It->GetPlayerState();
		if (Who == nullptr || Who->IsABot() || Who->IsSpectator()) continue;
		if (Best == nullptr || (Best->IsElimed() && !It->IsElimed())) Best = *It;
	}
	return Best;
}

float UPlaytestSubsystem::DeltaHunt(APlayerController* PC, AShooterCharacter* Me)
{
	// Plays like somebody who knows what they do: runs its way, turns to whoever comes into sight, fires, goes on
	const float Delta = GetWorld()->GetDeltaSeconds();
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	const FRotator Aim = PC->GetControlRotation();
	auto Chest = [](const AShooterCharacter* Who) { return Who->GetMesh()->GetBoneLocation(TEXT("spine_03")); };
	const bool bSniper = Me->GetEqiuppedWeapon() && Me->GetEqiuppedWeapon()->GetWeaponType() == EWeaponType::EWT_SniperRifle;
	auto Sees = [&](const AShooterCharacter* Who)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(NAME_None, true, Me);
		TArray<AActor*> Own; Me->GetAttachedActors(Own); Params.AddIgnoredActors(Own);
		return !GetWorld()->LineTraceSingleByChannel(Hit, Eye, Chest(Who), ECC_Visibility, Params) || Hit.GetActor() == Who || (Hit.GetActor() && Hit.GetActor()->GetOwner() == Who);
	};
	PreyAge += Delta;
	// Out of sight for a moment is not gone; after a kill it takes a breath before it looks for the next
	LostAge = Prey.IsValid() && PreyAge > 0.4f && !Sees(Prey.Get()) ? LostAge + Delta : 0.f;
	if (Prey.IsValid() && (Prey->IsElimed() || LostAge > 0.9f)) { Prey.Reset(); PreyAge = -0.35f; LostAge = 0.f; }
	if (!Prey.IsValid() && PreyAge > 0.f)
	{
		float Best = HuntReach;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Me || It->IsElimed() || (Me->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Me->GetTeam())) continue;
			const FVector To = Chest(*It) - Eye;
			const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Aim.Yaw, To.Rotation().Yaw));
			const float Score = To.Size() * (1.f + Off / 60.f);
			// Ahead of it, or close enough to be a danger: a person turns to those, the rest can wait
			if (Off < (To.Size() < 1100.f ? 115.f : 55.f) && Score < Best && Sees(*It)) { Best = Score; Prey = *It; PreyAge = 0.f; }
		}
	}
	HuntPathAge += Delta;
	if (HuntPathAge > 0.5f)
	{
		HuntPathAge = 0.f;
		HuntPath.Reset();
		// No place given: to the nearest enemy
		FVector Goal = HuntGoal;
		float Best = MAX_flt;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It && HuntGoal.IsZero(); ++It)
		{
			if (*It == Me || It->IsElimed() || (Me->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Me->GetTeam())) continue;
			if (const float Dist = Me->GetDistanceTo(*It); Dist < Best) { Best = Dist; Goal = It->GetActorLocation(); }
		}
		if (UNavigationPath* Way = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Me->GetActorLocation(), Goal, Me)) HuntPath = Way->PathPoints;
	}
	FVector Walk = FVector::ZeroVector;
	for (const FVector& Point : HuntPath) if (FVector::Dist2D(Point, Me->GetActorLocation()) > 90.f) { Walk = (Point - Me->GetActorLocation()).GetSafeNormal2D(); break; }
	// Hanging on a corner: step aside, then over it
	HuntStuck = !Walk.IsZero() && Me->GetVelocity().Size2D() < 60.f ? HuntStuck + Delta : FMath::Max(0.f, HuntStuck - Delta * 2.f);
	if (HuntStuck > 0.25f) Walk = (Walk * 0.3f + FVector(-Walk.Y, Walk.X, 0.f) * (FMath::Fmod(HuntStuck, 1.6f) < 0.9f ? 1.f : -1.f)).GetSafeNormal2D();
	if (HuntStuck > 0.7f && FMath::Fmod(HuntStuck, 0.9f) < Delta * 1.5f) static_cast<ACharacter*>(Me)->Jump();
	// Keeps its distance in a fight and moves sideways
	const float Near = Prey.IsValid() ? Me->GetDistanceTo(Prey.Get()) : MAX_flt;
	if (Near < 900.f) { const FVector To = (Prey->GetActorLocation() - Me->GetActorLocation()).GetSafeNormal2D(); Walk = (FVector(-To.Y, To.X, 0.f) * (FMath::Sin(Clock * 0.8f) > 0.f ? 1.f : -1.f) - To * (Near < 450.f ? 0.8f : 0.f)).GetSafeNormal2D(); }
	HuntWalk = FMath::VInterpTo(HuntWalk, Walk, Delta, Walk.IsZero() ? 4.f : 3.5f);
	if (HuntWalk.Size2D() > 0.05f) Me->AddMovementInput(HuntWalk.GetSafeNormal2D(), FMath::Min(1.f, HuntWalk.Size2D()) * (Prey.IsValid() ? 0.55f : 1.f));

	FRotator Want = Aim;
	if (Prey.IsValid()) Want = ((bSniper ? Prey->GetMesh()->GetBoneLocation(TEXT("head")) + FVector(0.f, 0.f, 4.f) : Chest(Prey.Get()) + FVector(0.f, 0.f, 8.f)) + Prey->GetVelocity() * 0.03f - Eye).Rotation();
	else if (HuntWalk.Size2D() > 0.3f) Want = FRotator(FMath::Sin(Clock * 1.3f) * 1.2f, HuntWalk.Rotation().Yaw + FMath::Sin(Clock * 0.9f) * 3.f, 0.f);
	// A spring instead of a machine: speeds up, overshoots a hair, settles
	const FVector2D Off(FMath::FindDeltaAngleDegrees(Aim.Yaw, Want.Yaw), FMath::FindDeltaAngleDegrees(Aim.Pitch, Want.Pitch));
	// A steady hand: never faster than a person turns, so the body and the camera do not whip round
	const float Stiff = Prey.IsValid() ? HuntSpeed * HuntSpeed : 9.f, Damp = 2.f * FMath::Sqrt(Stiff) * 0.95f;
	HuntTurn += (Off * Stiff - HuntTurn * Damp) * Delta;
	const float MaxTurn = Prey.IsValid() ? 170.f : 75.f;
	HuntTurn = FVector2D(FMath::Clamp(HuntTurn.X, -MaxTurn, MaxTurn), FMath::Clamp(HuntTurn.Y, -60.f, 60.f));
	// Once it is on somebody it stays on them
	const float Hold = Prey.IsValid() ? FMath::GetMappedRangeValueClamped(FVector2D(0.3f, 0.8f), FVector2D(0.f, 0.1f), PreyAge) : 0.f;
	PC->SetControlRotation(FRotator(FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch) + HuntTurn.Y * Delta + Off.Y * Hold, -80.f, 80.f), Aim.Yaw + HuntTurn.X * Delta + Off.X * Hold, 0.f));

	const bool bReload = Me->GetCombatState() == ECombatState::ECS_Reloading;
	const bool bFire = Prey.IsValid() && PreyAge > 0.12f && !bReload && (bSniper ? !bTrigger && PreyAge > 0.7f && Off.Size() < 0.35f : Off.Size() < (bTrigger ? 2.2f : 1.f));
	if (bFire != bTrigger)
	{
		bTrigger = bFire;
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, bFire ? IE_Pressed : IE_Released, bFire ? 1.f : 0.f));
	}
	return Delta;
}

void UPlaytestSubsystem::Run(const FStep& Step, APlayerController* PC, AShooterCharacter* Me)
{
	const FString& Cmd = Step.Command;
	TArray<FString> A;
	Step.Args.ParseIntoArrayWS(A);
	auto Num = [&A](int32 i) { return A.IsValidIndex(i) ? FCString::Atof(*A[i]) : 0.f; };
	auto Key = [&](EInputEvent Event)
	{
		const FKey K(*Step.Args);
		PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), K, Event, Event == IE_Pressed ? 1.f : 0.f, false, 0));
	};
	UE_LOG(LogPlaytest, Display, TEXT("[PT] %s %.2f %s %s"), *Tag, Clock, *Cmd, *Step.Args);

	// hostleft : the main menu as after the host went away. menustate : what is open there
	if (Cmd == TEXT("hostleft") || Cmd == TEXT("menustate"))
	{
		for (TObjectIterator<UMenu> It; It; ++It)
		{
			if (It->GetWorld() != GetWorld() || !It->IsInViewport()) continue;
#if !UE_BUILD_SHIPPING
			if (Cmd == TEXT("hostleft")) It->TestHostLeft();
#endif
			bool bWeapons = false;
			for (TObjectIterator<UWeaponsPage> Page; Page; ++Page) bWeapons |= Page->GetWorld() == GetWorld() && Page->IsInViewport();
			UE_LOG(LogPlaytest, Display, TEXT("[PT] list open %d, weapons open %d"), It->IsListOpen(), bWeapons);
		}
		return;
	}
	// hitwith <damage> : the dummy takes that much from the gun in the own hands
	if (Cmd == TEXT("hitwith") && Dummy.IsValid() && Me && Me->GetCombat()) UGameplayStatics::ApplyDamage(Dummy.Get(), Num(0), Me->GetController(), Me->GetCombat()->GetHudEquippedWeapon(), UDamageType::StaticClass());
	// hostammo : the host puts every other player in the open and a box for the gun in hand four metres away. faceammo : looks at the nearest box. ammo : what is carried
	if (Cmd == TEXT("hostammo") || Cmd == TEXT("faceammo") || Cmd == TEXT("ammo"))
	{
		auto Nearest = [&](const AShooterCharacter& Of)
		{
			AAmmoPickUp* Best = nullptr;
			const UCombatComponent* Combat = Of.GetCombat();
			const AWeapon* Gun = Combat ? Combat->GetHudEquippedWeapon() : nullptr;
			for (TActorIterator<AAmmoPickUp> It(GetWorld()); It; ++It) if (!It->IsHidden() && Gun && It->GetAmmoWeaponType() == Gun->GetWeaponTypeConst() && (Best == nullptr || It->GetDistanceTo(&Of) < Best->GetDistanceTo(&Of))) Best = *It;
			return Best;
		};
		if (Cmd == TEXT("hostammo")) for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			AAmmoPickUp* Box = *It == Me ? nullptr : Nearest(**It);
			if (Box == nullptr) continue;
			It->TeleportTo(FVector(-9000., 7900., 100.), It->GetActorRotation());
			AAmmoPickUp* New = GetWorld()->SpawnActor<AAmmoPickUp>(Box->GetClass(), It->GetActorLocation() + FVector(400., 0., -80.), FRotator::ZeroRotator);
			UE_LOG(LogPlaytest, Display, TEXT("[PT] %s for %s"), *GetNameSafe(New), *It->GetName());
		}
		else if (Me && Cmd == TEXT("faceammo"))
		{
			AAmmoPickUp* Box = Nearest(*Me);
			if (Box && Me->GetController()) Me->GetController()->SetControlRotation(FRotator(0., (Box->GetActorLocation() - Me->GetActorLocation()).Rotation().Yaw, 0.));
			UE_LOG(LogPlaytest, Display, TEXT("[PT] faceammo %s %.0f away"), *GetNameSafe(Box), Box ? Box->GetDistanceTo(Me) : 0.f);
		}
		else if (Me && Me->GetCombat()) UE_LOG(LogPlaytest, Display, TEXT("[PT] carried %d"), Me->GetCombat()->GetHudCarriedAmmo());
		return;
	}
	if (Cmd == TEXT("press")) Key(IE_Pressed);
	else if (Cmd == TEXT("release")) Key(IE_Released);
	else if (Cmd == TEXT("tap"))
	{
		Key(IE_Pressed);
		FStep Up{ Clock + 0.06f, TEXT("release"), Step.Args };
		int32 At = Next;
		while (At < Steps.Num() && Steps[At].Time <= Up.Time) ++At;
		Steps.Insert(Up, At);
	}
	else if (Cmd == TEXT("look")) PC->SetControlRotation(FRotator(Num(0), Num(1), 0.f));
	else if (Cmd == TEXT("turn")) PC->SetControlRotation(PC->GetControlRotation() + FRotator(Num(1), Num(0), 0.f));   // turn yaw [pitch]
	else if (Cmd == TEXT("wear") && Me && Me->HasAuthority() && Me->GetPlayerState<AShooterPlayerState>())
	{
		// wear side look: a new life on that side (0 = none) with its nth look
		AShooterPlayerState* Mine = Me->GetPlayerState<AShooterPlayerState>();
		Mine->SetPlayerId(256 + (int32)Num(1));
		if (Num(0) > 0.f) Mine->SetTeam(Num(0) > 1.f ? ETeam::ET_GreyTeam : ETeam::ET_GreenTeam);
		Me->ServerSelfRespawn();
	}
	else if (Cmd == TEXT("tp") && Me) Me->TeleportTo(FVector(Num(0), Num(1), Num(2)), Me->GetActorRotation());
	else if (Cmd == TEXT("smashcount"))   // what fell or broke, as this machine sees it
	{
		const ASmashProps* Things = ASmashProps::Get(this);
		UE_LOG(LogPlaytest, Display, TEXT("[PT] %s props: %s"), *Tag, Things ? *Things->Count() : TEXT("none here"));
	}
	else if (Cmd == TEXT("gosmash") && Me && A.Num() > 2)   // gosmash mesh nth distance [other]: stands before that prop and looks at it; other = the host puts another player there
	{
		const ASmashProps* Things = ASmashProps::Get(this);
		FVector Where = FVector::ZeroVector;
		bool bDone = false;
		AShooterCharacter* Who = Me;
		if (A.Num() > 3) for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (*It != Me && It->IsPlayerControlled()) Who = *It;
		if (Things && Things->Find(A[0], (int32)Num(1), Where)) LastSmash = Where;   // distance 0: only to aim at
		if (Num(2) > 0.f && !Where.IsZero()) for (int32 i = 0; i < 24 && !bDone; ++i)
		{
			const FVector Spot = Where + FRotator(0.f, i * 45.f, 0.f).Vector() * Num(2) * (i < 8 ? 1.f : i < 16 ? 0.7f : 1.4f) + FVector(0.f, 0.f, 70.f);
			FHitResult Wall, Floor;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(GoSmash), false, Who);
			Params.AddIgnoredActor(Me);
			if (GetWorld()->LineTraceSingleByChannel(Wall, Spot, Where + FVector(0.f, 0.f, 5.f), ECC_Visibility, Params) && FVector::Dist(Wall.ImpactPoint, Where) > 60.f) continue;
			if (!GetWorld()->LineTraceSingleByChannel(Floor, Spot, Spot - FVector(0.f, 0.f, 260.f), ECC_Visibility, Params) || Floor.bStartPenetrating) continue;
			if (!Who->TeleportTo(Floor.ImpactPoint + FVector(0.f, 0.f, 92.f), Who->GetActorRotation())) continue;
			bDone = true;
			if (Who != Me) break;
			PC->SetControlRotation((Where - (Floor.ImpactPoint + FVector(0.f, 0.f, 155.f))).Rotation());
			LastSmash = Where;
		}
		UE_LOG(LogPlaytest, Display, TEXT("[PT] %s gosmash %s %s at %s"), *Tag, *A[0], bDone ? TEXT("ok") : TEXT("NO PLACE"), *Where.ToCompactString());
	}
	else if (Cmd == TEXT("gowall") && Me && A.Num() > 2)   // gowall word nth distance: stands that far from a mesh with the word in its name and looks at it
	{
		TArray<AStaticMeshActor*> Found;
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It) if (It->GetStaticMeshComponent()->GetStaticMesh() && It->GetStaticMeshComponent()->GetStaticMesh()->GetName().Contains(A[0])) Found.Add(*It);
		Found.Sort([](const AStaticMeshActor& L, const AStaticMeshActor& R) { return L.GetName() < R.GetName(); });
		bool bDone = false;
		for (int32 n = (int32)Num(1); n < Found.Num() && !bDone; ++n)
		{
			const FBox Box = Found[n]->GetComponentsBoundingBox();
			const float Reach = Box.GetExtent().Size2D() + Num(2) + 300.f;
			for (int32 i = 0; i < 16 && !bDone; ++i)
			{
				const FVector Dir = FRotator(0.f, i * 22.5f, 0.f).Vector();
				const FVector Mid(Box.GetCenter().X, Box.GetCenter().Y, FMath::Min(Box.GetCenter().Z, Box.Min.Z + 170.f));
				FHitResult Wall, Floor, Back;
				const FCollisionQueryParams Params(SCENE_QUERY_STAT(GoWall), true, Me);
				if (!GetWorld()->LineTraceSingleByChannel(Wall, Mid + Dir * Reach, Mid, ECC_Visibility, Params) || Wall.GetActor() != Found[n] || Wall.bStartPenetrating) continue;
				const FVector Flat = FVector(Wall.ImpactNormal.X, Wall.ImpactNormal.Y, 0.f).GetSafeNormal();
				if (Flat.IsNearlyZero() || FMath::Abs(Wall.ImpactNormal.Z) > 0.5f) continue;
				const FVector Spot = Wall.ImpactPoint + Flat * Num(2);
				if (GetWorld()->LineTraceSingleByChannel(Back, Spot, Wall.ImpactPoint + Flat * 5.f, ECC_Visibility, Params)) continue;
				if (!GetWorld()->LineTraceSingleByChannel(Floor, Spot + FVector(0.f, 0.f, 40.f), Spot - FVector(0.f, 0.f, 320.f), ECC_Visibility, Params) || Floor.bStartPenetrating) continue;
				if (!Me->TeleportTo(Floor.ImpactPoint + FVector(0.f, 0.f, 92.f), Me->GetActorRotation())) continue;
				LastSmash = Wall.ImpactPoint;
				WallOut = Flat;
				bDone = true;
			}
		}
		UE_LOG(LogPlaytest, Display, TEXT("[PT] %s gowall %s %s at %s of %d"), *Tag, *A[0], bDone ? TEXT("ok") : TEXT("NO PLACE"), *LastSmash.ToCompactString(), Found.Num());
	}
	else if (Cmd == TEXT("aimsmash")) PC->SetControlRotation((LastSmash - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
	else if (Cmd == TEXT("boom")) ASmashProps::Blast(this, LastSmash, Num(0));
	else if (Cmd == TEXT("face") && Me)
	{
		const AShooterCharacter* Nearest = nullptr;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It != Me && !It->IsElimed() && (Nearest == nullptr || Me->GetDistanceTo(*It) < Me->GetDistanceTo(Nearest))) Nearest = *It;
		}
		if (Nearest) PC->SetControlRotation((Nearest->GetActorLocation() + FVector(0.f, 0.f, 25.f) - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
	}
	else if (Cmd == TEXT("shot"))
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Playtest") / (Step.Args + TEXT(".png")), true, false);
	}
	else if (Cmd == TEXT("top"))
	{
		// top x y z width [part of a mesh name ...]: straight down without perspective, north (+X) up; meshes with such names are left out, to look into rooms
		ACameraActor* New = GetWorld()->SpawnActor<ACameraActor>(FVector(Num(0), Num(1), Num(2)), FRotator(-90.f, 0.f, 0.f));
		New->GetCameraComponent()->SetProjectionMode(ECameraProjectionMode::Orthographic);
		New->GetCameraComponent()->SetOrthoWidth(Num(3));
		for (int32 i = 4; i < A.Num(); ++i) for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It) if (GetNameSafe(It->GetStaticMeshComponent()->GetStaticMesh()).Contains(A[i])) It->SetActorHiddenInGame(true);
		New->GetCameraComponent()->SetAspectRatio(1.f);
		New->GetCameraComponent()->bConstrainAspectRatio = false;
		PC->SetViewTarget(New);
		PC->PlayerCameraManager->CameraStyle = TEXT("FreeCam");
	}
	else if (Cmd == TEXT("shotnoui")) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Playtest") / (Step.Args + TEXT(".png")), false, false);
	else if (Cmd == TEXT("cam"))
	{
		if (Step.Args == TEXT("off"))
		{
			if (Cam.IsValid()) Cam->Destroy();
			if (Me) PC->SetViewTarget(Me);
			PC->PlayerCameraManager->CameraStyle = NAME_Default;
		}
		else
		{
			CamOffset = FVector(Num(0), Num(1), Num(2));
			CamLook = A.Num() > 5 ? FVector(Num(3), Num(4), Num(5)) : FVector::ZeroVector;
			if (!Cam.IsValid())
			{
				ACameraActor* New = GetWorld()->SpawnActor<ACameraActor>();
				New->GetCameraComponent()->SetFieldOfView(60.f);
				New->GetCameraComponent()->bConstrainAspectRatio = false;
				Cam = New;
			}
			PC->SetViewTarget(Cam.Get());
			PC->PlayerCameraManager->CameraStyle = TEXT("FreeCam");   // or the body aims where this camera looks
		}
	}
	else if (Cmd == TEXT("giveme") && Me && Me->HasAuthority())
	{
		// Only the player: the bots keep what they carry
		UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *Step.Args, *Step.Args));
		AWeapon* Gun = Class ? GetWorld()->SpawnActor<AWeapon>(Class, Me->GetActorTransform()) : nullptr;
		if (Me->GetCombat() && Gun) Me->GetCombat()->EquipWeapon(Gun);
	}
	// camo <name|none>: on the gun in hand, or on the one the weapons page shows. dummycamo: of everybody else
	else if (Cmd == TEXT("camo") || Cmd == TEXT("dummycamo"))
	{
		const FName Camo = A.Num() == 0 || A[0] == TEXT("none") ? NAME_None : FName(*A[0]);   // hot: in the middle of a fight
		if (Cmd == TEXT("camo")) for (TActorIterator<AGunStage> It(GetWorld()); It; ++It) { It->Paint(Camo); It->Reset(); if (A.Contains(TEXT("hot"))) for (TActorIterator<AWeapon> Gun(GetWorld()); Gun; ++Gun) if (Gun->Paint && Gun->Paint->bShowOff) Gun->Paint->Restart(true); }
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
			if ((*It == Me) == (Cmd == TEXT("camo")) && It->HasAuthority() && It->GetCombat() && It->GetCombat()->GetHudEquippedWeapon()) It->GetCombat()->GetHudEquippedWeapon()->SetCamo(Camo);
	}
	// attach <name> / dummyattach / otherattach (every other player's gun): puts it on the gun in hand. detach <slot number>, attachlist
	else if ((Cmd == TEXT("attach") || Cmd == TEXT("dummyattach") || Cmd == TEXT("otherattach")) && Me && Me->HasAuthority())
	{
		UWeaponAttachment* What = LoadObject<UWeaponAttachment>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Attachments/%s.%s"), *Step.Args, *Step.Args));
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (Cmd == TEXT("attach") ? *It != Me : Cmd == TEXT("dummyattach") ? *It != Dummy.Get() : *It == Me) continue;
			AWeapon* Gun = It->GetEqiuppedWeapon();
			UE_LOG(LogPlaytest, Display, TEXT("[Attach] %s on %s: %s"), *Step.Args, *GetNameSafe(Gun), What == nullptr ? TEXT("NO SUCH THING") : Gun && Gun->Attach(What) ? TEXT("ok") : Gun && Gun->CanAttach(What) ? TEXT("is on") : TEXT("DOES NOT FIT"));
		}
	}
	else if (Cmd == TEXT("dummydetach") && Dummy.IsValid() && Dummy->GetEqiuppedWeapon())
	{
		for (int32 i = 0; i <= (int32)EAttachSlot::Charm; ++i) Dummy->GetEqiuppedWeapon()->Detach((EAttachSlot)i);
	}
	else if (Cmd == TEXT("detach") && Me && Me->GetEqiuppedWeapon())
	{
		if (A.Num() > 0) Me->GetEqiuppedWeapon()->Detach((EAttachSlot)(int32)Num(0));
		else for (int32 i = 0; i <= (int32)EAttachSlot::Charm; ++i) Me->GetEqiuppedWeapon()->Detach((EAttachSlot)i);
	}
	else if (Cmd == TEXT("attachlist"))
	{
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			const AWeapon* Gun = It->GetEqiuppedWeapon();
			if (Gun == nullptr) continue;
			FString On;
			for (const UWeaponAttachment* What : Gun->GetAttachedAll()) On += TEXT(" ") + GetNameSafe(What);
			TArray<UMeshComponent*> Parts;
			Gun->GetAttachmentMeshes(Parts);
			UE_LOG(LogPlaytest, Display, TEXT("[Attach] %s %s has%s | %d parts, laser %d light %d silent %d hold %s sight %s camo %s"), *It->GetName(), *Gun->GetClass()->GetName(), *On, Parts.Num(), Gun->bHasLaser, Gun->bHasLight, Gun->IsSilenced(), *Gun->HoldKind.ToString(), *Gun->FirstPersonSight.ToCompactString(), *Gun->GetCamo().ToString());
		}
	}
	else if (Cmd == TEXT("dummygun") && Dummy.IsValid() && Dummy->HasAuthority())
	{
		UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *Step.Args, *Step.Args));
		AWeapon* Gun = Class ? GetWorld()->SpawnActor<AWeapon>(Class, Dummy->GetActorTransform()) : nullptr;
		if (Dummy->GetCombat() && Gun) Dummy->GetCombat()->EquipWeapon(Gun);
	}
	// dummyfire 1 / 0: holds the trigger or lets it go
	else if (Cmd == TEXT("dummyfire") && Dummy.IsValid() && Dummy->GetCombat()) Dummy->GetCombat()->FireButtonPressed(Num(0) > 0.f);
	else if (Cmd == TEXT("give") && Me && Me->HasAuthority())
	{
		// Every player and bot gets one, so clients can be tested too
		UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *Step.Args, *Step.Args));
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It && Class; ++It)
		{
			AWeapon* Gun = GetWorld()->SpawnActor<AWeapon>(Class, It->GetActorTransform());
			if (It->GetCombat() && Gun) It->GetCombat()->EquipWeapon(Gun);
		}
	}
	else if (Cmd == TEXT("bots") && Me && Me->HasAuthority())
	{
		// bots x y z: everybody else goes there; bots: where they are and what they see
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Me || It->IsElimed()) continue;
			if (A.Num() >= 3) It->TeleportTo(FVector(Num(0), Num(1), Num(2)), It->GetActorRotation());
			const AShooterAIController* AI = Cast<AShooterAIController>(It->GetController());
			FBotTargetMemory Target;
			const bool bKnows = AI && AI->GetBestTarget(Target);
			const UBotBrainComponent* Brain = AI ? AI->FindComponentByClass<UBotBrainComponent>() : nullptr;
			FNavLocation OnNav;
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			const bool bNav = Nav && Nav->ProjectPointToNavigation(It->GetActorLocation(), OnNav, FVector(250.f, 250.f, 400.f));
			FNavLocation Around;
			const bool bReach = bNav && Nav->GetRandomReachablePointInRadius(It->GetActorLocation(), 1500.f, Around);
			UE_LOG(LogPlaytest, Display, TEXT("[PT]   brain=%d combat=%d sprint=%d ready=%d err=%.1f off=%.0f deg nav=%d (%.0f off) reach=%d (%.0f) moving=%d"), Brain ? (int32)Brain->GetBrainState() : -1, (int32)It->GetCombatState(), It->IsSprinting(),
				AI && AI->GetBotAim() && AI->GetBotAim()->IsReadyToFire(), AI && AI->GetBotAim() ? AI->GetBotAim()->GetErrorDegrees() : -1.f,
				AI ? FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(AI->GetControlRotation().Vector(), (Me->GetActorLocation() - It->GetPawnViewLocation()).GetSafeNormal()))) : -1.f,
				bNav, FVector::Dist(OnNav.Location, It->GetActorLocation()), bReach, FVector::Dist(Around.Location, It->GetActorLocation()), AI ? (int32)AI->GetMoveStatus() : -1);
			FHitResult Wall;
			FCollisionQueryParams Params(NAME_None, false, *It);
			Params.AddIgnoredActor(Me);
			GetWorld()->LineTraceSingleByChannel(Wall, It->GetPawnViewLocation(), Me->GetActorLocation(), ECC_Visibility, Params);
			UE_LOG(LogPlaytest, Display, TEXT("[PT] bot %s at %s (%.0f away) knows=%d sees=%d wall=%s/%s ammo=%d crouch=%d | my hp %.0f"), *It->GetName(), *It->GetActorLocation().ToCompactString(), It->GetDistanceTo(Me), bKnows,
				bKnows && Target.bCurrentlyVisible, *GetNameSafe(Wall.GetActor()), *GetNameSafe(Wall.GetComponent()), It->GetEqiuppedWeapon() ? It->GetEqiuppedWeapon()->GetAmmo() : -1, It->bIsCrouched, Me->getHealth());
		}
	}
	else if ((Cmd == TEXT("click") || Cmd == TEXT("hover") || Cmd == TEXT("wheel")) && GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow())
	{
		// The mouse in the picture's own pixels, through the interface like a real one
		FSlateApplication& Slate = FSlateApplication::Get();
		const TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow();
		const FGeometry View = GEngine->GameViewport->GetGameViewportWidget()->GetCachedGeometry();
		const FVector2D At = FVector2D(View.GetAbsolutePosition()) + FVector2D(Num(0), Num(1));
		const TSet<FKey> None, Left = { EKeys::LeftMouseButton };
		Slate.ProcessMouseMoveEvent(FPointerEvent(0, 0, At, At - FVector2D(2.0, 0.0), None, FKey(), 0.f, FModifierKeysState()));
		if (Cmd == TEXT("wheel")) Slate.ProcessMouseWheelOrGestureEvent(FPointerEvent(0, 0, At, At, None, EKeys::MouseWheelAxis, Num(2), FModifierKeysState()), nullptr);
		if (Cmd == TEXT("click"))
		{
			// Somebody may be working in another window: clicks are dropped while the game is not the active one
			if (A.Contains(TEXT("asleep"))) Slate.ProcessApplicationActivationEvent(false);   // as if the game did not know that it is in front
			else if (!Slate.IsActive()) Slate.ProcessApplicationActivationEvent(true);
			FWidgetPath Path;
			const TSharedPtr<SViewport> Behind = GEngine->GameViewport->GetGameViewportWidget();
			if (A.Contains(TEXT("held")) && Behind.IsValid() && Slate.FindPathToWidget(Behind.ToSharedRef(), Path)) Slate.GetCursorUser()->SetCursorCaptor(Behind.ToSharedRef(), Path);   // as if the view had kept the mouse
			Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(), FPointerEvent(0, 0, At, At, Left, EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
			Slate.ProcessMouseButtonUpEvent(FPointerEvent(0, 0, At, At, None, EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
		}
	}
	else if (Cmd == TEXT("uikey"))
	{
		const FKeyEvent Press(FKey(*Step.Args), FModifierKeysState(), 0, false, 0, 0);
		FSlateApplication::Get().ProcessKeyDownEvent(Press);
		FSlateApplication::Get().ProcessKeyUpEvent(Press);
	}
	else if (Cmd == TEXT("uidown") || Cmd == TEXT("uiup"))   // held down until uiup
	{
		const FKeyEvent Press(FKey(*Step.Args), FModifierKeysState(), 0, false, 0, 0);
		if (Cmd == TEXT("uidown")) FSlateApplication::Get().ProcessKeyDownEvent(Press); else FSlateApplication::Get().ProcessKeyUpEvent(Press);
	}
	else if (Cmd == TEXT("setgun"))   // setgun ar leopard Reddot_01 Laser_02: as if it had been changed on the weapons page
	{
		TArray<FString> Parts;
		Step.Args.ParseIntoArrayWS(Parts);
		FThings Things;
		for (int32 i = 2; i < Parts.Num(); ++i) if (UWeaponAttachment* What = GunSetup::Find(Parts[i])) Things.Add(What);
		UGunSetups* Setups = UGunSetups::Get(PC);
		if (Setups && Parts.Num() > 1) { Setups->Put(Parts[0], Things); Setups->PutCamo(Parts[0], FName(*Parts[1])); }
		if (UPlayerGuns* Guns = PC->FindComponentByClass<UPlayerGuns>()) Guns->Tell();
	}
	else if (Cmd == TEXT("con")) PC->ConsoleCommand(Step.Args);
	else if (Cmd == TEXT("type"))
	{
		for (const TCHAR Letter : Step.Args) FSlateApplication::Get().ProcessKeyCharEvent(FCharacterEvent(Letter, FModifierKeysState(), 0, false));
	}
	else if (Cmd == TEXT("die") && Me && !Me->HasAuthority()) Me->ServerSelfRespawn();   // ten seconds into a life at the earliest
	else if (Cmd == TEXT("die") && PC->GetPawn())
	{
		// By the hand of somebody else, if there is anybody
		AController* Killer = nullptr;
		for (FConstControllerIterator It = PC->GetWorld()->GetControllerIterator(); It; ++It) 
		{
			AShooterCharacter* Other = It->Get() != PC ? Cast<AShooterCharacter>(It->Get()->GetPawn()) : nullptr;
			if (Other && (Me == nullptr || Me->GetTeam() == ETeam::ET_NoTeam || Other->GetTeam() != Me->GetTeam())) Killer = It->Get();
		}
		UGameplayStatics::ApplyDamage(PC->GetPawn(), 1000.f, Killer, Killer ? Killer->GetPawn() : nullptr, nullptr);
	}
	else if (Cmd == TEXT("drag") && A.Num() == 4 && GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow())
	{
		// drag x y right down: pressed there, moved, let go
		FSlateApplication& Slate = FSlateApplication::Get();
		const FVector2D From = FVector2D(GEngine->GameViewport->GetGameViewportWidget()->GetCachedGeometry().GetAbsolutePosition()) + FVector2D(Num(0), Num(1)), Way(Num(2) / 12., Num(3) / 12.);
		const TSet<FKey> None, Left = { EKeys::LeftMouseButton };
		Slate.ProcessMouseMoveEvent(FPointerEvent(0, 0, From, From - FVector2D(2., 0.), None, FKey(), 0.f, FModifierKeysState()));
		Slate.ProcessMouseButtonDownEvent(GEngine->GameViewport->GetWindow()->GetNativeWindow(), FPointerEvent(0, 0, From, From, Left, EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
		for (int32 i = 1; i <= 12; ++i) Slate.ProcessMouseMoveEvent(FPointerEvent(0, 0, From + Way * i, From + Way * (i - 1), Left, FKey(), 0.f, FModifierKeysState()));
		Slate.ProcessMouseButtonUpEvent(FPointerEvent(0, 0, From + Way * 12., From + Way * 12., None, EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
	}
	else if (Cmd == TEXT("stick") && A.Num() == 2) Sticks.Add(FKey(*A[0]), Num(1));
	else if (Cmd == TEXT("thumb")) { Thumb = Num(0); Seen.Reset(); }
	else if (Cmd == TEXT("facedummy") && Dummy.IsValid()) PC->SetControlRotation((Dummy->GetActorLocation() + FVector(0.f, 0.f, 25.f) - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
	else if (Cmd == TEXT("rackpick") && Me && Me->HasAuthority() && Me->GetCombat())
	{
		// rackpick BP_AK: takes that gun from its place in the map, which has a new one two seconds later. Again: the new one
		for (TActorIterator<AWeapon> It(GetWorld()); It; ++It)
		{
			if (!It->GetClass()->GetName().StartsWith(Step.Args) || It->GetOwner() || It->GetAttachParentActor() || (RackOf == Step.Args && FVector::Dist(It->GetActorLocation(), RackAt) > 60.f)) continue;
			RackOf = Step.Args; RackAt = It->GetActorLocation();
			if (const FFloatProperty* Delay = FindFProperty<FFloatProperty>(AWeapon::StaticClass(), TEXT("RespawnDelay"))) Delay->SetPropertyValue_InContainer(*It, 2.f);
			UE_LOG(LogPlaytest, Display, TEXT("[RACK] %s of scale %.3f taken at %s"), *It->GetName(), It->GetWeaponMesh()->GetComponentScale().X, *RackAt.ToCompactString());
			Me->GetCombat()->EquipWeapon(*It);
			break;
		}
	}
	else if (Cmd == TEXT("groundpick") && Me && Me->HasAuthority() && Me->GetCombat())
	{
		// groundpick BP_AK: takes such a gun that somebody dropped
		for (TActorIterator<AWeapon> It(GetWorld()); It; ++It)
		{
			if (!It->GetClass()->GetName().StartsWith(Step.Args) || It->GetWeaponState() != EWeaponState::EWS_Dropped) continue;
			UE_LOG(LogPlaytest, Display, TEXT("[GROUND] %s taken"), *It->GetName());
			Me->GetCombat()->EquipWeapon(*It);
			break;
		}
	}
	else if (Cmd == TEXT("dummybehind") && Me && Dummy.IsValid())
	{
		// dummybehind cm: after gowall and dummy, that far behind the wall, and the player aims at its chest through it
		const FVector In = (LastSmash - Me->GetActorLocation()).GetSafeNormal2D();
		Dummy->SetActorEnableCollision(false);
		Dummy->GetCharacterMovement()->DisableMovement();
		Dummy->SetActorLocation(FVector(LastSmash.X, LastSmash.Y, Me->GetActorLocation().Z) + In * Num(0));
		Dummy->SetActorEnableCollision(true);
		PC->SetControlRotation((LastSmash - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
	}
	else if (Cmd == TEXT("waitother")) bWaitOther = true;
	else if (Cmd == TEXT("ammo"))
	{
		// ammo n: so many rounds more for every gun in every player's hands
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) for (AWeapon* Gun : { It->GetEqiuppedWeapon(), It->GetCombat() ? It->GetCombat()->SecondaryWeapon : nullptr }) if (Gun && It->HasAuthority()) It->GetCombat()->PickUpAmmo(Gun->GetWeaponType(), FMath::RoundToInt(Num(0)));
	}
	else if (Cmd == TEXT("seedummy") && Me)
	{
		// A joined player's machine: the bot nearest to them is the one to aim at
		Dummy = nullptr;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (*It != Me && !It->IsPlayerControlled() && !It->IsElimed() && (!Dummy.IsValid() || Me->GetDistanceTo(*It) < Me->GetDistanceTo(Dummy.Get()))) Dummy = *It;
	}
	else if (Cmd == TEXT("dummyhp") && Dummy.IsValid())
	{
		// So many points that a long test of shooting does not kill it
		for (const TCHAR* Name : { TEXT("MaxHealth"), TEXT("Health") }) if (const FFloatProperty* Value = FindFProperty<FFloatProperty>(AShooterCharacter::StaticClass(), Name)) Value->SetPropertyValue_InContainer(Dummy.Get(), Num(0));
	}
#if !UE_BUILD_SHIPPING
	else if (Cmd == TEXT("gunpictures")) { for (TActorIterator<AGunStage> It(GetWorld()); It; ++It) It->TakePictures(FPaths::ProjectSavedDir() / TEXT("GunPictures/side")); }
#endif
	else if (Cmd == TEXT("sizes"))
	{
		// Every gun on this machine: how big it is, and where. Also how far away the server is
		UE_LOG(LogPlaytest, Display, TEXT("[LINK] ping %.0f"), PC->PlayerState ? PC->PlayerState->GetPingInMilliseconds() : -1.f);
		for (TActorIterator<AWeapon> It(GetWorld()); It; ++It)
		{
			UE_LOG(LogPlaytest, Display, TEXT("[SIZE] %s scale %.3f %s rewind %d at %s"), *It->GetClass()->GetName(), It->GetWeaponMesh() ? It->GetWeaponMesh()->GetComponentScale().X : 0.f, It->GetAttachParentActor() ? TEXT("carried") : It->GetOwner() ? TEXT("dropped") : TEXT("lying"), It->UsesServerSideRewind(), *It->GetActorLocation().ToCompactString());
		}
	}
	else if (Cmd == TEXT("lock")) { LockUntil = Clock + Num(0); if (A.Num() > 1) LockBone = FName(*A[1]); }
	else if (Cmd == TEXT("dummylog"))
	{
		if (Dummy.IsValid()) UE_LOG(LogPlaytest, Display, TEXT("[PT] dummy actor %s mesh %s pelvis %s"), *Dummy->GetActorLocation().ToCompactString(), *Dummy->GetMesh()->GetComponentLocation().ToCompactString(), *Dummy->GetMesh()->GetBoneLocation(TEXT("pelvis")).ToCompactString());
		int32 Deaths = 0, Died = 0;
		for (APlayerState* State : GetWorld()->GetGameState()->PlayerArray) if (const AShooterPlayerState* Each = Cast<AShooterPlayerState>(State)) Died += Each->GetDeaths();
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (It->IsElimed()) ++Deaths;
		UE_LOG(LogPlaytest, Display, TEXT("[PT] dummy hp=%.0f elimed=%d team=%d mine=%d | lying dead now: %d, deaths so far: %d"), Dummy.IsValid() ? Dummy->getHealth() : -1.f, Dummy.IsValid() && Dummy->IsElimed(), Dummy.IsValid() ? (int32)Dummy->GetTeam() : -1, Me ? (int32)Me->GetTeam() : -1, Deaths, Died);
	}
	else if (Cmd == TEXT("aimlog")) AimUntil = Clock + Num(0);
	else if (Cmd == TEXT("facelog")) FaceUntil = Clock + Num(0);
	else if (Cmd == TEXT("holdlog") && Me)
	{
		// The arms of the first-person view in the axes of the gun: docs/weapons/make_holds.py builds them into the game
		if (const UFirstPersonRigComponent* Rig = Me->FindComponentByClass<UFirstPersonRigComponent>()) Rig->LogHold();
	}
	else if (Cmd == TEXT("handlog") && Me && Me->GetEqiuppedWeapon() && Me->GetEqiuppedWeapon()->GetWeaponMesh())
	{
		// handlog [slice]: the left hand's joints in the gun's axes (X left, Y barrel, Z up), and the gun's own shape in slices along the barrel
		const USkeletalMeshComponent* Gun = Me->GetEqiuppedWeapon()->GetWeaponMesh();
		FTransform At(Gun->GetComponentQuat(), Gun->GetComponentLocation());
		// In first person: the arms and the gun on screen
		const USkinnedMeshComponent* Hands = Me->GetMesh();
		TInlineComponentArray<USkinnedMeshComponent*> Shown(Me);
		for (const USkinnedMeshComponent* Part : Shown)
		{
			if (!Part->IsVisible() || Part->FirstPersonPrimitiveType != EFirstPersonPrimitiveType::FirstPerson) continue;
			if (Part->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE) Hands = Part;
			else if (Part->GetSkinnedAsset() == Gun->GetSkinnedAsset()) At = FTransform(Part->GetComponentQuat(), Part->GetComponentLocation());
		}
		UE_LOG(LogPlaytest, Display, TEXT("[PT] hands of %s"), *Hands->GetName());
		for (const AActor* Whose : { (const AActor*)Me, (const AActor*)Me->GetEqiuppedWeapon() })
		{
			TInlineComponentArray<UStaticMeshComponent*> Parts(Whose);
			for (const UStaticMeshComponent* Part : Parts) UE_LOG(LogPlaytest, Display, TEXT("[PT] part %s of %s: %s visible %d hidden %d noSee %d at %s"), *Part->GetName(), *Whose->GetName(), *GetNameSafe(Part->GetStaticMesh()), Part->IsVisible(), Part->bHiddenInGame, Part->bOwnerNoSee, *At.InverseTransformPositionNoScale(Part->GetComponentLocation()).ToCompactString());
		}
		const FReferenceSkeleton& Bones = Me->GetMesh()->GetSkeletalMeshAsset()->GetRefSkeleton();
		const int32 Wrist = Bones.FindBoneIndex(TEXT("hand_l")), Trigger = Bones.FindBoneIndex(TEXT("hand_r"));
		for (int32 i = 0; i < Bones.GetNum(); ++i)
		{
			if (i != Wrist && !Bones.BoneIsChildOf(i, Wrist) && i != Trigger && !Bones.BoneIsChildOf(i, Trigger)) continue;
			const FTransform Joint = Hands->GetSocketTransform(Bones.GetBoneName(i)).GetRelativeTransform(At);
			const FQuat Q = Joint.GetRotation();
			const FVector P = Joint.GetLocation();
			UE_LOG(LogPlaytest, Display, TEXT("[PT] hand %s %s %.3f %.3f %.3f %.5f %.5f %.5f %.5f"), *Bones.GetBoneName(i).ToString(), *Bones.GetBoneName(Bones.GetParentIndex(i)).ToString(), P.X, P.Y, P.Z, Q.X, Q.Y, Q.Z, Q.W);
		}
		UE_LOG(LogPlaytest, Display, TEXT("[PT] hand socket %s turn %s"), *At.InverseTransformPositionNoScale(Gun->GetSocketLocation(TEXT("LeftHandSocket"))).ToCompactString(), *(At.GetRotation().Inverse() * Me->GetMesh()->GetBoneQuaternion(TEXT("hand_l"))).Rotator().ToCompactString());
		const FSkeletalMeshRenderData* Data = Gun->GetSkeletalMeshAsset() ? Gun->GetSkeletalMeshAsset()->GetResourceForRendering() : nullptr;
		const double Slice = A.Num() > 0 ? Num(0) : 4.;
		TMap<int32, FBox> Slices;
		if (Data) for (uint32 i = 0; i < Data->LODRenderData[0].GetNumVertices(); ++i)
		{
			const FVector P = FVector(Data->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer.VertexPosition(i)) * Gun->GetComponentScale();
			Slices.FindOrAdd(FMath::FloorToInt32(P.Y / Slice), FBox(ForceInit)) += P;
		}
		Slices.KeySort(TLess<int32>());
		for (const TPair<int32, FBox>& Part : Slices) UE_LOG(LogPlaytest, Display, TEXT("[PT] gun y %.0f: x %.1f..%.1f z %.1f..%.1f"), Part.Key * Slice, Part.Value.Min.X, Part.Value.Max.X, Part.Value.Min.Z, Part.Value.Max.Z);
	}
	else if (Cmd == TEXT("spawn") && Me && A.Num() > 3)
	{
		// spawn /Game/Path/BP dx dy dz: anything, at an offset from the player
		const FString Name = FPaths::GetBaseFilename(A[0]);
		UClass* Class = LoadClass<AActor>(nullptr, *FString::Printf(TEXT("%s.%s_C"), *A[0], *Name));
		const AActor* New = Class ? GetWorld()->SpawnActor<AActor>(Class, Me->GetActorLocation() + FVector(Num(1), Num(2), Num(3)), FRotator::ZeroRotator) : nullptr;
		UE_LOG(LogPlaytest, Display, TEXT("[PT] spawned %s"), *GetNameSafe(New));
	}
	else if (Cmd == TEXT("navgrid") && A.Num() > 1)
	{
		// navgrid step file: walking distance from both team bases to every spot of the map, for choosing objectives
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		FVector Base[2] = { FVector::ZeroVector, FVector::ZeroVector };
		int32 Count[2] = { 0, 0 };
		FString Text;
		for (TActorIterator<ATeamPlayerStart> It(GetWorld()); It; ++It)
		{
			const int32 i = It->Team == ETeam::ET_GreenTeam ? 0 : 1;
			Base[i] += It->GetActorLocation(); ++Count[i];
			Text += FString::Printf(TEXT("start %d %s\n"), i, *It->GetActorLocation().ToCompactString());
		}
		for (int32 i = 0; i < 2; ++i) if (Count[i]) { FNavLocation On; Nav->ProjectPointToNavigation(Base[i] / Count[i], On, FVector(800.f, 800.f, 1500.f)); Base[i] = On.Location; Text += FString::Printf(TEXT("base %d %s\n"), i, *On.Location.ToCompactString()); }
		for (float X = -19000.f; X < 1500.f && Nav; X += Num(0)) for (float Y = -9700.f; Y < 11300.f; Y += Num(0))
		{
			FNavLocation On;
			if (!Nav->ProjectPointToNavigation(FVector(X, Y, 200.f), On, FVector(60.f, 60.f, 1200.f))) continue;
			double D[2] = { -1.0, -1.0 };
			bool bBoth = true;
			for (int32 i = 0; i < 2; ++i) bBoth &= Nav->GetPathLength(Base[i], On.Location, D[i]) == ENavigationQueryResult::Success;
			if (!bBoth) continue;
			FHitResult Sky;
			const bool bRoof = GetWorld()->LineTraceSingleByChannel(Sky, On.Location + FVector(0.f, 0.f, 100.f), On.Location + FVector(0.f, 0.f, 3000.f), ECC_Visibility);
			float Room = 0.f;   // how far one can see around, on average
			for (int32 k = 0; k < 12; ++k)
			{
				FHitResult Wall;
				const FVector Way = FRotator(0.f, k * 30.f, 0.f).Vector();
				Room += GetWorld()->LineTraceSingleByChannel(Wall, On.Location + FVector(0.f, 0.f, 110.f), On.Location + FVector(0.f, 0.f, 110.f) + Way * 2500.f, ECC_Visibility) ? Wall.Distance / 12.f : 2500.f / 12.f;
			}
			Text += FString::Printf(TEXT("p %.0f %.0f %.0f %.0f %.0f %d %.0f\n"), On.Location.X, On.Location.Y, On.Location.Z, D[0], D[1], bRoof, Room);
		}
		FFileHelper::SaveStringToFile(Text, *(FPaths::ProjectSavedDir() / A[1]));
	}
	else if (Cmd == TEXT("bombme") && Me && Me->HasAuthority()) { if (ABomb* Bomb = ABomb::Get(this)) Bomb->GiveTo(Me); }
	// Host: the bomb to the player from another machine
	else if (Cmd == TEXT("bombother") && Me && Me->HasAuthority()) { for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (*It != Me && It->IsPlayerControlled() && !It->IsElimed()) if (ABomb* Bomb = ABomb::Get(this)) Bomb->GiveTo(*It); }
	else if (Cmd == TEXT("smoke") && Me)
	{
		// smoke see : how clearly the camera sees everybody through the smoke, as bots and crosshair count it (1 = clear), to compare with a picture
		// smoke at x y z | smoke man x y z yaw : a cloud, or the dummy, at that place | smoke hide 1/0 : nobody is drawn | smoke eye x y z atx aty atz fov
		const FString What = A.Num() ? A[0] : FString();
		if (What == TEXT("see"))
		{
			const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
			for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) UE_LOG(LogPlaytest, Display, TEXT("[PT] smoke see %s at %s, %.0f cm away: head %.3f middle %.3f"), *It->GetName(), *It->GetActorLocation().ToCompactString(), FVector::Dist(Eye, It->GetActorLocation()), ASmokeCloud::ClearView(GetWorld(), Eye, It->GetActorLocation() + FVector(0.f, 0.f, 60.f)), ASmokeCloud::ClearView(GetWorld(), Eye, It->GetActorLocation()));
			return;
		}
		if (What == TEXT("at")) { ASmokeCloud::Deploy(GetWorld(), FVector(Num(1), Num(2), Num(3)), Me); return; }
		if (What == TEXT("man")) { if (Dummy.IsValid()) Dummy->TeleportTo(FVector(Num(1), Num(2), Num(3)), FRotator(0.f, Num(4), 0.f), false, true); return; }
		if (What == TEXT("round"))
		{
			// smoke round x y z : how far the cloud around x y z reaches to sixteen sides, to compare two machines
			FString Reach;
			for (int32 i = 0; i < 16; ++i)
			{
				const FVector Side = FRotator(0.f, i * 22.5f, 0.f).Vector(), Middle(Num(1), Num(2), Num(3));
				float Far = 600.f;   // in two goes: each look costs time
				for (const float Go : { 25.f, 2.f })
				{
					while (Far > 0.f && ASmokeCloud::ClearView(GetWorld(), Middle + Side * 900.f, Middle + Side * Far) > 0.5f) Far -= Go;
					if (Go > 2.f && Far > 0.f) Far += Go;
				}
				Reach += FString::Printf(TEXT(" %.0f"), Far);
			}
			UE_LOG(LogPlaytest, Display, TEXT("[PT] smoke round:%s"), *Reach);
			return;
		}
		if (What == TEXT("spot") && Dummy.IsValid())
		{
			// smoke spot n depth ax ay x y z : the dummy stands depth cm inside the cloud around x y z (chest height), counted from the side ax ay; smoke spot n : there again later
			static TMap<int32, FVector> Spots;
			const int32 N = (int32)Num(1);
			if (A.Num() > 7)
			{
				const FVector Side = FVector(Num(3), Num(4), 0.f).GetSafeNormal(), Middle(Num(5), Num(6), Num(7));
				float Far = 800.f;
				while (Far > 0.f && ASmokeCloud::ClearView(GetWorld(), Middle + Side * 1500.f, Middle + Side * Far) > 0.5f) Far -= 2.f;
				const FVector Stand = Middle + Side * (Far - Num(2));
				Spots.Add(N, FVector(Stand.X, Stand.Y, Dummy->GetActorLocation().Z));
				UE_LOG(LogPlaytest, Display, TEXT("[PT] smoke spot %d: the smoke begins %.0f cm from the middle"), N, Far);
			}
			if (Spots.Contains(N)) Dummy->TeleportTo(Spots[N], FRotator::ZeroRotator, false, true);
			return;
		}
		if (What == TEXT("hide"))
		{
			for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) It->SetActorHiddenInGame(Num(1) > 0.f);
			for (TActorIterator<AWeapon> It(GetWorld()); It; ++It) if (It->GetOwner()) It->SetActorHiddenInGame(Num(1) > 0.f);
			return;
		}
		if (What == TEXT("eye"))
		{
			const FVector Eye(Num(1), Num(2), Num(3));
			ACameraActor* New = GetWorld()->SpawnActor<ACameraActor>(Eye, (FVector(Num(4), Num(5), Num(6)) - Eye).Rotation());
			New->GetCameraComponent()->SetFieldOfView(A.Num() > 7 ? Num(7) : 80.f);
			New->GetCameraComponent()->bConstrainAspectRatio = false;
			PC->SetViewTarget(New);
			PC->PlayerCameraManager->CameraStyle = TEXT("FreeCam");
			return;
		}
		// smoke ahead right up : a cloud there, from the player
		const FRotator Yaw(0.f, Me->GetActorRotation().Yaw, 0.f);
		ASmokeCloud::Deploy(GetWorld(), Me->GetActorLocation() + Yaw.RotateVector(FVector(Num(0), Num(1), Num(2))), Me);
	}
	else if (Cmd == TEXT("hittest"))
	{
		// hittest shots : shots from random places people can stand. What stops them, and is it something one can see?
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		TMap<FString, int32> Unseen, Crude;
		int32 Hits = 0, Hidden = 0, OldHidden = 0, Differ = 0, Sweeps = 0;
		for (int32 i = 0; i < (int32)Num(0) && Nav; ++i)
		{
			FNavLocation On;
			if (!Nav->GetRandomPoint(On)) break;
			const FVector Eye = On.Location + FVector(0.f, 0.f, 150.f), End = Eye + FRotator(FMath::FRandRange(-12.f, 18.f), FMath::FRandRange(0.f, 360.f), 0.f).Vector() * 9000.f;
			FHitResult New, Old, Swept;
			const bool bNew = GetWorld()->LineTraceSingleByChannel(New, Eye, End, ECC_Visibility, FCollisionQueryParams(NAME_None, true));
			const bool bOld = GetWorld()->LineTraceSingleByChannel(Old, Eye, End, ECC_Visibility, FCollisionQueryParams(NAME_None, false));
			FCollisionResponseParams Like(ECR_Ignore);
			Like.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
			const bool bSwept = GetWorld()->SweepSingleByChannel(Swept, Eye, End, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeBox(FVector(1.25f)), FCollisionQueryParams(NAME_None, true), Like);
			auto IsHidden = [](const FHitResult& H) { return H.GetComponent() && !H.GetComponent()->IsVisible(); };
			Hits += bNew;
			if (bNew && IsHidden(New)) { ++Hidden; ++Unseen.FindOrAdd(GetNameSafe(H_Mesh(New))); }
			if (bOld && IsHidden(Old)) ++OldHidden;
			if (bNew != bOld || FMath::Abs(New.Distance - Old.Distance) > 15.f) ++Differ;
			if (bNew != bSwept || FMath::Abs(New.Distance - Swept.Distance) > 15.f) ++Sweeps;
			const UStaticMesh* Mesh = bNew ? H_Mesh(New) : nullptr;
			if (Mesh && Mesh->GetBodySetup() && Mesh->GetBodySetup()->CollisionTraceFlag == CTF_UseSimpleAsComplex) ++Crude.FindOrAdd(Mesh->GetName());
		}
		FString Names;
		for (const TPair<FString, int32>& Each : Unseen) Names += FString::Printf(TEXT(" unseen:%s x%d"), *Each.Key, Each.Value);
		for (const TPair<FString, int32>& Each : Crude) Names += FString::Printf(TEXT(" crude:%s x%d"), *Each.Key, Each.Value);
		UE_LOG(LogPlaytest, Display, TEXT("[PT] hittest: %d hits, %d on something unseen (old way %d), old way differs %d, bullet sweep differs from trace %d%s"), Hits, Hidden, OldHidden, Differ, Sweeps, *Names);
	}
	else if (Cmd == TEXT("depthtest"))
	{
		// depthtest views : what the picture shows against where a bullet stops, point by point, from random places people can stand
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		constexpr int32 W = 192, H = 108;
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(this);
		Target->RenderTargetFormat = RTF_RGBA32f;
		Target->InitAutoFormat(W, H);
		ASceneCapture2D* Eye = GetWorld()->SpawnActor<ASceneCapture2D>();
		USceneCaptureComponent2D* Lens = Eye->GetCaptureComponent2D();
		Lens->bCaptureEveryFrame = false; Lens->bCaptureOnMovement = false;
		Lens->TextureTarget = Target;
		Lens->CaptureSource = SCS_SceneDepth;
		Lens->FOVAngle = 90.f;
		for (TActorIterator<APawn> It(GetWorld()); It; ++It) { TArray<AActor*> On; It->GetAttachedActors(On); On.Add(*It); for (AActor* Each : On) Lens->HideActorComponents(Each); }
		TMap<FString, int32> Early, Late;
		int32 Points = 0, Good = 0, Soon = 0, Far = 0;
		for (int32 v = 0; v < (int32)Num(0) && Nav; ++v)
		{
			FNavLocation On;
			if (!Nav->GetRandomPoint(On)) break;
			const FVector At = On.Location + FVector(0.f, 0.f, 150.f);
			const FRotator Look(FMath::FRandRange(-8.f, 14.f), FMath::FRandRange(0.f, 360.f), 0.f);
			Eye->SetActorLocationAndRotation(At, Look);
			Lens->CaptureScene();
			TArray<FLinearColor> Depth;
			Target->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Depth);
			if (Depth.Num() < W * H) continue;
			const FRotationMatrix Axes(Look);
			for (int32 Y = 2; Y < H - 2; Y += 2) for (int32 X = 2; X < W - 2; X += 2)
			{
				const FVector Way = (Axes.GetUnitAxis(EAxis::X) + Axes.GetUnitAxis(EAxis::Y) * ((X + 0.5f) / W * 2.f - 1.f) - Axes.GetUnitAxis(EAxis::Z) * (((Y + 0.5f) / H * 2.f - 1.f) * H / W)).GetSafeNormal();
				const float Scale = 1.f / FVector::DotProduct(Way, Axes.GetUnitAxis(EAxis::X));
				// Between its neighbours: a point right on an edge says nothing
				float Low = MAX_flt, High = 0.f;
				for (int32 K = -1; K <= 1; ++K) for (int32 J = -1; J <= 1; ++J) { const float D = Depth[(Y + K) * W + X + J].R * Scale; Low = FMath::Min(Low, D); High = FMath::Max(High, D); }
				if (Low > 6000.f) High = MAX_flt;
				FHitResult Hit;
				FCollisionQueryParams Params(NAME_None, true);
				for (TActorIterator<APawn> It(GetWorld()); It; ++It) { TArray<AActor*> Own; It->GetAttachedActors(Own); Params.AddIgnoredActor(*It); Params.AddIgnoredActors(Own); }
				FCollisionResponseParams Like(ECR_Ignore);
				Like.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
				const bool bHit = GetWorld()->SweepSingleByChannel(Hit, At, At + Way * 6000.f, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeBox(FVector(1.25f)), Params, Like);
				const float Stop = bHit ? Hit.Distance : MAX_flt;
				++Points;
				if (Stop < Low - 12.f) { ++Soon; ++Early.FindOrAdd(GetNameSafe(H_Mesh(Hit)) + TEXT("/") + (Hit.GetActor() ? Hit.GetActor()->GetName() : FString())); }
				else if (Stop > High + 12.f && High < 5900.f)
				{
					++Far;
					// Whose surface is it that lets the bullet through?
					FString Who = TEXT("?");
					const FVector Spot = At + Way * (Low + High) * 0.5f;
					float Least = 60.f * 60.f * 60.f * 1000.f;
					for (TActorIterator<AActor> It(GetWorld()); It; ++It)
					{
						TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
						for (const UStaticMeshComponent* Part : Parts)
						{
							const FBox Box = Part->Bounds.GetBox().ExpandBy(4.f);
							if (Part->GetStaticMesh() && Part->IsVisible() && Box.IsInside(Spot) && Box.GetVolume() < Least) { Least = Box.GetVolume(); Who = Part->GetStaticMesh()->GetName() + (Part->IsQueryCollisionEnabled() ? TEXT("(on)") : TEXT("(off)")); }
						}
					}
					++Late.FindOrAdd(Who);
				}
				else ++Good;
			}
		}
		UE_LOG(LogPlaytest, Display, TEXT("[PT] depthtest: %d points, %d right, %d stopped too early, %d went through"), Points, Good, Soon, Far);
		for (TMap<FString, int32>* List : { &Early, &Late })
		{
			List->ValueSort([](int32 A1, int32 B1) { return A1 > B1; });
			int32 n = 0;
			for (const TPair<FString, int32>& Each : *List) if (++n <= 30) UE_LOG(LogPlaytest, Display, TEXT("[PT] depthtest %s %d %s"), List == &Early ? TEXT("early") : TEXT("through"), Each.Value, *Each.Key);
		}
		Eye->Destroy();
	}
	else if (Cmd == TEXT("botbomb") && Me)
	{
		// A calm bot plants in front of the player: botbomb ahead right yaw [on/off 1/0]
		AShooterCharacter* Bot = nullptr;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (!It->IsPlayerControlled() && !It->IsElimed() && It->GetTeam() == AShooterGameState::Attackers && (Bot == nullptr || It->GetUniqueID() < Bot->GetUniqueID())) Bot = *It;
		if (ABomb* Bomb = ABomb::Get(this); Bot && Bomb)
		{
			if (A.Num() > 3 && Num(3) == 0.f) { Bot->SetUsingBomb(false); return; }
			if (Bomb->GetCarrier() != Bot) Bomb->GiveTo(Bot);
			const FRotator Yaw(0.f, Num(2), 0.f);
			Bot->TeleportTo(Me->GetActorLocation() + Me->GetActorForwardVector() * Num(0) + Me->GetActorRightVector() * Num(1), Yaw);
			if (Bot->GetController()) Bot->GetController()->SetControlRotation(Yaw);
			Bot->SetUsingBomb(true);
		}
	}
	else if (Cmd == TEXT("dronetest") && Me) ASpawnDrone::Send(Me);
	else if (Cmd == TEXT("tpother"))
	{
		// Host: puts the players from other machines somewhere
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (*It != Me && It->IsPlayerControlled()) It->TeleportTo(FVector(Num(0), Num(1), Num(2)), It->GetActorRotation());
	}
	else if (Cmd == TEXT("tobomb") && Me) { if (const ABomb* Bomb = ABomb::Get(this)) Me->TeleportTo(Bomb->GetActorLocation() + FVector(Num(0), Num(1), 95.f), Me->GetActorRotation()); }
	else if (Cmd == TEXT("botladders"))
	{
		// One calm bot for every ladder: botladders 0 = from the bottom to the top, 1 = the other way
		TArray<AShooterAIController*> Bots;
		for (TActorIterator<AShooterAIController> It(GetWorld()); It; ++It) if (It->GetPawn()) Bots.Add(*It);
		int32 i = 0;
		for (TActorIterator<AShooterNavLinkProxy> It(GetWorld()); It; ++It)
		{
			FVector From0, To0;
			ENavLinkDirection::Type Way;
			It->GetSmartLinkComp()->GetLinkData(From0, To0, Way);
			From0 = It->GetActorTransform().TransformPosition(From0);
			To0 = It->GetActorTransform().TransformPosition(To0);
			if ((From0.Z > To0.Z) != (Num(0) != 0.f)) Swap(From0, To0);
			if (!Bots.IsValidIndex(i)) break;
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			FNavLocation OnA, OnB, From;
			const bool bA = Nav->ProjectPointToNavigation(From0, OnA, FVector(60.f, 60.f, 120.f)), bB = Nav->ProjectPointToNavigation(To0, OnB, FVector(60.f, 60.f, 120.f));
			Nav->GetRandomReachablePointInRadius(From0, 350.f, From);
			Bots[i]->GetPawn()->TeleportTo((From.HasNodeRef() ? From.Location : From0) + FVector(0.f, 0.f, 95.f), FRotator::ZeroRotator);
			const int32 Result = (int32)Bots[i]->MoveToLocation(To0, 60.f, true, true, true, true);
			UE_LOG(LogPlaytest, Log, TEXT("[PT] ladder %s bot %d from %s to %s onnav %d %d move %d"), *It->GetName(), i, *From0.ToCompactString(), *To0.ToCompactString(), bA, bB, Result);
			++i;
		}
	}
	else if (Cmd == TEXT("ladderfloors"))
	{
		// Walkable floor beyond every ladder's top, along the way the ladder faces
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		for (TActorIterator<AShooterNavLinkProxy> It(GetWorld()); It; ++It)
		{
			FVector P, Q;
			ENavLinkDirection::Type Way;
			It->GetSmartLinkComp()->GetLinkData(P, Q, Way);
			P = It->GetActorTransform().TransformPosition(P);
			Q = It->GetActorTransform().TransformPosition(Q);
			if (P.Z > Q.Z) Swap(P, Q);
			const FVector Ahead = (Q - P).GetSafeNormal2D(), Beside(-Ahead.Y, Ahead.X, 0.f);
			FString Line;
			for (int32 k = -60; k <= 420; k += 40) for (const float Off : { 0.f, -150.f, 150.f, -300.f, 300.f })
			{
				FNavLocation On;
				if (Nav->ProjectPointToNavigation(Q + Ahead * k + Beside * Off, On, FVector(15.f, 15.f, 260.f)) && On.Location.Z > P.Z + 150.f) Line += FString::Printf(TEXT("[%d,%.0f z%.0f] "), k, Off, On.Location.Z);
			}
			UE_LOG(LogPlaytest, Log, TEXT("[PT] top of %s %s: %s"), *It->GetName(), *Q.ToCompactString(), *Line);
		}
	}
	else if (Cmd == TEXT("botswhere"))
	{
		for (TActorIterator<AShooterAIController> It(GetWorld()); It; ++It) if (It->GetPawn()) UE_LOG(LogPlaytest, Log, TEXT("[PT] %s at %s"), *It->GetName(), *It->GetPawn()->GetActorLocation().ToCompactString());
	}
	else if (Cmd == TEXT("calm") || Cmd == TEXT("squad"))
	{
		if (Cmd == TEXT("squad")) { SetSquad(A); return; }
		// calm 1: the bots do nothing at all
		for (TActorIterator<AShooterAIController> It(GetWorld()); It; ++It)
		{
			It->StopMovement();
			for (UActorComponent* Part : It->GetComponents()) if (Part) Part->SetComponentTickEnabled(Num(0) == 0.f);
		}
	}
	else if (Cmd == TEXT("where"))
	{
		if (const AShooterGameState* Match = GetWorld()->GetGameState<AShooterGameState>())
		{
			const AShooterPlayerState* Mine = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
			const int32 Side = Mine ? (int32)Mine->GetTeam() : -1;
			UE_LOG(LogPlaytest, Display, TEXT("[PT] score green %.0f grey %.0f, my team=%d ours %.0f theirs %.0f, round %d phase %d"), Match->GreenTeamScore, Match->GreyTeamScore, Side,
				Side == 0 ? Match->GreenTeamScore : Match->GreyTeamScore, Side == 0 ? Match->GreyTeamScore : Match->GreenTeamScore, Match->Search.Round, (int32)Match->Search.Phase);
		}
		const ABomb* Bomb = ABomb::Get(this);
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			const AShooterAIController* AI = Cast<AShooterAIController>(It->GetController());
			const UBotBrainComponent* Brain = AI ? AI->FindComponentByClass<UBotBrainComponent>() : nullptr;
			UE_LOG(LogPlaytest, Display, TEXT("[PT] where %s team=%d %s out=%d brain=%d vel=%.0f bomb=%.0f using=%d gun=%s body=%s"), It->GetPlayerState() ? *It->GetPlayerState()->GetPlayerName() : TEXT("?"), (int32)It->GetTeam(), *It->GetActorLocation().ToCompactString(), It->IsElimed(),
				Brain ? (int32)Brain->GetBrainState() : -1, It->GetVelocity().Size2D(), Bomb ? It->GetDistanceTo(Bomb) : -1.f, It->IsUsingBomb(), *GetNameSafe(It->GetEqiuppedWeapon()), *GetNameSafe(It->GetMesh()->GetSkeletalMeshAsset()));
		}
	}
	else if (Cmd == TEXT("find") && A.Num() > 0)
	{
		// find text: every actor whose class name has it, with its place
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->GetClass()->GetName().Contains(A[0])) UE_LOG(LogPlaytest, Display, TEXT("[PT] found %s at %s"), *It->GetName(), *It->GetActorLocation().ToCompactString());
		}
	}
	else if (Cmd == TEXT("stand") && Me && A.Num() > 3)
	{
		// stand mesh material|- dx dy [headwear]: a soldier in the idle pose, facing the player
		FVector At = Me->GetActorLocation() + FVector(Num(2), Num(3), 0.f);
		FHitResult Ground;
		if (GetWorld()->LineTraceSingleByChannel(Ground, At + FVector(0.f, 0.f, 400.f), At - FVector(0.f, 0.f, 800.f), ECC_Visibility)) At.Z = Ground.ImpactPoint.Z;
		if (ASkeletalMeshActor* Figure = GetWorld()->SpawnActor<ASkeletalMeshActor>(FVector(At.X, At.Y, Me->GetActorLocation().Z - 79.f), FRotator(0.f, -90.f, 0.f)))
		{
			USkeletalMeshComponent* Body = Figure->GetSkeletalMeshComponent();
			Body->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr, *A[0]));
			UMaterialInterface* Look = A[1] != TEXT("-") ? LoadObject<UMaterialInterface>(nullptr, *A[1]) : nullptr;
			if (Look) Body->SetMaterial(0, Look);
			if (A.Num() > 4)
			{
				UStaticMeshComponent* Hat = NewObject<UStaticMeshComponent>(Figure);
				Hat->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *A[4]));
				Hat->SetupAttachment(Body, TEXT("headSocket"));
				Hat->RegisterComponent();
				if (Look) Hat->SetMaterial(0, Look);
			}
			Body->PlayAnimation(LoadObject<UAnimSequence>(nullptr, TEXT("/Game/BluePrints/Characters/Animation/LyraSet/Aim_Idle.Aim_Idle")), true);
		}
	}
	else if (Cmd == TEXT("dummy") && Me)
	{
		// dummy x y walk: one bot stands that far from the player (walk 1/-1: walks along Y) without doing anything, the others go away
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Me || It->IsPlayerControlled() || It->IsElimed() || (Dummy.IsValid() && !Dummy->IsElimed() && *It != Dummy.Get())) continue;
			if (Me->GetTeam() != ETeam::ET_NoTeam && (It->GetTeam() == Me->GetTeam()) != (A.Num() > 4)) continue;   // an enemy; a fifth word: a teammate
			Dummy = *It;
			if (AController* Mind = It->GetController())
			{
				Mind->SetActorTickEnabled(false);
				Mind->StopMovement();
				for (UActorComponent* Part : Mind->GetComponents()) if (Part) Part->SetComponentTickEnabled(false);
			}
			FVector At = Me->GetActorLocation() + FVector(Num(0), Num(1), 0.f);
			FHitResult Ground;
			FCollisionQueryParams Params(NAME_None, false, Me);
			Params.AddIgnoredActor(*It);
			if (GetWorld()->LineTraceSingleByChannel(Ground, At + FVector(0.f, 0.f, 400.f), At - FVector(0.f, 0.f, 800.f), ECC_Visibility, Params)) At.Z = Ground.ImpactPoint.Z + 95.f;
			const bool bThere = It->TeleportTo(At, FRotator(0.f, A.Num() > 3 ? Num(3) : 90.f, 0.f));
			UE_LOG(LogPlaytest, Display, TEXT("[PT] dummy %s at %s there=%d"), *It->GetName(), *It->GetActorLocation().ToCompactString(), bThere);
			DummyWalk = Num(2);
			break;
		}
	}
	else if (Cmd == TEXT("rec") && A.Num() > 1)
	{
		// rec name pictures [ui]: every frame from here on, into Saved/Trailer/name
		if (FParse::Param(FCommandLine::Get(), TEXT("FastFrames"))) FastFrames::Begin();   // written as jpg by other threads: films several times as fast
		RecName = A[0]; RecFrame = 0; RecLeft = FMath::RoundToInt(Num(1)); bRecUI = A.Num() > 2;
		if (const UDemoNetDriver* Demo = GetWorld()->GetDemoNetDriver()) UE_LOG(LogPlaytest, Display, TEXT("[PT] rec %s starts at replay %.3f"), *RecName, Demo->GetDemoCurrentTime());
	}
	else if (Cmd == TEXT("hidetags")) bHideTags = UMatchHudWidget::bNoMarks = true;
	else if (Cmd == TEXT("marks")) UMatchHudWidget::bNoMarks = Num(0) == 0.f;   // marks 0|1: off and on again, for two pictures of the same moment
	else if (Cmd == TEXT("put") && Me && A.Num() > 3)   // put mate|foe n ahead aside [crouch | turn]: the nth of them stands there as the player looks (turn: 150 = nearly face to face), and does nothing
	{
		int32 Nth = (int32)Num(1);
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Me || It->IsElimed() || (Me->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Me->GetTeam()) != (A[0] == TEXT("mate")) || Nth-- > 0) continue;
			if (AController* Mind = It->GetController(); Mind && !Mind->IsPlayerController())
			{
				Mind->SetActorTickEnabled(false);
				Mind->StopMovement();
				for (UActorComponent* Part : Mind->GetComponents()) if (Part) Part->SetComponentTickEnabled(false);
			}
			const FRotator Way(0.f, PC->GetControlRotation().Yaw, 0.f);
			FVector At = Me->GetActorLocation() + Way.RotateVector(FVector(Num(2), Num(3), 0.f));
			FHitResult Ground;
			FCollisionQueryParams Params(NAME_None, false, Me);
			Params.AddIgnoredActor(*It);
			if (GetWorld()->LineTraceSingleByChannel(Ground, At + FVector(0.f, 0.f, 130.f), At - FVector(0.f, 0.f, 900.f), ECC_Visibility, Params)) At.Z = Ground.ImpactPoint.Z + 95.f;
			const float Turn = A.Num() > 4 && A[4].IsNumeric() ? Num(4) : 150.f;
			if (AController* Mind = It->GetController()) Mind->SetControlRotation(FRotator(0.f, Way.Yaw + Turn, 0.f));   // or the rifle points where they aimed before, through their own chest
			const bool bThere = It->TeleportTo(At, FRotator(0.f, Way.Yaw + Turn, 0.f));
			if (A.Num() > 4 && !A[4].IsNumeric()) It->Crouch();
			UE_LOG(LogPlaytest, Display, TEXT("[PT] put %s at %s there=%d"), *Step.Args, *It->GetActorLocation().ToCompactString(), bThere);
			break;
		}
	}
	else if (Cmd == TEXT("sameteam") && Me && Me->HasAuthority())   // host: the joined players are on its side
	{
		for (TActorIterator<AShooterPlayerState> It(GetWorld()); It; ++It) if (!It->IsABot() && It->GetTeam() != Me->GetTeam()) It->SetTeam(Me->GetTeam());
	}
	else if (Cmd == TEXT("matefalls") && Me && Me->HasAuthority())   // the nearest mate dies by the hand of an enemy
	{
		AShooterCharacter* Mate = nullptr;
		AShooterCharacter* Foe = nullptr;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Me || It->IsElimed()) continue;
			if (It->GetTeam() != Me->GetTeam()) Foe = *It;
			else if (Mate == nullptr || Me->GetDistanceTo(*It) < Me->GetDistanceTo(Mate)) Mate = *It;
		}
		if (Mate && Foe) UGameplayStatics::ApplyDamage(Mate, 999.f, Foe->GetController(), Foe, nullptr);
	}
	else if (Cmd == TEXT("facefoe") && Me)   // looks at the nearest enemy
	{
		const AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>();
		const AShooterCharacter* Foe = nullptr;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Me || It->IsElimed() || (Mine && Mine->IsMateOf(It->GetPlayerState<AShooterPlayerState>()))) continue;
			if (Foe == nullptr || Me->GetDistanceTo(*It) < Me->GetDistanceTo(Foe)) Foe = *It;
		}
		if (Foe) PC->SetControlRotation((Foe->GetActorLocation() + FVector(0.f, 0.f, 20.f) - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
	}
	else if (Cmd == TEXT("protect"))   // seconds of spawn protection left, and whether the dive still runs
	{
		const AShooterPlayerController* Mine = Cast<AShooterPlayerController>(PC);
		UE_LOG(LogPlaytest, Display, TEXT("[PT] protected %.2f dive=%d own view=%d"), Me ? Me->GetSpawnProtectionLeft() : -1.f, Mine && IsValid(Mine->Intro), PC->GetViewTarget() == Me);
	}
	else if (Cmd == TEXT("pings"))   // what is marked on this machine now
	{
		if (const AShooterPlayerController* Mine = Cast<AShooterPlayerController>(PC))
		{
			UE_LOG(LogPlaytest, Display, TEXT("[PT] pings %s: %d"), *Step.Args, Mine->Pings.Num());
			for (const FTeamPing& Each : Mine->Pings) UE_LOG(LogPlaytest, Display, TEXT("[PT]   ping kind %d '%s' own %d age %.2f at %s"), (int32)Each.Kind, *Each.Word, Each.By.Get() == PC->PlayerState.Get(), Each.Age(GetWorld()->GetTimeSeconds()), *Each.At.ToCompactString());
		}
	}
	else if (Cmd == TEXT("realmates"))   // realmates n [name ...]: that many bots of the own team pass for real players, for the looks of marks and map
	{
		int32 Left = A.Num() ? (int32)Num(0) : 1;
		const AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>();
		for (TActorIterator<AShooterPlayerState> It(GetWorld()); It && Left > 0; ++It) if (Mine && Mine->IsMateOf(*It) && It->IsABot()) { It->SetIsABot(false); if (A.Num() > Left) It->SetPlayerName(A[Left]); --Left; }
	}
	else if (Cmd == TEXT("bodies")) bWatchBodies = true;   // measures every ragdoll
	else if (Cmd == TEXT("listen")) { TwoSpeakers(GetWorld()); UAudioMixerBlueprintLibrary::StartRecordingOutput(this, 60.f); }   // start with -DeterministicAudio: rendered, never heard
	else if (Cmd == TEXT("heard")) UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile, Step.Args, FPaths::ProjectSavedDir() / TEXT("Playtest"));
	else if (Cmd == TEXT("ears"))
	{
		// Where the sound is heard from, and how loud each sound is there
		if (FAudioDeviceHandle Device = GetWorld()->GetAudioDevice())
		{
			FAudioThreadSuspendContext Hold;
			FTransform Ear;
			const bool bHas = Device->GetListenerTransform(0, Ear);
			UE_LOG(LogPlaytest, Display, TEXT("[PT] ears %s has %d camera %s"), *Ear.GetLocation().ToCompactString(), bHas, *PC->PlayerCameraManager->GetCameraLocation().ToCompactString());
			for (const FActiveSound* Sound : Device->GetActiveSounds())
			{
				float Loudest = 0.f;
				for (const TPair<UPTRINT, FWaveInstance*>& Wave : Sound->GetWaveInstances()) Loudest = FMath::Max(Loudest, Wave.Value->GetVolumeWithDistanceAndOcclusionAttenuation());
				UE_LOG(LogPlaytest, Display, TEXT("[PT] ears %s volume %.3f waves %d away %.0f occluded %d"), *GetNameSafe(Sound->GetSound()), Loudest, Sound->GetWaveInstances().Num(), FVector::Dist(Ear.GetLocation(), Sound->Transform.GetLocation()), Sound->bIsOccluded ? 1 : 0);
			}
		}
	}
	else if (Cmd == TEXT("unlock"))
	{
		// unlock <gun> <attachment, or a camo's name> [camo]: the note, as if it had just been earned
		if (ULevelSubsystem* Levels = UGameInstance::GetSubsystem<ULevelSubsystem>(GetWorld()->GetGameInstance()); Levels && A.Num() > 1) {
			if (A[0] == TEXT("task")) { FDayTask Task; Task.Name = TEXT("Get 10 headshots"); Task.Coins = 20; Levels->ShowTask(Task); return; }   // unlock task done: a task of the day
			const UWeaponAttachment* Thing = A.Num() > 2 ? nullptr : LoadObject<UWeaponAttachment>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Attachments/DA_%s.DA_%s"), *A[1], *A[1]));
			Levels->ShowUnlock(A[0], { A[1], Thing ? Thing->Label : A[1], A.Num() > 2 });
		}
	}
	else if (Cmd == TEXT("kill"))
	{
		// kill n [head|blast] [gun] [other]: with the gun in hand, by the hand of one who joined. The nearest n enemies fall by the player's hand (blast: as if something had blown up where the player stands)
		APlayerController* Hand = PC;
		if (A.Contains(TEXT("other"))) for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It) if (It->Get() && It->Get() != PC) Hand = It->Get();
		AShooterCharacter* Self = Cast<AShooterCharacter>(Hand->GetPawn());
		AActor* Causer = Self && A.Contains(TEXT("gun")) && Self->GetCombat() && Self->GetCombat()->GetHudEquippedWeapon() ? static_cast<AActor*>(Self->GetCombat()->GetHudEquippedWeapon()) : Self;
		const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
		if (GS && GS->IsSearch() && GS->Search.Phase != ESearchPhase::Live) return;
		TArray<AShooterCharacter*> Near;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (Self && *It != Self && !It->IsElimed() && (Self->GetTeam() == ETeam::ET_NoTeam || It->GetTeam() != Self->GetTeam())) Near.Add(*It);
		Near.Sort([Self](const AShooterCharacter& L, const AShooterCharacter& R) { return Self->GetSquaredDistanceTo(&L) < Self->GetSquaredDistanceTo(&R); });
		if (Dummy.IsValid() && Near.Remove(Dummy.Get())) Near.Insert(Dummy.Get(), 0);   // the one put there for it comes first
		for (int32 i = 0; i < FMath::Min(Near.Num(), FMath::Max(1, FMath::RoundToInt(Num(0)))); ++i) UGameplayStatics::ApplyDamage(Near[i], 999.f, A.Contains(TEXT("blast")) ? nullptr : Hand, Causer, A.Contains(TEXT("head")) ? UHeadshotDamage::StaticClass() : UDamageType::StaticClass());
	}
	else if (Cmd == TEXT("mark") && Me) Me->NotifyHit(Step.Args == TEXT("head"), nullptr);   // mark [head]: as if a shot had hit somebody
	else if (Cmd == TEXT("assist") && Me && Me->HasAuthority())
	{
		// assist damage kill [other|bot|mate]: the player (or one who joined, a bot, a bot of the enemy's own side) hurts an enemy that much; kill 1: then somebody else finishes it. The dummy, if there is one
		AController* Helper = PC;
		const AShooterPlayerState* By = nullptr;
		const FString Who = A.Num() > 2 ? A[2] : FString();
		if (Who == TEXT("other")) for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It) if (It->Get() && It->Get() != PC) Helper = It->Get();
		By = Helper->GetPlayerState<AShooterPlayerState>();
		AShooterCharacter* Target = Dummy.IsValid() && !Dummy->IsElimed() ? Dummy.Get() : nullptr;
		AController* Finisher = nullptr;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It && Target == nullptr; ++It) if (!It->IsElimed() && It->GetController() && !It->IsPlayerControlled() && By && !By->IsMateOf(It->GetPlayerState<AShooterPlayerState>())) Target = *It;
		const AShooterPlayerState* Hurt = Target ? Target->GetPlayerState<AShooterPlayerState>() : nullptr;
		if (Hurt && (Who == TEXT("bot") || Who == TEXT("mate"))) for (TActorIterator<AShooterCharacter> It(GetWorld()); It && Helper == PC; ++It)
		{
			if (*It != Target && !It->IsElimed() && It->GetController() && !It->IsPlayerControlled() && Hurt->IsMateOf(It->GetPlayerState<AShooterPlayerState>()) == (Who == TEXT("mate"))) Helper = It->GetController();
		}
		By = Helper->GetPlayerState<AShooterPlayerState>();
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (*It != Target && !It->IsElimed() && It->GetController() && It->GetController() != Helper && !(Hurt && Hurt->IsMateOf(It->GetPlayerState<AShooterPlayerState>()))) Finisher = It->GetController();
		if (Target && Num(0) > 0.f) UGameplayStatics::ApplyDamage(Target, Num(0), Helper, Helper->GetPawn(), UDamageType::StaticClass());
		if (Target && Num(1) > 0.f && Finisher) UGameplayStatics::ApplyDamage(Target, 999.f, Finisher, Finisher->GetPawn(), UDamageType::StaticClass());
		UE_LOG(LogPlaytest, Display, TEXT("[ASSIST] %s hurts %s by %.0f, %s finishes it: %d"), By ? *By->GetPlayerName() : TEXT("-"), Hurt ? *Hurt->GetPlayerName() : TEXT("-"), Num(0), Finisher && Finisher->PlayerState ? *Finisher->PlayerState->GetPlayerName() : TEXT("-"), Num(1) > 0.f ? 1 : 0);
	}
	else if (Cmd == TEXT("board"))
	{
		// The leaderboard as this machine knows it. board names: some get the longest names there are
		if (Step.Args == TEXT("names") && PC->HasAuthority())
		{
			int32 Nth = 0;
			for (APlayerState* State : GetWorld()->GetGameState()->PlayerArray) if (State && Nth++ % 3 == 1) State->SetPlayerName(FString::Printf(TEXT("xX_TheLongestSteamNameEver_Xx %d"), Nth));
		}
		if (const AGameStateBase* GS = GetWorld()->GetGameState()) for (const APlayerState* State : GS->PlayerArray)
		{
			if (const AShooterPlayerState* Each = Cast<AShooterPlayerState>(State)) UE_LOG(LogPlaytest, Display, TEXT("[BOARD] %s team %d kills %.0f assists %d deaths %d damage %d %s soldier %d"), *Each->GetPlayerName(), (int32)Each->GetTeam(), Each->GetScore(), Each->GetAssists(), Each->GetDeaths(), Each->GetDamageDealt(), Each->IsDown() ? TEXT("DEAD") : TEXT("alive"), Each->GetPawn() != nullptr);
		}
	}
	else if (Cmd == TEXT("swarm")) { SwarmCount = FMath::RoundToInt(Num(0)); SwarmReach = A.Num() > 1 ? Num(1) : 2200.f; }
	else if (Cmd == TEXT("fill"))
	{
		// fill strength: a soft light behind the camera, so the gun is not black in the shade
		if (!FillLight.IsValid())
		{
			APointLight* New = GetWorld()->SpawnActor<APointLight>();
			New->SetMobility(EComponentMobility::Movable);
			New->PointLightComponent->SetAttenuationRadius(650.f);
			New->PointLightComponent->SetCastShadows(false);
			New->PointLightComponent->SetSourceRadius(40.f);
			New->PointLightComponent->SetLightColor(FLinearColor(1.f, 0.86f, 0.72f));
			New->PointLightComponent->SetSpecularScale(0.25f);
			FillLight = New;
		}
		CastChecked<APointLight>(FillLight.Get())->PointLightComponent->SetIntensity(Num(0));
	}
	else if (Cmd == TEXT("here")) { if (Me) UE_LOG(LogPlaytest, Display, TEXT("[PT] found here %s yaw %.0f"), *Me->GetActorLocation().ToCompactString(), PC->GetControlRotation().Yaw); }
	else if (Cmd == TEXT("guns"))
	{
		// What everybody holds, and what they are doing with it
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			UCombatComponent* C = It->getCombatComponent();
			AWeapon* Gun = C ? C->EquippedWeapon : nullptr;
			const AWeapon* Back = C ? C->SecondaryWeapon : nullptr;
			UE_LOG(LogPlaytest, Display, TEXT("[GUNS] %s team %d %s: %s / %s state %d ammo %d spread %.2f reload %.2f look %d laser %d"), *It->GetName(), (int32)It->GetTeam(), It->IsElimed() ? TEXT("dead") : It->IsPlayerControlled() ? TEXT("player") : TEXT("bot"),
				Gun ? *Gun->GetClass()->GetName() : TEXT("-"), Back ? *Back->GetClass()->GetName() : TEXT("-"), C ? (int32)C->CombatState : -1, Gun ? Gun->GetAmmo() : -1, C ? C->GetCurrentSpreadDeg() : 0.f, It->GetOwnReload(), It->IsInspecting() ? 1 : 0, C && C->bLaserOn ? 1 : 0);
			for (const AWeapon* Each : { static_cast<const AWeapon*>(Gun), Back }) if (Each) UE_LOG(LogPlaytest, Display, TEXT("[LOOK] %s %s camo %s of %s %s, %d attached"), *It->GetName(), *Each->GetClass()->GetName(), *Each->GetCamo().ToString(), *Each->GetCamoOf(),
				Each->Paint && Each->Paint->IsOn() ? TEXT("SHOWN") : TEXT("plain"), Each->GetAttachedAll().Num());
		}
	}
	else if (Cmd == TEXT("changeside")) { if (AShooterPlayerController* Mine = Cast<AShooterPlayerController>(PC)) Mine->ServerChangeSide(); }
	else if (Cmd == TEXT("toflag") && Me && Me->HasAuthority())   // toflag [other]: the enemy's flag is carried off
	{
		for (TActorIterator<AShooterCharacter> Who(GetWorld()); Who; ++Who)
		{
			if (!Who->IsPlayerControlled() || (*Who == Me) == (Step.Args == TEXT("other"))) continue;
			for (TActorIterator<AFlag> It(GetWorld()); It; ++It) if (It->GetTeam() != Who->GetTeam()) Who->TeleportTo(It->GetActorLocation() + FVector(0.f, 0.f, 95.f), Who->GetActorRotation(), false, true);
		}
	}
	else if (Cmd == TEXT("sides"))   // who is on which team on this machine, and in which clothes
	{
		const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
		if (State == nullptr) return;
		int32 Count[3] = {};
		for (const APlayerState* Each : State->PlayerArray)
		{
			const AShooterPlayerState* Who = Cast<AShooterPlayerState>(Each);
			if (Who == nullptr) continue;
			++Count[FMath::Min((int32)Who->GetTeam(), 2)];
			AShooterCharacter* Body = Who->GetPawn<AShooterCharacter>();
			UE_LOG(LogPlaytest, Display, TEXT("[SIDES] %s%s team %d kills %.0f deaths %d down %d waits %d body %s mesh %s gun %s at %s flag %d"), *Who->GetPlayerName(), Who->IsABot() ? TEXT("(bot)") : TEXT(""), (int32)Who->GetTeam(), Who->GetScore(), Who->GetDeaths(), Who->IsDown(), Who->bChangesSide,
				Body ? Body->IsElimed() ? TEXT("fallen") : TEXT("alive") : TEXT("none"), Body ? *GetNameSafe(Body->GetMesh()->GetSkeletalMeshAsset()) : TEXT("-"), Body ? *GetNameSafe(Body->GetEqiuppedWeapon()) : TEXT("-"), Body ? *Body->GetActorLocation().ToCompactString() : TEXT("-"), Body && Body->IsHoldingTheFlag());
		}
		for (TActorIterator<AFlag> It(GetWorld()); It; ++It) UE_LOG(LogPlaytest, Display, TEXT("[SIDES] flag of team %d owner %s at %s"), (int32)It->GetTeam(), *GetNameSafe(It->GetOwner()), *It->GetActorLocation().ToCompactString());
		UE_LOG(LogPlaytest, Display, TEXT("[SIDES] none/0 %d  one %d  two %d | score %.0f - %.0f | phase %d round %d"), Count[0], Count[1], Count[2], State->GreenTeamScore, State->GreyTeamScore, (int32)State->Search.Phase, State->Search.Round);
	}
	else if (Cmd == TEXT("whoall"))
	{
		// Everybody standing, and the bomb, at this moment
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsElimed()) continue;
			const AShooterAIController* Bot = Cast<AShooterAIController>(It->GetController());
			const UBotBrainComponent* Brain = Bot ? Bot->FindComponentByClass<UBotBrainComponent>() : nullptr;
			UE_LOG(LogPlaytest, Display, TEXT("[WHERE] %s team %d at %s vel %.0f yaw %.0f %s"), *It->GetName(), (int32)It->GetTeam(), *It->GetActorLocation().ToCompactString(),
				It->GetVelocity().Size2D(), It->GetActorRotation().Yaw, Brain ? *Brain->Describe() : TEXT("-"));
		}
		for (TActorIterator<ABomb> It(GetWorld()); It; ++It)
			UE_LOG(LogPlaytest, Display, TEXT("[WHERE] bomb %d at %s carrier %s"), (int32)It->GetState(), *It->GetActorLocation().ToCompactString(), It->GetCarrier() ? *It->GetCarrier()->GetName() : TEXT("-"));
	}
	else if (Cmd == TEXT("god")) bGod = true;
	else if (Cmd == TEXT("airscan")) { bAirScan = Step.Args != TEXT("off"); AirTime.Reset(); }
	else if (Cmd == TEXT("evlive")) { bEvLive = bRecEvents = Step.Args != TEXT("off"); EvAmmo.Reset(); EvHealth.Reset(); EvDead.Reset(); EvShells.Reset(); EvScore = -1.f; }
	else if (Cmd == TEXT("replay") && GetWorld()->GetGameInstance())
	{
		// replay prefix: records this match as prefix_month-day_time, a new one for every match
		const FString Name = Step.Args + FDateTime::Now().ToString(TEXT("_%m%d_%H%M%S"));
		GetWorld()->GetGameInstance()->StartRecordingReplay(Name, Name);
		UE_LOG(LogPlaytest, Display, TEXT("[PT] %s replay %s on %s"), *Tag, *Name, *GetWorld()->GetMapName());
	}
	else if (Cmd == TEXT("goto"))
	{
		// goto seconds: a replay jumps there; it starts from the last checkpoint, so it takes a moment and everybody is made again
		if (UDemoNetDriver* Demo = GetWorld()->GetDemoNetDriver())
		{
			Demo->GotoTimeInSeconds(Num(0));
			UE_LOG(LogPlaytest, Display, TEXT("[PT] %s goto %.1f of %.1f"), *Tag, Num(0), Demo->GetDemoTotalTime());
		}
	}
	else if (Cmd == TEXT("ev")) { bRecEvents = Step.Args != TEXT("off"); EvAmmo.Reset(); EvHealth.Reset(); EvDead.Reset(); EvShells.Reset(); }
	else if (Cmd == TEXT("fly") || Cmd == TEXT("chase") || Cmd == TEXT("orbit") || Cmd == TEXT("watch") || Cmd == TEXT("watchnear"))
	{
		// fly secs fov fov then x y z pitch yaw for each point; chase name|team back right up [lx ly lz fov]; fly off
		// orbit who radius height yaw degPerSec lookZ [fov]; watch who x y z lookZ [fov]
		if (Step.Args == TEXT("off"))
		{
			if (FlyCam.IsValid()) FlyCam->Destroy();
			if (Me) PC->SetViewTarget(Me);
			PC->PlayerCameraManager->CameraStyle = NAME_Default;
			return;
		}
		if (!FlyCam.IsValid())
		{
			ACameraActor* New = GetWorld()->SpawnActor<ACameraActor>();
			New->GetCameraComponent()->bConstrainAspectRatio = false;
			FlyCam = New;
		}
		ACameraActor* Lens = Cast<ACameraActor>(FlyCam.Get());
		FlyAt.Reset(); FlyLook.Reset(); Chased.Reset(); FlyAge = 0.f; bOrbit = bWatch = false; bOrbitFresh = true;
		bChaseMe = Cmd != TEXT("fly") && A.Num() > 0 && A[0] == TEXT("me");
		if (Cmd == TEXT("fly"))
		{
			FlySecs = Num(0); FlyFov = FVector2D(Num(1), Num(2));
			for (int32 i = 3; i + 4 < A.Num(); i += 5) { FlyAt.Add(FVector(Num(i), Num(i + 1), Num(i + 2))); FlyLook.Add(FRotator(Num(i + 3), Num(i + 4), 0.f)); }
			if (FlyAt.Num() == 1) { FlyAt.Add(FVector(FlyAt[0])); FlyLook.Add(FRotator(FlyLook[0])); }
			for (int32 i = 1; i < FlyLook.Num(); ++i) FlyLook[i].Yaw = FlyLook[i - 1].Yaw + FMath::FindDeltaAngleDegrees(FlyLook[i - 1].Yaw, FlyLook[i].Yaw);
			Lens->GetCameraComponent()->SetFieldOfView(FlyFov.X);
			Lens->SetActorLocationAndRotation(FlyAt[0], FlyLook[0]);
		}
		else
		{
			// Whoever of them moves; "me" is the player
			for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
			{
				const bool bMe = *It == Me;
				if (It->IsElimed() || bMe != (A[0] == TEXT("me"))) continue;
				if ((A[0] == TEXT("green") && It->GetTeam() != ETeam::ET_GreenTeam) || (A[0] == TEXT("grey") && It->GetTeam() == ETeam::ET_GreenTeam)) continue;
				if (!Chased.IsValid() || It->GetVelocity().Size() > Chased->GetVelocity().Size()) Chased = *It;
			}
			if (Cmd == TEXT("orbit"))
			{
				bOrbit = true; OrbitRadius = Num(1); OrbitHeight = Num(2); OrbitYaw = Num(3); OrbitSpeed = Num(4); OrbitLookZ = Num(5);
				Lens->GetCameraComponent()->SetFieldOfView(A.Num() > 6 ? Num(6) : 60.f);
			}
			else if (Cmd == TEXT("watchnear"))
			{
				// watchnear who dist height yaw lookZ [fov]: a stand planted near them as they are now, yaw from where they face; walls bring it closer
				bWatch = true; OrbitLookZ = Num(4);
				if (Chased.IsValid())
				{
					const FVector Base = Chased->GetActorLocation() + FVector(0.f, 0.f, OrbitLookZ);
					const FVector Want = Chased->GetActorLocation() + FRotator(0.f, Chased->GetActorRotation().Yaw + Num(3), 0.f).Vector() * Num(1) + FVector(0.f, 0.f, Num(2));
					FHitResult Hit;
					FCollisionQueryParams Params(NAME_None, false, Chased.Get());
					WatchAt = GetWorld()->SweepSingleByChannel(Hit, Base, Want, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(20.f), Params) ? Base + (Want - Base) * FMath::Max(0.2f, Hit.Time - 0.05f) : Want;
					WatchRot = (Base - WatchAt).Rotation();
				}
				Lens->SetActorLocationAndRotation(WatchAt, WatchRot);
				Lens->GetCameraComponent()->SetFieldOfView(A.Num() > 5 ? Num(5) : 50.f);
			}
			else if (Cmd == TEXT("watch"))
			{
				bWatch = true; WatchAt = FVector(Num(1), Num(2), Num(3)); OrbitLookZ = Num(4);
				if (Chased.IsValid()) WatchRot = (Chased->GetActorLocation() + FVector(0.f, 0.f, OrbitLookZ) - WatchAt).Rotation();
				Lens->SetActorLocationAndRotation(WatchAt, WatchRot);
				Lens->GetCameraComponent()->SetFieldOfView(A.Num() > 5 ? Num(5) : 50.f);
			}
			else
			{
				ChaseOffset = FVector(Num(1), Num(2), Num(3)); ChaseLook = FVector(Num(4), Num(5), Num(6));
				if (Chased.IsValid()) { ChaseYaw = Chased->GetActorRotation().Yaw; Lens->SetActorLocation(Chased->GetActorLocation() + FRotator(0.f, ChaseYaw, 0.f).RotateVector(ChaseOffset)); }
				Lens->GetCameraComponent()->SetFieldOfView(A.Num() > 7 ? Num(7) : 75.f);
			}
		}
		PC->SetViewTarget(Lens);
		PC->PlayerCameraManager->CameraStyle = TEXT("FreeCam");
	}
	else if (Cmd == TEXT("hunt"))
	{
		// hunt secs x y z [speed] [reach]: the player fights its way there
		HuntLeft = Num(0); HuntGoal = FVector(Num(1), Num(2), Num(3)); HuntPathAge = 9.f; HuntTurn = FVector2D::ZeroVector; HuntWalk = FVector::ZeroVector; LostAge = 0.f; PreyAge = 0.f; Prey.Reset();
		HuntSpeed = A.Num() > 4 ? Num(4) : 9.f; HuntReach = A.Num() > 5 ? Num(5) : 4500.f;
	}
	else if (Cmd == TEXT("track")) TrackUntil = Clock + Num(0);
	else if (Cmd == TEXT("steplog")) StepsUntil = Clock + Num(0);
	else if (Cmd == TEXT("wall")) WallUntil = Clock + Num(0);
	else if (Cmd == TEXT("gunwatch"))   // gunwatch 1: start, 0: tell
	{
		bWatchGuns = Num(0) > 0.f;
		if (!bWatchGuns) for (const auto& W : GunsWatched) UE_LOG(LogPlaytest, Display, TEXT("[GUNSUM] %s frames %d through %d worst %.0f longest %.2f"), *GetNameSafe(W.Key.Get()), W.Value.Frames, W.Value.Through, W.Value.Worst, W.Value.Longest);
		if (bWatchGuns) GunsWatched.Empty();
	}
	else if (Cmd == TEXT("facewall")) PC->SetControlRotation((-WallOut).Rotation() + FRotator(Num(1), Num(0), 0.f));   // facewall yaw [pitch]: 180 = the back to it
	else if (Cmd == TEXT("legs")) LegsUntil = Clock + Num(0);
	else if (Cmd == TEXT("sync") && Me) { bSync = true; SyncFrom = Me->GetActorLocation(); }
	else if (Cmd == TEXT("hurt") && Me && Me->HasAuthority())
	{
		// hurt damage [other]: a bot's hit on the player, or on the one from another machine
		AShooterCharacter* Who = A.Num() > 1 ? nullptr : Me;
		AController* By = nullptr;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->IsPlayerControlled()) By = It->GetController() ? It->GetController() : By;
			else if (A.Num() > 1 && *It != Me) Who = *It;
		}
		if (Who == nullptr || By == nullptr) return;
		const float Before = Who->getHealth(), Shield = Who->GetSpawnProtectionLeft();
		UGameplayStatics::ApplyDamage(Who, Num(0), By, By->GetPawn(), UDamageType::StaticClass());
		UE_LOG(LogPlaytest, Display, TEXT("[HURT] %.2f shield %.2f hp %.0f -> %.0f"), Clock, Shield, Before, Who->getHealth());
	}
	else if (Cmd == TEXT("hitfrom") && Me)
	{
		// hitfrom yaw damage [blast]: only the mark of a hit from that side of the view (0 ahead, 90 right)
		const FRotator Side(0.f, PC->GetControlRotation().Yaw + Num(0), 0.f);
		FHitFrom::Add(Me->HitsFrom, Me->GetActorLocation(), Me->GetActorLocation() + Side.Vector() * 2000.f, Num(1), A.Num() > 2, GetWorld()->GetTimeSeconds());
	}
	else if (Cmd == TEXT("log")) { if (Me) LogState(*Step.Args, PC, Me); }
	else if (Cmd == TEXT("quit")) { FastFrames::Finish(); FPlatformMisc::RequestExit(false); }
}

void UPlaytestSubsystem::LogState(const TCHAR* Label, APlayerController* PC, AShooterCharacter* Me) const
{
	UCombatComponent* C = Me->GetCombat();
	AWeapon* Gun = Me->GetEqiuppedWeapon();
	const FVector L = Me->GetActorLocation();
	UE_LOG(LogPlaytest, Display, TEXT("[PT] %s %.2f | %s | ps=%d tick=%d state=%d held=%d frags=%d reload=%d gun=%s ammo=%d overlap=%s aim=%d hp=%.0f loc=%.0f,%.0f,%.0f vel=%.0f vz=%.0f hit=%s fov=%.0f view=%.2f,%.2f"),
		*Tag, Clock, Label, Me->GetPlayerState() != nullptr, C && C->IsComponentTickEnabled(), (int32)Me->GetCombatState(), C && C->IsHoldingGrenade(),
		C ? C->GetGernades() : -1, C && C->bLocallyReloading, *GetNameSafe(Gun), Gun ? Gun->GetAmmo() : -1, *GetNameSafe(Me->GetOverlappingWeapon()), Me->IsAiming(),
		Me->getHealth(), L.X, L.Y, L.Z, Me->GetVelocity().Size2D(), Me->GetVelocity().Z, *Me->GetHitTarget().ToCompactString(),
		Me->GetFollowCamera() ? Me->GetFollowCamera()->FieldOfView : 0.f, FRotator::NormalizeAxis(PC->GetControlRotation().Pitch), FRotator::NormalizeAxis(PC->GetControlRotation().Yaw));
	if (const USkeletalMeshComponent* Body = Me->GetMesh())
	{
		// Joint paths without the body's own movement, to measure how smooth the animation runs
		if (FCString::Stricmp(Label, TEXT("track")) == 0)
		{
			FString Joints;
			for (const TCHAR* Bone : { TEXT("pelvis"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r"), TEXT("head") })
			{
				const FVector At = Body->GetComponentTransform().InverseTransformPosition(Body->GetBoneLocation(Bone));
				Joints += FString::Printf(TEXT(" %.3f %.3f %.3f"), At.X, At.Y, At.Z);
			}
			const FVector View = Body->GetComponentTransform().InverseTransformPosition(PC->PlayerCameraManager->GetCameraLocation());
			UE_LOG(LogPlaytest, Display, TEXT("[JIT] %.4f%s %.3f %.3f %.3f"), Clock, *Joints, View.X, View.Y, View.Z);
		}
		if (FCString::Stricmp(Label, TEXT("bones")) == 0)
		{
			UE_LOG(LogPlaytest, Display, TEXT("[BONE] mesh %s actor %s"), *Body->GetRelativeTransform().ToString(), *Me->GetActorRotation().ToCompactString());
			if (const UAnimInstance* Anim = Body->GetAnimInstance())
			{
				// Every plain number and switch of the animation blueprint
				FString All;
				for (TFieldIterator<FProperty> It(Anim->GetClass()); It; ++It)
				{
					if (It->GetOwnerClass() == UAnimInstance::StaticClass() || !(It->IsA<FNumericProperty>() || It->IsA<FBoolProperty>())) continue;
					FString Value;
					It->ExportText_InContainer(0, Value, Anim, nullptr, nullptr, PPF_None);
					if (!Value.IsEmpty()) All += It->GetName() + TEXT("=") + Value + TEXT(" ");
				}
				UE_LOG(LogPlaytest, Display, TEXT("[BONE] anim %s"), *All);
			}
			for (const TCHAR* Bone : { TEXT("root"), TEXT("pelvis"), TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("foot_l"), TEXT("foot_r"), TEXT("ball_l"), TEXT("spine_03"), TEXT("head"), TEXT("hand_r") })
			{
				UE_LOG(LogPlaytest, Display, TEXT("[BONE] %s at %s rot %s socket=%d"), Bone, *(Body->GetBoneLocation(Bone) - L).ToCompactString(), *Body->GetBoneQuaternion(Bone).Rotator().ToCompactString(), Body->GetSocketByName(Bone) != nullptr);
			}
		}
		const FVector A = Body->GetSocketLocation(TEXT("foot_l")), B = Body->GetSocketLocation(TEXT("foot_r")), H = Body->GetSocketLocation(TEXT("head")), P = Body->GetSocketLocation(TEXT("pelvis"));
		UE_LOG(LogPlaytest, Display, TEXT("[FEET] %s %.3f %.1f %.1f %.1f %.1f %.1f %.1f | %.1f %.1f %.1f head=%.1f pelvis=%.1f"), *Tag, GetWorld()->GetTimeSeconds(), A.X, A.Y, A.Z, B.X, B.Y, B.Z, L.X, L.Y, L.Z,
			H.Z - L.Z, P.Z - L.Z);
	}
}
