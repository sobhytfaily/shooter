#include "MenuStage.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Game/SoldierWardrobe.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/PointLight.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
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
		if (Who.Part == Hero) Soldier->bDisableGameplay = true;   // no aiming over the clip; the left hand still holds on to the gun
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

void AMenuActor::Act(AShooterCharacter* Soldier, float DeltaTime)
{
	using namespace MenuStage;
	Left -= DeltaTime;
	UAnimInstance* Anim = Soldier->GetMesh() ? Soldier->GetMesh()->GetAnimInstance() : nullptr;
	if (Left > 0.f || Anim == nullptr) return;
	static const uint8 Order[] = { Rests, Looks, Rests, Rests, Looks };
	const float Ease = Beat < 0 ? 0.f : 0.75f;
	Beat = (Beat + 1) % UE_ARRAY_COUNT(Order);
	UAnimSequence* Clip = Clips.IsValidIndex(Order[Beat]) ? Clips[Order[Beat]].Get() : nullptr;
#if !UE_BUILD_SHIPPING
	// Trying other clips without a build: -MenuClips=/Game/A,/Game/B
	FString Try;
	TArray<FString> Names;
	if (FParse::Value(FCommandLine::Get(), TEXT("-MenuClips="), Try, false) && Try.ParseIntoArray(Names, TEXT(","))) Clip = LoadObject<UAnimSequence>(nullptr, *Names[Beat % Names.Num()]);
#endif
	if (Clip == nullptr) { Left = 1.f; return; }
	// Each clip goes over into the next one before it ends: he never snaps back into the plain pose of a match
	if (UAnimMontage* Next = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Clip, FName(TEXT("DefaultSlot")), Ease, 0.6f, 0.92f, 2))
	{
		Anim->Montage_Play(Next, 1.f);
		Left = Clip->GetPlayLength() / 0.92f - 0.05f;
#if !UE_BUILD_SHIPPING
		if (Names.Num() > 1) Left = 2.f;
#endif
	}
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
	Beam->SetRelativeLocation(FVector(0.f, 470.f, -45.f));   // under the nose
	Beam->SetIntensityUnits(ELightUnits::Candelas);
	Beam->SetIntensity(1500.f);
	Beam->SetAttenuationRadius(6500.f);
	Beam->SetInnerConeAngle(2.f);
	Beam->SetOuterConeAngle(6.5f);
	Beam->SetLightColor(FLinearColor(0.80f, 0.90f, 1.f));
	Beam->SetVolumetricScatteringIntensity(6.f);
	Beam->SetCastShadows(false);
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
