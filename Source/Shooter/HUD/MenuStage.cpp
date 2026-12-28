#include "MenuStage.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Game/SoldierWardrobe.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "TwoBoneIK.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/PointLight.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "HAL/IConsoleManager.h"
#include "UObject/ConstructorHelpers.h"

namespace MenuStage
{
	enum : uint8 { Duck = 1, Sight = 2, Fire = 4, Load = 8, Look = 16 };
	enum : int32 { Sniper, Rifle, Enemy, Hero, Runner };
	enum : uint8 { Rests, Looks };
	struct FCast { int32 Part; ETeam Team; int32 Look; FString Gun; FVector Feet; FVector At; };
	// Feet on the ground of StartGameMap, and what each of them looks at or runs to. The camera stands at about (-9300, 8600, 102). Written by MapTools/menu/scene.py
	static const FCast Players[] = {
		{ Hero, ETeam::ET_NoTeam, 0, TEXT("BP_SniperRifle"), FVector(-9036.f, 8505.f, -27.5f), FVector(-9302.f, 8490.f, 140.f) },
		{ Rifle, ETeam::ET_GreenTeam, 0, TEXT("BP_AssualtRifle"), FVector(-8591.f, 8110.f, -27.5f), FVector(-5408.f, 7311.f, 160.f) },
		{ Sniper, ETeam::ET_GreenTeam, 1, TEXT("BP_AssualtRifle"), FVector(-8473.f, 8540.f, -27.5f), FVector(-5253.f, 7568.f, 130.f) },
		{ Runner, ETeam::ET_GreenTeam, 0, TEXT("BP_AssualtRifle"), FVector(-8744.f, 7157.f, -27.5f), FVector(-7765.f, 9019.f, 100.f) },
		{ Runner, ETeam::ET_GreenTeam, 1, TEXT("BP_AssualtRifle"), FVector(-8718.f, 6850.f, -27.5f), FVector(-7550.f, 9065.f, 100.f) },
	};
}

namespace MenuHero
{
	constexpr float Pace = 0.92f;   // of the clips

	struct FGrip
	{
		float Q[4], P[3], Fingers[15][4];
		FQuat Turn() const { return FQuat(Q[0], Q[1], Q[2], Q[3]).GetNormalized(); }
		FVector Place() const { return FVector(P[0], P[1], P[2]); }
	};
#include "Shooter/HUD/MenuHold.inl"

	/** How he carries the rifle: low across the body, worked out by MapTools/menu/solve.py so that neither wrist is bent. In the space of his body while he stands still: he looks along Y, his left is X */
	struct FTune
	{
		FVector At = FVector(-21.5, 2.0, 110.5);   // the right wrist
		double Yaw = 29., Pitch = -35., Roll = 10.5;   // the barrel: to his left, up
		double Round = 0., Slide = 0.;            // the left hand round the forend, along it
		double Elbow[2] = { -20., 36. };         // left, right: swung out, degrees
		double Follow = 0.75;                      // how much of the turning of his chest the rifle goes along with
		float Sleeve = 0.5f;
		float Forearm = 0.6f;                      // how much of the turn of his hand the whole forearm makes: the cuff is not wrung out
		float Still = -1.f;                        // tests only: the plain clip stands at this second
	};
	static const FTransform Chest(FQuat(0.14674, -0.70362, 0.28225, 0.63540), FVector(-4.866, -2.803, 129.760));   // spine_03 while he stands still
	static const FVector Forend(0., 25., 4.2);     // the middle of it, in the space of the gun

	static FCompactPoseBoneIndex Find(const FBoneContainer& Bones, const FName& Name)
	{
		const int32 PoseIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return PoseIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(PoseIndex));
	}

#if !UE_BUILD_SHIPPING
	// Trying another hold without a build: menu.Hold carry x y z yaw pitch roll round slide left right  follow s  sleeve s  still seconds  tell
	static FTune Tried;
	static bool bTell = false;   // menu.Hold tell: writes the bend of both wrists into the log
	static FAutoConsoleCommand TryHold(TEXT("menu.Hold"), TEXT("How the soldier in front carries his rifle"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
	{
		Tried = FTune();
		auto Of = [&A](int32 i) { return A.IsValidIndex(i) ? FCString::Atod(*A[i]) : 0.; };
		for (int32 i = 0; i < A.Num(); ++i)
		{
			if (A[i] == TEXT("carry"))
			{
				Tried.At = FVector(Of(i + 1), Of(i + 2), Of(i + 3));
				Tried.Yaw = Of(i + 4); Tried.Pitch = Of(i + 5); Tried.Roll = Of(i + 6);
				Tried.Round = Of(i + 7); Tried.Slide = Of(i + 8);
				Tried.Elbow[0] = Of(i + 9); Tried.Elbow[1] = Of(i + 10);
			}
			else if (A[i] == TEXT("tell")) bTell = true;
			else if (A[i] == TEXT("follow")) Tried.Follow = Of(i + 1);
			else if (A[i] == TEXT("sleeve")) Tried.Sleeve = Of(i + 1);
			else if (A[i] == TEXT("forearm")) Tried.Forearm = Of(i + 1);
			else if (A[i] == TEXT("still")) Tried.Still = Of(i + 1);
		}
	}));
	static FTune GetTune() { return Tried; }

	static void Tell(const FTransform (&L)[3], const FTransform (&R)[3], const FTransform (&Want)[2])
	{
		static int32 Count = 0;
		if (!bTell || Count++ % 15) return;
		// The forearm as each hand has it in first person is a straight wrist
		auto Bend = [](const FTransform (&A)[3], const FVector& Way) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((A[2].GetLocation() - A[1].GetLocation()).GetSafeNormal() | A[2].GetRotation().RotateVector(Way).GetSafeNormal(), -1., 1.))); };
		UE_LOG(LogTemp, Display, TEXT("[Hero] wrists %.0f %.0f short %.1f %.1f hands %s %s"), Bend(L, FVector(26.97, -2.6, -3.92)), Bend(R, FVector(-26.04, -1.98, -0.69)),
			FVector::Dist(L[2].GetLocation(), Want[0].GetLocation()), FVector::Dist(R[2].GetLocation(), Want[1].GetLocation()), *Want[0].GetLocation().ToCompactString(), *Want[1].GetLocation().ToCompactString());
	}
#else
	static FTune GetTune() { return FTune(); }
#endif
}

TArrayView<const AMenuActor::FBeat> AMenuActor::Part(int32 Which)
{
	using namespace MenuStage;
	// Takes his time, a shot, the bolt, the next one
	static const FBeat Sniper[] = { { 2.2f, Duck | Look }, { 1.3f, Duck | Sight }, { 0.1f, Duck | Sight | Fire }, { 2.6f, Duck | Sight }, { 0.1f, Duck | Sight | Fire }, { 2.1f, Duck | Sight }, { 1.6f, Duck | Look }, { 1.1f, Duck | Sight }, { 0.1f, Duck | Sight | Fire }, { 1.4f, Duck | Sight }, { 4.4f, Duck | Load } };
	// Up, a few bursts over the crates, down again to load
	static const FBeat Rifle[] = { { 0.7f, Sight }, { 0.55f, Sight | Fire }, { 0.6f, Sight }, { 0.4f, Sight | Fire }, { 0.8f, Sight }, { 0.9f, Sight | Fire }, { 0.5f, Sight }, { 2.7f, Duck | Load }, { 0.6f, 0 }, { 0.8f, Sight }, { 0.35f, Sight | Fire }, { 1.1f, Sight | Look }, { 0.5f, Sight | Fire }, { 0.7f, Sight } };
	static const FBeat Enemy[] = { { 1.8f, Duck }, { 0.6f, Sight }, { 0.7f, Sight | Fire }, { 0.7f, Sight }, { 0.5f, Sight | Fire }, { 2.8f, Duck | Load } };
	return Which == 0 ? TArrayView<const FBeat>(Sniper) : Which == 1 ? TArrayView<const FBeat>(Rifle) : TArrayView<const FBeat>(Enemy);
}

AMenuActor::AMenuActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bWantsPlayerState = false;
	bAttachToPawn = false;
	for (const TCHAR* Name : { TEXT(""), TEXT("_Break1") })
	{
		const FString Path = FString::Printf(TEXT("/Game/LearningKit_Games/Assets/Characters/Character/Animations/RetargetAnimation/AnimStarterPack/Idle_Rifle_Hip%s.Idle_Rifle_Hip%s"), Name, Name);
		ConstructorHelpers::FObjectFinder<UAnimSequence> Clip(*Path);
		Clips.Add(Clip.Object);
	}
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Lens(TEXT("/Game/BluePrints/Maps/Menu/M_MN_Lens.M_MN_Lens"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dark(TEXT("/Game/BluePrints/Maps/Menu/MI_MN_Bore.MI_MN_Bore"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Round(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Glass = Lens.Object;
	Bore = Dark.Object;
	Disc = Round.Object;
	static ConstructorHelpers::FObjectFinder<UAnimationAsset> Fired(TEXT("/Game/BluePrints/Maps/Menu/A_MN_Shot.A_MN_Shot"));
	Shot = Fired.Object;
}

void AMenuActor::Lens(UCameraComponent* Camera)
{
	float Wide = 47.f, Sharp = 250.f, Stop = 2.8f;
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("-MenuFov="), Wide);
	FParse::Value(FCommandLine::Get(), TEXT("-MenuFocus="), Sharp);
	FParse::Value(FCommandLine::Get(), TEXT("-MenuStop="), Stop);
#endif
	Camera->SetFieldOfView(Wide);
	FPostProcessSettings& P = Camera->PostProcessSettings;
	P.bOverride_DepthOfFieldFocalDistance = P.bOverride_DepthOfFieldFstop = P.bOverride_DepthOfFieldSensorWidth = P.bOverride_DepthOfFieldMinFstop = true;
	P.DepthOfFieldFocalDistance = Sharp;
	P.DepthOfFieldFstop = Stop;
	P.DepthOfFieldMinFstop = 1.2f;
	P.DepthOfFieldSensorWidth = 36.f;
}

bool AMenuActor::Raise(UWorld* World)
{
	using namespace MenuStage;
	UClass* Body = LoadClass<AShooterCharacter>(nullptr, TEXT("/Game/BluePrints/Characters/BP_ShooterCharacter.BP_ShooterCharacter_C"));
	if (World == nullptr || Body == nullptr) return false;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(World)) Audio->SetQuiet(World, true);
	AMenuHelicopter::Crew(World);
	TArray<FCast> All(Players, UE_ARRAY_COUNT(Players));
#if !UE_BUILD_SHIPPING
	{
		// Trying another cast without a build: -MenuCast=file, a line for each: x y z  x y z  part team look gun
		FString File;
		TArray<FString> Rows, Cells;
		if (FParse::Value(FCommandLine::Get(), TEXT("-MenuCast="), File) && FFileHelper::LoadFileToStringArray(Rows, *File))
		{
			TArray<FCast> New;
			for (const FString& Row : Rows)
			{
				if (Row.ParseIntoArrayWS(Cells) < 6) continue;
				FCast One = All[FMath::Min(New.Num(), All.Num() - 1)];
				auto At = [&Cells](int32 i) { return FVector(FCString::Atof(*Cells[i]), FCString::Atof(*Cells[i + 1]), FCString::Atof(*Cells[i + 2])); };
				One.Feet = At(0);
				One.At = At(3);
				if (Cells.Num() > 9)
				{
					One.Part = FCString::Atoi(*Cells[6]);
					One.Team = ETeam(FCString::Atoi(*Cells[7]));
					One.Look = FCString::Atoi(*Cells[8]);
					One.Gun = Cells[9];
				}
				New.Add(One);
			}
			if (New.Num()) All = New;
		}
	}
#endif
	for (int32 i = 0; i < All.Num(); ++i)
	{
		const FCast& Who = All[i];
		const float Half = GetDefault<AShooterCharacter>(Body)->GetDefaultHalfHeight();
		const FTransform Place(FRotator(0.f, (Who.At - Who.Feet).Rotation().Yaw, 0.f), Who.Feet + FVector(0.f, 0.f, Half + 2.f));
		AShooterCharacter* Soldier = World->SpawnActorDeferred<AShooterCharacter>(Body, Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Soldier == nullptr) continue;
		Soldier->bOnStage = true;
		Soldier->FinishSpawning(Place);
		Soldier->SetCanBeDamaged(false);
		Soldier->StageLook = Who.Look;
		Soldier->SetTeamColor(Who.Team);
		// Everybody in the colours of his own clothes: the team colours are for telling sides apart in a match
		if (Who.Team == ETeam::ET_GreenTeam && Soldier->GetMesh() && Soldier->GetHeadwear())
		{
			Soldier->GetMesh()->EmptyOverrideMaterials();
			Soldier->GetHeadwear()->SetMaterial(0, Soldier->GetMesh()->GetMaterial(0));   // the same sheet of colours; its own is plain white
		}

		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AMenuActor* Mind = World->SpawnActor<AMenuActor>(StaticClass(), Place, Params);
		if (Mind == nullptr) continue;
		Mind->Role = Who.Part;
		Mind->At = Mind->Aim = Who.At;
		Mind->Seed = i * 7.3f;
		Mind->SetControlRotation(Place.Rotator());
		Mind->From = Soldier->GetActorLocation();
		Mind->Rest = 2.f + i * 1.7f;
		Mind->Possess(Soldier);
		if (Who.Part == Hero) 
		{
			Soldier->bDisableGameplay = true;
			if (Soldier->GetMesh()) Soldier->GetMesh()->SetAnimInstanceClass(UMenuHeroAnim::StaticClass());   // not the body of a match: his own movements, and hands that are seen from close up
		}
		if (Who.Part == Runner) Soldier->SetActorHiddenInGame(true);
		UClass* Gun = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *Who.Gun, *Who.Gun));
		AWeapon* Weapon = Gun ? World->SpawnActor<AWeapon>(Gun, Place, Params) : nullptr;
		if (Weapon) Weapon->bDestroyWeapon = true;   // not a gun of a rack: a minute later a second one would hang in the air here
		if (Weapon && Soldier->GetCombatComponent()) Soldier->GetCombatComponent()->EquipWeapon(Weapon);
	}
	return true;
}

void AMenuActor::Tick(float DeltaTime)
{
	using namespace MenuStage;
	Super::Tick(DeltaTime);
	AShooterCharacter* Soldier = Cast<AShooterCharacter>(GetPawn());
	UCombatComponent* Combat = Soldier ? Soldier->GetCombatComponent() : nullptr;
	if (Combat == nullptr) return;
	if (Role == Hero) { Act(Soldier, DeltaTime); return; }
	if (Role == Runner) { RunBy(Soldier, DeltaTime); return; }
	if (!bGlazed && Shot && Combat->EquippedWeapon)
	{
		// The same shot with a weaker light: that of the game made the barrier he stands at blaze up
		bGlazed = true;
		if (const FObjectProperty* Own = FindFProperty<FObjectProperty>(Combat->EquippedWeapon->GetClass(), TEXT("FireAnimation"))) Own->SetObjectPropertyValue_InContainer(Combat->EquippedWeapon, Shot);
	}
	const TArrayView<const FBeat> Beats = Part(Role);
	Left -= DeltaTime;
	if (Left <= 0.f)
	{
		Beat = (Beat + 1) % Beats.Num();
		const uint8 Does = Beats[Beat].Does;
		Left = Beats[Beat].Seconds * FMath::FRandRange(0.9f, 1.15f);
		if (Does & Duck) Soldier->Crouch(); else Soldier->UnCrouch();
		Combat->SetAiming((Does & Sight) != 0);
		Combat->FireButtonPressed((Does & Fire) != 0);
		if ((Does & Load) && Combat->EquippedWeapon)
		{
			Combat->PickUpAmmo(Combat->EquippedWeapon->GetWeaponType(), 200);   // never runs out
			Combat->Reload();
		}
	}
	// The gun is never quite still; looking around it wanders a little. Never far: a body that turns on the spot looks like a toy
	const float Now = GetWorld()->GetTimeSeconds() + Seed;
	const bool bLook = Beat >= 0 && (Beats[Beat].Does & Look);
	const FVector Way = (At - Soldier->GetActorLocation()).GetSafeNormal();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Way);
	const float Far = FVector::Dist(At, Soldier->GetActorLocation());
	const FVector Wander = Side * Far * (FMath::Sin(Now * 0.9f) * (bLook ? 0.10f : 0.018f)) + FVector(0.f, 0.f, Far * FMath::Sin(Now * 1.3f) * (bLook ? 0.03f : 0.01f));
	Aim = FMath::VInterpTo(Aim, At + Wander, DeltaTime, bLook ? 1.2f : 3.f);
}

void AMenuActor::Glaze(AWeapon* Gun)
{
	// Close to the camera one looked right through the scope, which has no glass, and into a barrel that is lit from outside
	auto Put = [&](USceneComponent* On, const FVector& At, double Radius, UMaterialInterface* Paint)
	{
		UStaticMeshComponent* New = NewObject<UStaticMeshComponent>(Gun, NAME_None, RF_Transient);
		New->SetMobility(EComponentMobility::Movable);
		New->SetStaticMesh(Disc);
		New->SetMaterial(0, Paint);
		New->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		New->SetCastShadow(false);
		New->SetupAttachment(On);
		New->SetRelativeTransform(FTransform(FRotator(0.f, 0.f, 90.f), At, FVector(Radius / 50., Radius / 50., 0.001)));   // the shape is 100 wide and stands on its end
		New->RegisterComponent();
	};
	if (Disc == nullptr || Gun->GetWeaponMesh() == nullptr) return;
	Put(Gun->GetWeaponMesh(), FVector(0., 87.7, 12.), 0.76, Bore);
	TInlineComponentArray<UStaticMeshComponent*> Parts(Gun);
	for (UStaticMeshComponent* Part : Parts) if (Part->GetStaticMesh() && Part->GetStaticMesh()->GetName() == TEXT("SM_L96_Scope"))
	{
		Put(Part, FVector(0., 25.2, 6.3), 2.45, Glass);
		Put(Part, FVector(0., -21.7, 6.3), 1.9, Glass);
	}
}

void AMenuActor::Act(AShooterCharacter* Soldier, float DeltaTime)
{
	using namespace MenuStage;
	if (AWeapon* Gun = Soldier->GetEqiuppedWeapon(); Gun && !bGlazed) { bGlazed = true; Glaze(Gun); }
	Left -= DeltaTime;
	UMenuHeroAnim* Anim = Soldier->GetMesh() ? Cast<UMenuHeroAnim>(Soldier->GetMesh()->GetAnimInstance()) : nullptr;
	if (Left > 0.f || Anim == nullptr) return;
	static const uint8 Order[] = { Rests, Looks, Rests, Rests, Looks };
	const float Ease = Beat < 0 ? 0.f : 0.9f;
	Beat = (Beat + 1) % UE_ARRAY_COUNT(Order);
	UAnimSequence* Clip = Clips.IsValidIndex(Order[Beat]) ? Clips[Order[Beat]].Get() : nullptr;
	if (Clip == nullptr) { Left = 1.f; return; }
	Anim->Play(Clip, Ease);
	Left = FMath::Max(Clip->GetPlayLength() / MenuHero::Pace - 0.95f, 0.5f);   // goes over into the next one before it ends
}

// ---------------------------------------------------------------- the soldier in front

void UMenuHeroAnim::Play(UAnimSequence* Next, float Seconds)
{
	Clip[0] = Clip[1];
	Time[0] = Time[1];
	Clip[1] = Next;
	Time[1] = 0.f;
	Ease = Seconds;
	Share = Clip[0] && Seconds > 0.f ? 0.f : 1.f;
}

void UMenuHeroAnim::NativeUpdateAnimation(float DeltaTime)
{
	for (int32 i = 0; i < 2; ++i) if (Clip[i]) Time[i] = FMath::Fmod(Time[i] + DeltaTime * MenuHero::Pace, FMath::Max(Clip[i]->GetPlayLength(), 0.1f));
	Share = Ease > 0.f ? FMath::Min(Share + DeltaTime / Ease, 1.f) : 1.f;
}

void FMenuHeroProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	const UMenuHeroAnim* Me = Cast<UMenuHeroAnim>(InAnimInstance);
	if (Me == nullptr) return;
	for (int32 i = 0; i < 2; ++i) { Clip[i] = Me->Clip[i]; Time[i] = Me->Time[i]; }
	Share = FMath::SmoothStep(0.f, 1.f, Me->Share);
#if !UE_BUILD_SHIPPING
	if (const float Still = MenuHero::GetTune().Still; Still >= 0.f) { Share = 1.f; Time[1] = FMath::Fmod(Still, 100.f); Clip[1] = Still < 100.f ? Me->Clip[1].Get() : Me->Clip[0].Get(); }   // 100 and more: the clip before
#endif
	AShooterCharacter* Soldier = Cast<AShooterCharacter>(Me->TryGetPawnOwner());
	const AWeapon* Gun = Soldier ? Soldier->GetEqiuppedWeapon() : nullptr;
	const USkeletalMeshSocket* Socket = Soldier && Soldier->GetMesh() ? Soldier->GetMesh()->GetSocketByName(TEXT("RightHandSocket")) : nullptr;
	bGun = Gun && Gun->GetWeaponMesh() && Socket && Gun->GetAttachParentActor() == Soldier && Gun->GetAttachParentSocketName() == TEXT("RightHandSocket");
	if (bGun) GunOnHand = Gun->GetWeaponMesh()->GetComponentTransform().GetRelativeTransform(Gun->GetActorTransform()) * Gun->GetRootComponent()->GetRelativeTransform() * Socket->GetSocketLocalTransform();
}

bool FMenuHeroProxy::Evaluate(FPoseContext& Output)
{
	if (Clip[1] == nullptr) { Output.ResetToRefPose(); return true; }
	{
		FAnimationPoseData Data(Output);
		Clip[1]->GetAnimationPose(Data, FAnimExtractContext(double(Time[1]), false));
		if (Clip[0] && Share < 1.f)
		{
			FPoseContext Before(Output), Now(Output);
			Now = Output;
			FAnimationPoseData Old(Before), New(Now);
			Clip[0]->GetAnimationPose(Old, FAnimExtractContext(double(Time[0]), false));
			FAnimationRuntime::BlendTwoPosesTogether(New, Old, Share, Data);
		}
	}
	// The clips come from a body with other toes
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (const TCHAR* Toe : { TEXT("ball_l"), TEXT("ball_r") })
	{
		const FCompactPoseBoneIndex Index = MenuHero::Find(Bones, Toe);
		if (Index.IsValid()) Output.Pose[Index] = Bones.GetRefPoseTransform(Index);
	}
	if (bGun) Hold(Output);
	return true;
}

void FMenuHeroProxy::Hold(FPoseContext& Output) const
{
	using namespace MenuHero;
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	static const FName Names[2][4] = { { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("lowerarm_twist_01_l") }, { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("lowerarm_twist_01_r") } };
	static const TCHAR* const Fingers[] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Output.Pose);
	FCompactPoseBoneIndex Index[2][3] = { { Find(Bones, Names[0][0]), Find(Bones, Names[0][1]), Find(Bones, Names[0][2]) }, { Find(Bones, Names[1][0]), Find(Bones, Names[1][1]), Find(Bones, Names[1][2]) } };
	FTransform Arm[2][3];
	for (int32 Side = 0; Side < 2; ++Side) for (int32 i = 0; i < 3; ++i)
	{
		if (!Index[Side][i].IsValid()) return;
		Arm[Side][i] = Pose.GetComponentSpaceTransform(Index[Side][i]);
	}
	const FTune Tune = GetTune();
	const FCompactPoseBoneIndex Spine = Find(Bones, TEXT("spine_03"));
	if (!Spine.IsValid()) return;
	// The gun first. It goes with his chest: breathing, turning, shifting his weight. The clip's own hands are made for another gun
	const FTransform Now = Pose.GetComponentSpaceTransform(Spine);
	const FTransform Along(FQuat::Slerp(FQuat::Identity, Now.GetRotation() * Chest.GetRotation().Inverse(), Tune.Follow));
	auto Go = [&](const FVector& P) { return Now.GetLocation() + Along.TransformVectorNoScale(P - Chest.GetLocation()); };
	const FVector Barrel = FRotator(Tune.Pitch, 90. - Tune.Yaw, 0.).Vector();
	const FVector Up = (FVector::UpVector - Barrel * Barrel.Z).GetSafeNormal(), Side0 = Barrel ^ Up;
	const double C = FMath::Cos(FMath::DegreesToRadians(Tune.Roll)), S = FMath::Sin(FMath::DegreesToRadians(Tune.Roll));
	const FVector X = Side0 * C + Up * S;
	const FQuat Lies = Along.GetRotation() * FMatrix(X, Barrel, X ^ Barrel, FVector::ZeroVector).ToQuat();
	FTransform Want[2];
	Want[1] = FTransform((Lies * GunOnHand.GetRotation().Inverse()).GetNormalized(), Go(Tune.At));
	const FTransform Gun = GunOnHand * Want[1];
	const FGrip& Left = Grips[0];
	const FQuat Round(FVector::YAxisVector, FMath::DegreesToRadians(Tune.Round));
	Want[0] = FTransform((Gun.GetRotation() * Round * Left.Turn()).GetNormalized(), Gun.TransformPosition(Forend + Round.RotateVector(Left.Place() - Forend) + FVector(0., Tune.Slide, 0.)));
	TArray<FBoneTransform> Moved;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		// Elbows hang down and a little out, swung to the side by so many degrees
		const FVector Shoulder = Arm[Side][0].GetLocation(), Line = (Want[Side].GetLocation() - Shoulder).GetSafeNormal();
		const FVector Hang = Along.TransformVectorNoScale(FVector(Side == 0 ? 0.35 : -0.35, -0.25, -1.));
		const FVector Down = (Hang - Line * (Hang | Line)).GetSafeNormal(), Aside = Line ^ Down;
		const double Out = FMath::DegreesToRadians(Tune.Elbow[Side]);
		const FVector Pole = (Shoulder + Want[Side].GetLocation()) * 0.5 + (Down * FMath::Cos(Out) + Aside * FMath::Sin(Out)) * 60.;
		AnimationCore::SolveTwoBoneIK(Arm[Side][0], Arm[Side][1], Arm[Side][2], Pole, Want[Side].GetLocation(), false, 1., 1.);
		Arm[Side][2].SetRotation(Want[Side].GetRotation());
		FQuat Swing, Roll;
		(Arm[Side][1].GetRotation().Inverse() * Want[Side].GetRotation() * Bones.GetRefPoseTransform(Index[Side][2]).GetRotation().Inverse()).ToSwingTwist(FVector::XAxisVector, Swing, Roll);
		Roll.EnforceShortestArcWith(FQuat::Identity);
		Arm[Side][1].SetRotation((Arm[Side][1].GetRotation() * FQuat::Slerp(FQuat::Identity, Roll, Tune.Forearm)).GetNormalized());
		for (int32 i = 0; i < 3; ++i) Moved.Emplace(Index[Side][i], Arm[Side][i]);
	}
	Moved.Sort(FCompareBoneTransformIndex());
	Pose.LocalBlendCSBoneTransforms(Moved, 1.f);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Pose), Output.Pose);

	for (int32 Side = 0; Side < 2; ++Side)
	{
		// The sleeve turns halfway with the hand instead of being wrung out at the wrist
		if (const FCompactPoseBoneIndex Twist = Find(Bones, Names[Side][3]); Twist.IsValid())
		{
			const FQuat Off = Output.Pose[Index[Side][2]].GetRotation() * Bones.GetRefPoseTransform(Index[Side][2]).GetRotation().Inverse();
			FQuat Swing, Roll;
			Off.ToSwingTwist(FVector::XAxisVector, Swing, Roll);
			Roll.EnforceShortestArcWith(FQuat::Identity);
			Output.Pose[Twist].SetRotation((FQuat::Slerp(FQuat::Identity, Roll, Tune.Sleeve) * Bones.GetRefPoseTransform(Twist).GetRotation()).GetNormalized());
		}
		for (int32 i = 0; i < 15; ++i)
		{
			const FCompactPoseBoneIndex Part = Find(Bones, *FString::Printf(TEXT("%s_0%d_%s"), Fingers[i / 3], i % 3 + 1, Side == 0 ? TEXT("l") : TEXT("r")));
			if (!Part.IsValid()) continue;
			const float* Q = Grips[Side].Fingers[i];
			Output.Pose[Part].SetRotation(FQuat(Q[0], Q[1], Q[2], Q[3]).GetNormalized());
		}
	}
#if !UE_BUILD_SHIPPING
	Tell(Arm[0], Arm[1], Want);
#endif
}

void AMenuActor::RunBy(AShooterCharacter* Soldier, float DeltaTime)
{
	const FVector Way = (At - From).GetSafeNormal2D();
	if (!bRuns)
	{
		Rest -= DeltaTime;
		if (Rest > 0.f) return;
		bRuns = true;
		Soldier->TeleportTo(From, Way.Rotation(), false, true);
		SetControlRotation(Way.Rotation());
	}
	Aim = Soldier->GetPawnViewLocation() + Way * 3000.f;
	Soldier->AddMovementInput(Way, 1.f);
	Soldier->SprintButtonPressed();
	// Seen only while on his way: he starts and ends outside the picture or behind something
	const bool bThere = ((At - Soldier->GetActorLocation()) | Way) < 0.f;
	const bool bShown = !bThere && Soldier->GetVelocity().Size2D() > 200.f;
	if (Soldier->IsHidden() == bShown)
	{
		Soldier->SetActorHiddenInGame(!bShown);
		if (UCombatComponent* Combat = Soldier->GetCombatComponent(); Combat && Combat->EquippedWeapon) Combat->EquippedWeapon->SetActorHiddenInGame(!bShown);
	}
	if (bThere)
	{
		bRuns = false;
		Rest = FMath::FRandRange(5.f, 12.f);
		Soldier->SprintButtonReleased();
	}
}

void AMenuActor::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	APawn* Soldier = GetPawn();
	if (Soldier == nullptr) return;
	const FRotator Want = (Aim - Soldier->GetPawnViewLocation()).Rotation();
	SetControlRotation(FMath::RInterpTo(GetControlRotation(), FRotator(Want.Pitch, Want.Yaw, 0.f), DeltaTime, 4.f));
	if (bUpdatePawn) Soldier->FaceRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f), DeltaTime);
}

// ---------------------------------------------------------------- the helicopter

AMenuHelicopter::AMenuHelicopter()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Pilot = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Pilot"));
	Tail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tail"));
	Beam = CreateDefaultSubobject<USpotLightComponent>(TEXT("Beam"));
	Beam->SetupAttachment(RootComponent);
	Beam->SetMobility(EComponentMobility::Movable);
	Beam->SetRelativeLocation(FVector(0.f, 350.f, 78.f));   // under the nose
	Beam->SetIntensityUnits(ELightUnits::Candelas);
	Beam->SetIntensity(1500.f);
	Beam->SetAttenuationRadius(6500.f);
	Beam->SetInnerConeAngle(2.f);
	Beam->SetOuterConeAngle(6.5f);
	Beam->SetLightColor(FLinearColor(0.80f, 0.90f, 1.f));
	Beam->SetVolumetricScatteringIntensity(4.f);
	Beam->SetCastShadows(false);
	Lamp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lamp"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Bright(TEXT("/Game/BluePrints/Maps/Menu/M_MN_Lamp.M_MN_Lamp"));
	Lamp->SetStaticMesh(Ball.Object);
	Lamp->SetMaterial(0, Bright.Object);
	Lamp->SetRelativeLocation(FVector(0.f, 350.f, 84.f));
	Lamp->SetRelativeScale3D(FVector(0.22f));
	Lamp->SetCastShadow(false);
	Lamp->SetupAttachment(RootComponent);
	Lamp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (UMeshComponent* Each : { (UMeshComponent*)Pilot, (UMeshComponent*)Tail })
	{
		Each->SetupAttachment(RootComponent);
		Each->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/MilitaryPolygon/Characters_Rigged_to_UE_Skeleton/SM_Chr_Pilot_Male_01.SM_Chr_Pilot_Male_01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Blades(TEXT("/Game/MilitaryPolygon/Models/SM_Veh_Helicopter_Attack_01_SM_Veh_Helicopter_Attack_01_Blades_Back.SM_Veh_Helicopter_Attack_01_SM_Veh_Helicopter_Attack_01_Blades_Back"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Clothes(TEXT("/Game/MilitaryPolygon/Textures/MaterialPolygon.MaterialPolygon"));   // the pilot comes in plain white
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Shell(TEXT("/Game/MilitaryPolygon/Models/SM_Char_Attach_Pilot_Helmet_01_SM_Char_Attach_Pilot_Helmet_01.SM_Char_Attach_Pilot_Helmet_01_SM_Char_Attach_Pilot_Helmet_01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Visor(TEXT("/Game/MilitaryPolygon/Models/SM_Char_Attach_Pilot_Helmet_01_SM_Char_Attach_Pilot_Helmet_01_Visor.SM_Char_Attach_Pilot_Helmet_01_SM_Char_Attach_Pilot_Helmet_01_Visor"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mask(TEXT("/Game/MilitaryPolygon/Models/SM_Char_Attach_Pilot_Helmet_01_SM_Char_Attach_Pilot_Helmet_01_Face.SM_Char_Attach_Pilot_Helmet_01_SM_Char_Attach_Pilot_Helmet_01_Face"));
	const TCHAR* Names[] = { TEXT("Shell"), TEXT("Visor"), TEXT("Mask") };
	UStaticMesh* Parts[] = { Shell.Object, Visor.Object, Mask.Object };
	for (int32 i = 0; i < 3; ++i)
	{
		UStaticMeshComponent* Each = CreateDefaultSubobject<UStaticMeshComponent>(Names[i]);
		Each->SetupAttachment(RootComponent);
		Each->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Each->SetStaticMesh(Parts[i]);
		Each->SetMaterial(0, Clothes.Object);
		Helmet.Add(Each);
	}
	if (Body.Succeeded()) Pilot->SetSkinnedAssetAndUpdate(Body.Object);
	Pilot->SetMaterial(0, Clothes.Object);
	if (Blades.Succeeded()) Tail->SetStaticMesh(Blades.Object);
	Tail->SetMaterial(0, Clothes.Object);
}

void AMenuHelicopter::Crew(UWorld* World)
{
	AStaticMeshActor* Body = nullptr;
	AStaticMeshActor* Rotor = nullptr;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
		if (Mesh && Mesh->GetName().EndsWith(TEXT("SM_Veh_Helicopter_Attack_01"))) Body = *It;
		else if (Mesh && Mesh->GetName().EndsWith(TEXT("Attack_01_Blades_Main"))) Rotor = *It;
	}
	if (Body == nullptr) return;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMenuHelicopter* Crew = World->SpawnActor<AMenuHelicopter>(StaticClass(), Body->GetActorTransform(), Params);   // all places below are measured from the helicopter's own
	if (Crew == nullptr) return;
	// Hangs in the air instead of being nailed to it: the rotor and the crew go with the body
	if (Body->GetRootComponent()->Mobility == EComponentMobility::Movable)
	{
		Crew->Machine = Body;
		Crew->Hover = Body->GetActorTransform();
		Crew->AttachToActor(Body, FAttachmentTransformRules::KeepWorldTransform);
		if (Rotor && Rotor->GetRootComponent()->Mobility == EComponentMobility::Movable) Rotor->AttachToActor(Body, FAttachmentTransformRules::KeepWorldTransform);
	}
	for (TActorIterator<ALight> It(World); It; ++It) if (It->ActorHasTag(TEXT("Fire")))
	{
		Crew->Fires.Add(It->GetLightComponent());
		Crew->Glow.Add(It->GetLightComponent()->Intensity);
	}
	for (TActorIterator<AActor> It(World); It; ++It) if (It->ActorHasTag(TEXT("Searched"))) Crew->Mark = It->GetActorLocation();
	Crew->Beam->SetVisibility(!Crew->Mark.IsZero());
	Crew->Lamp->SetVisibility(!Crew->Mark.IsZero());
}

void AMenuHelicopter::Point(FName Bone, FName Next, const FVector& Way)
{
	FTransform Now = Pilot->GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace);
	const FVector Is = Pilot->GetBoneTransformByName(Next, EBoneSpaces::ComponentSpace).GetLocation() - Now.GetLocation();
	Now.SetRotation(FQuat::FindBetweenVectors(Is, Way) * Now.GetRotation());
	Pilot->SetBoneTransformByName(Bone, Now, EBoneSpaces::ComponentSpace);
}

void AMenuHelicopter::BeginPlay()
{
	Super::BeginPlay();
	// Sits: thighs forward, shins down, hands on the stick. He and the helicopter both look along Y, his left is X
	FVector Seat(0.f, 298.f, 138.f);   // his hips, on the front seat. The back one: 0, 156, 163
#if !UE_BUILD_SHIPPING
	FString Try;
	if (FParse::Value(FCommandLine::Get(), TEXT("-MenuSeat="), Try, false)) Seat.InitFromString(Try);
	if (Pilot->GetSkinnedAsset()) for (int32 i = 0; i < Pilot->GetNumBones(); ++i) UE_LOG(LogTemp, Verbose, TEXT("[Pilot] %s %s"), *Pilot->GetBoneName(i).ToString(), *Pilot->GetBoneTransformByName(Pilot->GetBoneName(i), EBoneSpaces::ComponentSpace).GetLocation().ToCompactString());
#endif
	// The serious pilot, when there is one: his helmet is a single piece and sits as it does on a player
	const UClass* Class = LoadClass<AShooterCharacter>(nullptr, TEXT("/Game/BluePrints/Characters/BP_ShooterCharacter.BP_ShooterCharacter_C"));
	const AShooterCharacter* Player = Class ? Cast<AShooterCharacter>(Class->GetDefaultObject()) : nullptr;
	const FTeamLook* New = nullptr;
	if (Player && Player->Wardrobe && Player->GetHeadwear() && USoldierWardrobe::Wanted())
		for (const FNewClothes& One : Player->Wardrobe->Soldiers) if (One.Body && One.Body == Pilot->GetSkinnedAsset() && One.New.Body && One.New.Headwear) { New = &One.New; break; }
	if (New)
	{
		Pilot->SetSkinnedAssetAndUpdate(New->Body);
		Pilot->SetMaterial(0, New->Clothes);
	}
	const FVector Hips = Pilot->GetBoneTransformByName(TEXT("pelvis"), EBoneSpaces::ComponentSpace).GetLocation();
	Pilot->SetRelativeLocation(Seat - Hips);
	// The helmet is made for a head that looks straight ahead, as it does before he sits down
	const FTransform Neck = Pilot->GetBoneTransformByName(TEXT("head"), EBoneSpaces::ComponentSpace);
	for (UStaticMeshComponent* Each : Helmet)
	{
		Each->AttachToComponent(Pilot, FAttachmentTransformRules::KeepRelativeTransform, TEXT("head"));
		Each->SetRelativeTransform(FTransform(Neck.GetLocation()).GetRelativeTransform(Neck));
		if (New) Each->SetVisibility(Each == Helmet[0]);
	}
	if (New)
	{
		Helmet[0]->SetStaticMesh(New->Headwear);
		Helmet[0]->SetMaterial(0, New->Clothes);
		Helmet[0]->AttachToComponent(Pilot, FAttachmentTransformRules::KeepRelativeTransform, Player->GetHeadwear()->GetAttachSocketName());
		Helmet[0]->SetRelativeTransform(Player->GetHeadwear()->GetRelativeTransform());
	}
	for (const float Side : { 1.f, -1.f })
	{
		const TCHAR* End = Side > 0.f ? TEXT("_l") : TEXT("_r");
		auto Of = [End](const TCHAR* Bone) { return FName(FString(Bone) + End); };
		Point(Of(TEXT("thigh")), Of(TEXT("calf")), FVector(Side * 0.16f, 1.f, 0.08f));
		Point(Of(TEXT("calf")), Of(TEXT("foot")), FVector(0.f, 0.45f, -1.f));
		Point(Of(TEXT("upperarm")), Of(TEXT("lowerarm")), FVector(Side * 0.28f, 0.45f, -0.85f));
		Point(Of(TEXT("lowerarm")), Of(TEXT("hand")), FVector(Side * -0.25f, 1.f, 0.05f));
	}
	Head = Pilot->GetBoneTransformByName(TEXT("head"), EBoneSpaces::ComponentSpace).GetRotation();
}

void AMenuHelicopter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Clock = GetWorld()->GetTimeSeconds();
	if (Machine)
	{
		const FVector Drift(FMath::Sin(Clock * 0.31f) * 60.f, FMath::Sin(Clock * 0.23f + 1.f) * 90.f, FMath::Sin(Clock * 0.47f) * 28.f + FMath::Sin(Clock * 1.1f) * 5.f);
		const FRotator Tip(FMath::Sin(Clock * 0.29f) * 1.4f, FMath::Sin(Clock * 0.17f) * 5.f, FMath::Sin(Clock * 0.31f + 1.5f) * 2.6f);
		Machine->SetActorLocationAndRotation(Hover.GetLocation() + Drift, Hover.GetRotation() * Tip.Quaternion());
	}
	if (!Mark.IsZero())
	{
		const FVector Spot = Mark + FVector(FMath::Sin(Clock * 0.21f) * 700.f + FMath::Sin(Clock * 0.57f) * 160.f, FMath::Sin(Clock * 0.33f + 0.7f) * 520.f, 0.f);
		Beam->SetWorldRotation((Spot - Beam->GetComponentLocation()).Rotation());
	}
	for (int32 i = 0; i < Fires.Num(); ++i) if (Fires[i])
	{
		const float T = Clock + i * 3.7f;
		Fires[i]->SetIntensity(Glow[i] * (0.80f + 0.13f * FMath::PerlinNoise1D(T * 2.3f) + 0.26f * FMath::PerlinNoise1D(T * 7.1f) + 0.10f * FMath::PerlinNoise1D(T * 17.f)));
	}

	// The tail blades turn round their own axle, which goes sideways
	static const FVector Axle(62.f, -885.f, 302.f);
	Turned = FMath::Fmod(Turned + DeltaTime * 2300.f, 360.f);
	const FQuat Turn(FVector::ForwardVector, FMath::DegreesToRadians(Turned));
	Tail->SetRelativeLocationAndRotation(Axle - Turn.RotateVector(Axle), Turn);

	// He watches the fight below him and his instruments
	const float Now = GetWorld()->GetTimeSeconds();
	const float Yaw = FMath::Sin(Now * 0.55f) * 0.45f + FMath::Sin(Now * 1.27f) * 0.18f, Nod = 0.10f + FMath::Sin(Now * 0.8f) * 0.10f;
	FTransform Place = Pilot->GetBoneTransformByName(TEXT("head"), EBoneSpaces::ComponentSpace);
	Place.SetRotation(FQuat(FVector::UpVector, Yaw) * FQuat(FVector::ForwardVector, -Nod) * Head);
	Pilot->SetBoneTransformByName(TEXT("head"), Place, EBoneSpaces::ComponentSpace);
}
