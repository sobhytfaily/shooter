#include "MenuStage.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "UObject/ConstructorHelpers.h"

namespace MenuStage
{
	enum : uint8 { Duck = 1, Sight = 2, Fire = 4, Load = 8, Look = 16 };
	struct FCast { int32 Part; ETeam Team; int32 Look; const TCHAR* Gun; FVector Feet; FVector At; };
	// Feet on the ground of StartGameMap; the camera stands at about (-13652, -2417, 110)
	static const FCast Players[] = {
		{ 0, ETeam::ET_NoTeam, 0, TEXT("BP_SniperRifle"), FVector(-13652.f, -2650.f, -39.f), FVector(-11900.f, -3050.f, 330.f) },
		{ 1, ETeam::ET_GreenTeam, 0, TEXT("BP_AssualtRifle"), FVector(-13606.f, -2733.f, -39.f), FVector(-12420.f, -3500.f, 40.f) },
		{ 2, ETeam::ET_GreyTeam, 0, TEXT("BP_AK"), FVector(-12950.f, -3500.f, -39.f), FVector(-13500.f, -2790.f, 10.f) },
		{ 2, ETeam::ET_GreyTeam, 1, TEXT("BP_AK"), FVector(-13180.f, -3700.f, -39.f), FVector(-13590.f, -2870.f, 30.f) },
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
}

bool AMenuActor::Raise(UWorld* World)
{
	using namespace MenuStage;
	UClass* Body = LoadClass<AShooterCharacter>(nullptr, TEXT("/Game/BluePrints/Characters/BP_ShooterCharacter.BP_ShooterCharacter_C"));
	if (World == nullptr || Body == nullptr) return false;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(World)) Audio->SetQuiet(World, true);
	AMenuHelicopter::Crew(World);
	for (int32 i = 0; i < UE_ARRAY_COUNT(Players); ++i)
	{
		FCast Who = Players[i];
#if !UE_BUILD_SHIPPING
		// Trying places without a build: -MenuCast=file, a line for each: x y z  x y z
		FString File;
		TArray<FString> Rows, Cells;
		if (FParse::Value(FCommandLine::Get(), TEXT("-MenuCast="), File) && FFileHelper::LoadFileToStringArray(Rows, *File) && Rows.IsValidIndex(i) && Rows[i].ParseIntoArrayWS(Cells) >= 6)
		{
			Who.Feet = FVector(FCString::Atof(*Cells[0]), FCString::Atof(*Cells[1]), FCString::Atof(*Cells[2]));
			Who.At = FVector(FCString::Atof(*Cells[3]), FCString::Atof(*Cells[4]), FCString::Atof(*Cells[5]));
		}
#endif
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
		Mind->Possess(Soldier);
		UClass* Gun = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), Who.Gun, Who.Gun));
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
	// The gun is never quite still; looking around it wanders over the street
	const float Now = GetWorld()->GetTimeSeconds() + Seed;
	const bool bLook = Beat >= 0 && (Beats[Beat].Does & Look);
	const FVector Way = (At - Soldier->GetActorLocation()).GetSafeNormal();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Way);
	const float Far = FVector::Dist(At, Soldier->GetActorLocation());
	const FVector Wander = Side * Far * (FMath::Sin(Now * 0.9f) * (bLook ? 0.42f : 0.018f)) + FVector(0.f, 0.f, Far * FMath::Sin(Now * 1.3f) * (bLook ? 0.05f : 0.01f));
	Aim = FMath::VInterpTo(Aim, At + Wander, DeltaTime, bLook ? 2.2f : 5.f);
}

void AMenuActor::UpdateControlRotation(float DeltaTime, bool bUpdatePawn)
{
	APawn* Soldier = GetPawn();
	if (Soldier == nullptr) return;
	const FRotator Want = (Aim - Soldier->GetPawnViewLocation()).Rotation();
	SetControlRotation(FMath::RInterpTo(GetControlRotation(), FRotator(Want.Pitch, Want.Yaw, 0.f), DeltaTime, 8.f));
	if (bUpdatePawn) Soldier->FaceRotation(FRotator(0.f, GetControlRotation().Yaw, 0.f), DeltaTime);
}

// ---------------------------------------------------------------- the helicopter

AMenuHelicopter::AMenuHelicopter()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Pilot = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Pilot"));
	Tail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tail"));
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
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
		if (Mesh == nullptr || !Mesh->GetName().EndsWith(TEXT("SM_Veh_Helicopter_Attack_01"))) continue;
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<AMenuHelicopter>(StaticClass(), It->GetActorTransform(), Params);   // all places below are measured from the helicopter's own
		return;
	}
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
	const FVector Hips = Pilot->GetBoneTransformByName(TEXT("pelvis"), EBoneSpaces::ComponentSpace).GetLocation();
	Pilot->SetRelativeLocation(Seat - Hips);
	// The helmet is made for a head that looks straight ahead, as it does before he sits down
	const FTransform Neck = Pilot->GetBoneTransformByName(TEXT("head"), EBoneSpaces::ComponentSpace);
	for (UStaticMeshComponent* Each : Helmet)
	{
		Each->AttachToComponent(Pilot, FAttachmentTransformRules::KeepRelativeTransform, TEXT("head"));
		Each->SetRelativeTransform(FTransform(Neck.GetLocation()).GetRelativeTransform(Neck));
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
