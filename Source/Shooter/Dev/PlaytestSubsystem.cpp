#include "PlaytestSubsystem.h"
#include "TextureResource.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/SceneCapture2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Spawn/SpawnDrone.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameStateBase.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Weapon.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotBrainComponent.h"
#include "Shooter/AI/BotAimComponent.h"
#include "NavigationSystem.h"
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
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogPlaytest, Log, All);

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

void UPlaytestSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Next >= Steps.Num()) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC == nullptr || !PC->IsLocalController()) return;
	AShooterCharacter* Me = Cast<AShooterCharacter>(PC->GetPawn());
	if (Clock < 0.f)
	{
		const bool bFromLoad = FParse::Param(FCommandLine::Get(), TEXT("PlaytestFromLoad"));   // also film the opening
		if (Me == nullptr && !bFromLoad) return;
		Clock = 0.f;
		if (Me) LogState(TEXT("first pawn"), PC, Me);
	}
	Clock += DeltaTime;
	if (Me && Cam.IsValid())
	{
		// From outside, always looking at the chest
		const FRotator Yaw(0.f, Me->GetActorRotation().Yaw, 0.f);
		const FVector Target = Me->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		const FVector At = Target + Yaw.RotateVector(CamOffset);
		Cam->SetActorLocationAndRotation(At, (Target + Yaw.RotateVector(CamLook) - At).Rotation());
	}
	while (Next < Steps.Num() && Steps[Next].Time <= Clock) Run(Steps[Next++], PC, Me);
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
	if (Dummy.IsValid() && DummyWalk != 0.f) Dummy->AddMovementInput(FVector(0.f, FMath::Sin(Clock * 2.4f) > 0.f ? 1.f : -1.f, 0.f), DummyWalk);
	if (Me && Dummy.IsValid() && Clock < AimUntil)
	{
		const FRotator To = (Dummy->GetMesh()->GetComponentLocation() + FVector(0.f, 0.f, 88.f) - PC->PlayerCameraManager->GetCameraLocation()).Rotation();
		const FRotator Aim = PC->GetControlRotation();
		UE_LOG(LogPlaytest, Display, TEXT("[AIM] %.3f yaw=%.3f off=%.3f,%.3f weight=%.2f slow=%.2f aim=%d dist=%.0f"), Clock, Aim.Yaw, FMath::FindDeltaAngleDegrees(Aim.Yaw, To.Yaw), FMath::FindDeltaAngleDegrees(Aim.Pitch, To.Pitch),
			Me->GetAimAssist().GetWeight(), Me->GetAimAssist().GetSlowdown(), Me->IsAiming(), Me->GetDistanceTo(Dummy.Get()));
	}
	if (Me && Clock < TrackUntil) LogState(TEXT("track"), PC, Me);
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
	else if (Cmd == TEXT("turn")) PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, Num(0), 0.f));
	else if (Cmd == TEXT("tp") && Me) Me->TeleportTo(FVector(Num(0), Num(1), Num(2)), Me->GetActorRotation());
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
		// top x y z width: straight down without perspective, north (+X) up
		ACameraActor* New = GetWorld()->SpawnActor<ACameraActor>(FVector(Num(0), Num(1), Num(2)), FRotator(-90.f, 0.f, 0.f));
		New->GetCameraComponent()->SetProjectionMode(ECameraProjectionMode::Orthographic);
		New->GetCameraComponent()->SetOrthoWidth(Num(3));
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
			if (!Slate.IsActive()) Slate.ProcessApplicationActivationEvent(true);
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
	else if (Cmd == TEXT("stick") && A.Num() == 2) Sticks.Add(FKey(*A[0]), Num(1));
	else if (Cmd == TEXT("thumb")) { Thumb = Num(0); Seen.Reset(); }
	else if (Cmd == TEXT("facedummy") && Dummy.IsValid()) PC->SetControlRotation((Dummy->GetActorLocation() + FVector(0.f, 0.f, 25.f) - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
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
	else if (Cmd == TEXT("dronetest") && Me) ASpawnDrone::Send(Me, true);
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
	else if (Cmd == TEXT("calm"))
	{
		// calm 1: the bots do nothing at all
		for (TActorIterator<AShooterAIController> It(GetWorld()); It; ++It)
		{
			It->StopMovement();
			for (UActorComponent* Part : It->GetComponents()) if (Part) Part->SetComponentTickEnabled(Num(0) == 0.f);
		}
	}
	else if (Cmd == TEXT("where"))
	{
		const ABomb* Bomb = ABomb::Get(this);
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			const AShooterAIController* AI = Cast<AShooterAIController>(It->GetController());
			const UBotBrainComponent* Brain = AI ? AI->FindComponentByClass<UBotBrainComponent>() : nullptr;
			UE_LOG(LogPlaytest, Display, TEXT("[PT] where %s team=%d %s out=%d brain=%d vel=%.0f bomb=%.0f using=%d gun=%s"), It->GetPlayerState() ? *It->GetPlayerState()->GetPlayerName() : TEXT("?"), (int32)It->GetTeam(), *It->GetActorLocation().ToCompactString(), It->IsElimed(),
				Brain ? (int32)Brain->GetBrainState() : -1, It->GetVelocity().Size2D(), Bomb ? It->GetDistanceTo(Bomb) : -1.f, It->IsUsingBomb(), *GetNameSafe(It->GetEqiuppedWeapon()));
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
			if (*It == Me || It->IsElimed() || (Dummy.IsValid() && !Dummy->IsElimed() && *It != Dummy.Get())) continue;
			if (Me->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Me->GetTeam()) continue;   // an enemy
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
	else if (Cmd == TEXT("track")) TrackUntil = Clock + Num(0);
	else if (Cmd == TEXT("log")) { if (Me) LogState(*Step.Args, PC, Me); }
	else if (Cmd == TEXT("quit")) FPlatformMisc::RequestExit(false);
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
