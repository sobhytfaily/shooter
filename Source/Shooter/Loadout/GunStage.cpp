#include "GunStage.h"
#include "GunPaint.h"
#include "Camera/CameraComponent.h"
#include "Components/RectLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/SceneCapture2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Shooter/ShooterComponent/Gloves.h"
#include "Shooter/Weapon.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"

namespace GunStage
{
	const FVector Room(0., 0., 20000.);
	constexpr float Fov = 24.f;            // like a long lens: no part of the gun looks bigger than it is
	constexpr float RestYaw = 20.f, RestLean = 5.f;
	constexpr float LightsOut = 0.13f, LightsUp = 0.55f;
	constexpr float RiseTime = 0.55f;      // what comes up from below
	/** How far below its place it still is, in shares of the screen's height */
	float DownAt(float Here) { return FMath::Pow(1.f - Here, 3.f) * 0.5f; }
	constexpr float Alone = 4.f, TableTurns = 16.f;   // seconds, degrees a second

	/** Yaw: the barrel to the right and away; Lean: the top towards the camera */
	FQuat Hung(float Yaw, float Lean) { return FQuat(FVector::YAxisVector, -FMath::DegreesToRadians(Lean)) * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Yaw)); }

	// The camera looks along X, right is Y. Where the light stands, how big it is, how strong, its colour
	struct FLamp { FVector At; float Wide, High, Candela; FLinearColor Colour; };
	static const FLamp Lamps[] = {
		{ FVector(-70., -60., 130.), 200.f, 60.f, 19.f, FLinearColor(1.f, 0.95f, 0.88f) },     // the big soft one, above and in front
		{ FVector(20., 0., 105.), 240.f, 14.f, 30.f, FLinearColor(1.f, 0.98f, 0.95f) },        // a strip along the top: the long line of light on the barrel
		{ FVector(95., -120., 40.), 40.f, 150.f, 34.f, FLinearColor(1.f, 0.62f, 0.30f) },      // warm edge from behind
		{ FVector(95., 130., 25.), 40.f, 150.f, 30.f, FLinearColor(0.62f, 0.78f, 1.f) },       // cool edge from the other side
		{ FVector(-120., 40., -70.), 180.f, 60.f, 3.6f, FLinearColor(0.80f, 0.86f, 1.f) },      // a little from below, so the dark side is not a hole
	};
	// The same lamps on leather and cloth: made for metal, they would wash a black glove out to grey
	static const float OnCloth[] = { 0.42f, 0.10f, 0.34f, 0.34f, 0.8f };
	struct FView { float Yaw, Lean, Near, Pull; };   // how the gun turns for a place on it; closer; how far the place moves to the middle
	static FView ViewOf(EAttachSlot Slot)
	{
		switch (Slot)
		{
		case EAttachSlot::Optic: return { -24.f, 11.f, 1.12f, 0.3f };
		case EAttachSlot::Magnifier: return { -30.f, 14.f, 1.16f, 0.35f };
		case EAttachSlot::Muzzle: return { 36.f, 6.f, 1.14f, 0.3f };
		case EAttachSlot::Grip: return { 24.f, -7.f, 1.14f, 0.35f };
		case EAttachSlot::Bipod: return { 28.f, -5.f, 1.12f, 0.35f };
		case EAttachSlot::Side: return { 208.f, 8.f, 1.14f, 0.35f };      // the other side
		case EAttachSlot::Charm: return { 205.f, 6.f, 1.12f, 0.3f };     // it hangs there
		case EAttachSlot::Magazine: return { 22.f, -5.f, 1.06f, 0.25f };
		case EAttachSlot::Canted: return { -14.f, 16.f, 1.14f, 0.35f };
		default: return { 14.f, 16.f, 1.16f, 0.4f };
		}
	}
	static FVector WayOf(EAttachSlot Slot)   // it comes from there
	{
		switch (Slot)
		{
		case EAttachSlot::Muzzle: return FVector(0., 7., 0.);
		case EAttachSlot::Grip: case EAttachSlot::Bipod: return FVector(0., 0., -5.);
		case EAttachSlot::Side: return FVector(5., 0., 0.);
		default: return FVector(0., 0., 5.);
		}
	}
}

AGunStage* AGunStage::Raise(UWorld* World)
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World ? World->SpawnActor<AGunStage>(StaticClass(), FTransform(GunStage::Room), Params) : nullptr;
}

AGunStage::AGunStage()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Eye = CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
	Eye->SetupAttachment(RootComponent);
	Eye->SetFieldOfView(GunStage::Fov);
	Eye->SetConstraintAspectRatio(false);
	Eye->bOverrideAspectRatioAxisConstraint = true;
	Eye->AspectRatioAxisConstraint = AspectRatio_MaintainYFOV;
	Eye->AspectRatio = 16.f / 9.f;
	Eye->PostProcessBlendWeight = 1.f;
	FPostProcessSettings& Look = Eye->PostProcessSettings;
#define LOOK(Name, Value) Look.bOverride_##Name = true; Look.Name = Value
	LOOK(AutoExposureMethod, AEM_Manual);
	LOOK(AutoExposureApplyPhysicalCameraExposure, 0);
	LOOK(AutoExposureBias, 0.f);
	LOOK(BloomIntensity, 0.35f);
	LOOK(VignetteIntensity, 0.35f);
	LOOK(MotionBlurAmount, 0.f);
	LOOK(LensFlareIntensity, 0.f);
	LOOK(SceneFringeIntensity, 0.f);
	LOOK(FilmGrainIntensity, 0.f);
	LOOK(ColorSaturation, FVector4(1., 1., 1., 1.));
	LOOK(ColorContrast, FVector4(1., 1., 1., 1.));
	LOOK(ColorGamma, FVector4(1., 1., 1., 1.));
	LOOK(ColorGain, FVector4(1., 1., 1., 1.));
	LOOK(ColorOffset, FVector4(0., 0., 0., 0.));
	LOOK(SceneColorTint, FLinearColor::White);
	LOOK(ColorGradingIntensity, 0.f);
	LOOK(WhiteTemp, 6500.f);
	LOOK(DepthOfFieldFstop, 32.f);
	LOOK(DepthOfFieldFocalDistance, 0.f);
#undef LOOK

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sheet(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Game/BluePrints/HUD/Menu/M_StageBack"));
	Back = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Back"));
	Back->SetupAttachment(RootComponent);
	Back->SetStaticMesh(Sheet.Object);
	Back->SetMaterial(0, Paint.Object);
	Back->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Back->SetCastShadow(false);
	for (const GunStage::FLamp& Lamp : GunStage::Lamps)
	{
		URectLightComponent* Each = CreateDefaultSubobject<URectLightComponent>(*FString::Printf(TEXT("Lamp%d"), Lights.Num()));
		Each->SetupAttachment(RootComponent);
		Each->SetMobility(EComponentMobility::Movable);
		Each->SetRelativeLocationAndRotation(Lamp.At, (-Lamp.At).Rotation());
		Each->SetIntensityUnits(ELightUnits::Candelas);
		Each->SetSourceWidth(Lamp.Wide);
		Each->SetSourceHeight(Lamp.High);
		Each->SetBarnDoorLength(0.f);
		Each->SetLightColor(Lamp.Colour);
		Each->SetAttenuationRadius(700.f);
		Each->SetIntensity(0.f);
		Each->SetCastShadows(Lights.Num() < 2);
		Each->SetLightingChannels(false, true, false);   // reaches nothing but the gun
		Lights.Add(Each);
		Strength.Add(Lamp.Candela);
	}
	// Gloves beside a gun have a soft lamp of their own: the others stay as strong as metal needs them
	Soft = CreateDefaultSubobject<URectLightComponent>(TEXT("Soft"));
	Soft->SetupAttachment(RootComponent);
	Soft->SetMobility(EComponentMobility::Movable);
	Soft->SetRelativeLocationAndRotation(FVector(-90., -80., 110.), FVector(90., 80., -110.).Rotation());
	Soft->SetIntensityUnits(ELightUnits::Candelas);
	Soft->SetSourceWidth(200.f);
	Soft->SetSourceHeight(80.f);
	Soft->SetBarnDoorLength(0.f);
	Soft->SetLightColor(GunStage::Lamps[0].Colour);
	Soft->SetAttenuationRadius(700.f);
	Soft->SetIntensity(0.f);
	Soft->SetCastShadows(false);
	Soft->SetLightingChannels(false, false, true);
}

void AGunStage::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Gun) Gun->Destroy();
	if (Blade) Blade->Destroy();
	if (Spare) Spare->Destroy();
	for (const FExtra& Each : Extras) if (Each.Actor.IsValid()) Each.Actor->Destroy();
	for (const TPair<TWeakObjectPtr<USkyLightComponent>, float>& Each : Sky) if (Each.Key.IsValid()) Each.Key->SetIntensity(Each.Value);
	Super::EndPlay(Reason);
}

void AGunStage::BeginPlay()
{
	Super::BeginPlay();
	// The light of the sky comes through every wall. Nobody sees the menu's scene while this room is looked at
	for (TObjectIterator<USkyLightComponent> It; It; ++It)
	{
		if (It->GetWorld() != GetWorld()) continue;
		Sky.Add(*It, It->Intensity);
		It->SetIntensity(It->Intensity * 0.05f);
	}
}

void AGunStage::Show(TSubclassOf<AWeapon> Class, const FThings& Things)
{
	Next = Class;
	bNext = true;
	NextThings = Things;
	Seen.Reset();
}

void AGunStage::Present(TSubclassOf<AWeapon> Class, const FThings& Things, FName New)
{
	Next = Class;
	NextThings = Things;
	Camo = New;
	Seen.Reset();
	bFirst = false;
	Swap();
	Light = 1.f;
	Pose = GunStage::Hung(GunStage::RestYaw - 120.f, GunStage::RestLean + 10.f);
	Shift = WantShift + FVector2f(0.f, 0.16f);
	Share = WantShare;
	Near = 1.f;
	Close = 0.72f;
	Calm = 0.32f;
}

void AGunStage::Ready(TSubclassOf<AWeapon> Class, const FThings& Things, FName New)
{
	if (!IsEmpty()) return;
	if (Spare) Spare->Destroy();
	Spare = nullptr;
	SpareClass = Class;
	SpareCamo = New;
	const FName Was = Camo;
	Camo = New;
	if (Class == nullptr)
	{
		TakeKnife();
		Spare = Blade;
		SpareKnife = Knife;
		Blade = nullptr;
		Knife = FKnifeParts();
	}
	else if (AWeapon* One = GunSetup::SpawnForShow(GetWorld(), Class, GetActorLocation()))
	{
		Gun = One;
		One->Dress(Things);
		One->SetCamo(New);
		SetUpParts(Gun);
		Gun = nullptr;
		Spare = One;
	}
	Camo = Was;
	if (Spare == nullptr) return;
	Spare->SetActorLocation(GetActorLocation() - FVector(0., 0., 9000.));   // far below, not hidden: what is hidden is given to the graphics card only when it is shown, and is white for that picture
	Spare->ForEachComponent<UMeshComponent>(false, [](UMeshComponent* Each) { Each->PrecachePSOs(); });
}

void AGunStage::Clear()
{
	if (Spare) Spare->Destroy();
	Spare = nullptr;
	if (Gun) Gun->Destroy();
	if (Blade) Blade->Destroy();
	Gun = nullptr;
	Blade = nullptr;
	Next = nullptr;
	bNext = false;
	Slides.Reset();
}

void AGunStage::SetWall(UMaterialInterface* Wall)
{
	Back->SetMaterial(0, Wall);
}

void AGunStage::Swap()
{
	if (Gun) Gun->Destroy();
	if (Blade) Blade->Destroy();
	Gun = nullptr;
	Blade = nullptr;
	Slides.Reset();
	bNext = false;
	Now = NextThings;
	Come = bExtras ? 0.f : 1.f;
	Waited = 0.f;
	if (bExtras) TakeExtras(true);
	// Built before and known to the graphics card. A new one is plain white for its first moments
	const bool bReady = IsValid(Spare) && SpareClass == Next && SpareCamo == Camo;
	if (bReady) Spare->SetActorLocation(GetActorLocation());
	else if (IsValid(Spare)) Spare->Destroy();
	if (Next == nullptr)
	{
		if (bReady) { Blade = Spare; Knife = SpareKnife; }
		else TakeKnife();
	}
	else
	{
		Gun = bReady ? Cast<AWeapon>(Spare) : GunSetup::SpawnForShow(GetWorld(), Next, GetActorLocation());
		Spare = nullptr;
		Next = nullptr;
		if (Gun == nullptr || Gun->GetWeaponMesh() == nullptr || Gun->GetWeaponMesh()->GetSkeletalMeshAsset() == nullptr) return;
		Gun->Dress(Now);
		Gun->SetCamo(Camo);
		if (Gun->Paint) { Gun->Paint->bShowOff = true; if (bReady) Gun->Paint->Restart(); }
		SetUpParts(Gun);
	}
	Spare = nullptr;
	Measure();
	Middle = WantMiddle;
	Long = WantLong; High = WantHigh;
	Reset();
	Pose = GunStage::Hung(GunStage::RestYaw - (bFirst ? 70.f : 38.f), GunStage::RestLean + 4.f);   // it comes round into its place while the light goes up
	Focus = Middle;
	if (bFirst || Come <= 0.f) { Shift = WantShift; Share = WantShare; }   // it is where it belongs from the start
	bFirst = false;
}

AActor* AGunStage::SpawnHook()
{
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Hook = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(GetActorLocation()), Params);
	USceneComponent* Root = NewObject<USceneComponent>(Hook, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	Hook->SetRootComponent(Root);
	Root->RegisterComponent();
	return Hook;
}

// ---------------------------------------------------------------- what hangs beside it

void AGunStage::LayOut(const TArray<FStageExtra>& All)
{
	bExtras = All.Num() > 0;
	bExtrasGo = !bExtras;
	NextExtras = All;
}

void AGunStage::PutExtra(int32 Which, const FVector2f& Where, float Part, float Tall, float Much)
{
	if (!Extras.IsValidIndex(Which)) return;
	Extras[Which].Where = Where;
	Extras[Which].Share = Part;
	Extras[Which].Room = Tall;
	Extras[Which].Much = Much;
}

void AGunStage::TakeExtras(bool bAnew)
{
	bExtras = false;
	TArray<FExtra> Before = MoveTemp(Extras);
	Extras.Reset();
	for (const FStageExtra& What : NextExtras)
	{
		FExtra& Each = Extras.AddDefaulted_GetRef();
		const int32 Had = Before.IndexOfByPredicate([&What](const FExtra& One) { return One.What == What && One.Actor.IsValid(); });
		if (Had != INDEX_NONE)
		{
			Each = Before[Had];
			if (bAnew) Each.Here = 0.f;
			Before.RemoveAt(Had);
			continue;
		}
		if (Before.IsValidIndex(Extras.Num() - 1)) { const FExtra& Old = Before[Extras.Num() - 1]; Each.Where = Old.Where; Each.Share = Old.Share; Each.Room = Old.Room; }
		Each.What = What;
		FBox Box(ForceInit);
		if (What.Class)
		{
			AWeapon* One = GunSetup::SpawnForShow(GetWorld(), What.Class, GetActorLocation() - FVector(0., 0., 500.));
			if (One == nullptr || One->GetWeaponMesh() == nullptr || One->GetWeaponMesh()->GetSkeletalMeshAsset() == nullptr) continue;
			One->Dress(What.Things);
			One->SetCamo(What.Camo);
			if (One->Paint) One->Paint->bShowOff = true;
			SetUpParts(One);
			Each.Actor = One;
			Box = One->GetWeaponMesh()->GetSkeletalMeshAsset()->GetBounds().GetBox();
			TArray<FBox> Parts;
			for (const UWeaponAttachment* Thing : What.Things) One->GetBoxes(Thing, Parts);
			for (const FBox& Part : Parts) Box += Part;
		}
		else
		{
			AActor* Hook = SpawnHook();
			Each.Actor = Hook;
			const bool bGloves = !FGloves::PairPath(What.Camo).IsEmpty();
			auto SetUp = [Hook, bGloves](UStaticMeshComponent* Part)
			{
				Part->SetupAttachment(Hook->GetRootComponent());
				Part->SetLightingChannels(false, !bGloves, bGloves);
				Part->bForceMipStreaming = true;
				Part->SetTextureForceResidentFlag(true);
			};
			if (What.Thrown)
			{
				UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(Hook, NAME_None, RF_Transient);
				Copy->SetMobility(EComponentMobility::Movable);
				Copy->SetStaticMesh(What.Thrown->GetStaticMesh());
				for (int32 i = 0; i < What.Thrown->GetNumMaterials(); ++i) Copy->SetMaterial(i, What.Thrown->GetMaterial(i));
				Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				SetUp(Copy);
				Copy->RegisterComponent();
				if (What.Thrown->GetStaticMesh()) Box = What.Thrown->GetStaticMesh()->GetBoundingBox();
			}
			else
			{
				FName Kind, Finish;
				KnifeLook::ReadAny(What.Camo, Kind, Finish);
				Each.Knife.Take(Hook, Kind, Finish, SetUp, 0.9f);
				Each.Knife.Show(true);
				Box = Each.Knife.GetBox();
			}
		}
		if (!Box.IsValid) Box = FBox(FVector(-5.), FVector(5.));
		Each.Middle = Box.GetCenter();
		Each.Long = FMath::Max(Box.GetSize().Y, 1.);
		Each.High = FMath::Max(Box.GetSize().Z, 1.);
	}
	for (const FExtra& Each : Before) if (Each.Actor.IsValid()) Each.Actor->Destroy();
}

bool AGunStage::Unready() const
{
	auto Busy = [](const AActor* One)
	{
		if (One == nullptr) return false;
		TInlineComponentArray<UPrimitiveComponent*> Parts(One);
		for (const UPrimitiveComponent* Part : Parts) if (Part->IsRegistered() && Part->IsVisible() && Part->IsPSOPrecaching()) return true;
		return false;
	};
	if (Busy(Gun)) return true;
	for (const FExtra& Each : Extras) if (Busy(Each.Actor.Get())) return true;
	return false;
}

void AGunStage::MoveExtras(float Dt, double Tall)
{
	for (int32 i = 0; i < Extras.Num(); ++i)
	{
		FExtra& Each = Extras[i];
		AActor* Actor = Each.Actor.Get();
		if (Actor == nullptr) continue;
		Each.Here = FMath::Clamp(Each.Here + Dt / (bExtrasGo ? -0.22f : GunStage::RiseTime), 0.f, 1.f);
		Each.Lit = FMath::FInterpTo(Each.Lit, Each.Much, Dt, 10.f);
		// It takes the same room on the screen however near the camera is, so its size goes with that
		const double Size = FMath::Min(Tall * 16. / 9. * Each.Share / Each.Long, Tall * Each.Room / Each.High) * (1. + 0.05 * Each.Lit);
		const float Down = GunStage::DownAt(Each.Here);
		const FVector At = GetActorLocation() + FVector(0., (Each.Where.X - Shift.X) * Tall, (Shift.Y - Each.Where.Y - Down) * Tall);
		const FQuat Way = GunStage::Hung(GunStage::RestYaw + FMath::Sin(Clock * 0.5f + i * 1.9f) * 2.4f - 14.f * Each.Lit - 60.f * Down, GunStage::RestLean + (Each.What.Thrown ? 6.f : 0.f));
		const FTransform Place(Way, At - Way.RotateVector(Each.Middle * Size), FVector(Size));
		if (Each.Knife.Pieces.Num()) Each.Knife.Place(Place, { 0.f, 0.f });
		else Actor->SetActorTransform(Place);
	}
	if (bExtrasGo && Extras.Num() && !Extras.ContainsByPredicate([](const FExtra& Each) { return Each.Here > 0.f && Each.Actor.IsValid(); }))
	{
		for (const FExtra& Each : Extras) if (Each.Actor.IsValid()) Each.Actor->Destroy();
		Extras.Reset();
	}
}

void AGunStage::TakeKnife()
{
	if (Blade == nullptr)
	{
		Blade = SpawnHook();
		Knife = FKnifeParts();
	}
	FName Kind, Finish;
	KnifeLook::ReadAny(Camo, Kind, Finish);
	Knife.Take(Blade, Kind, Finish, [this](UStaticMeshComponent* Part)
	{
		Part->SetupAttachment(Blade->GetRootComponent());
		Part->SetLightingChannels(false, true, false);
		Part->bForceMipStreaming = true;
		Part->SetTextureForceResidentFlag(true);
	}, 0.9f);
	Knife.Show(true);
}

void AGunStage::Measure()
{
	if (Gun == nullptr)
	{
		const FBox Whole = Knife.GetBox();
		WantMiddle = FVector(0., Whole.GetCenter().Y, Whole.GetCenter().Z);
		Tallness = 1.05;
		WantHigh = FMath::Max(Whole.GetSize().Z, 8.);
		WantLong = FMath::Max(Whole.GetSize().Y, 18.) * 0.78;
		return;
	}
	FBox Box = Gun->GetWeaponMesh()->GetSkeletalMeshAsset()->GetBounds().GetBox();
	const double Bare = Box.GetSize().Z, Upright = Bare / FMath::Max(Box.GetSize().Y, 1.);
	TArray<FBox> Parts;
	for (const UWeaponAttachment* What : Now) Gun->GetBoxes(What, Parts);
	const double Z = Box.GetCenter().Z;
	for (const FBox& Each : Parts) Box += Each;
	// What hangs under it (a drum) or stands on it moves it by half, and it steps back until all of it fits
	const double Mid = FMath::Lerp(Z, Box.GetCenter().Z, 0.5);
	WantMiddle = FVector(0., Box.GetCenter().Y, Mid);
	Tallness = 1.75 * FMath::Max(Box.Max.Z - Mid, Mid - Box.Min.Z) / FMath::Max(Bare, 1.);
	Tallness = FMath::Max(Tallness, 1.05 + 0.45 * FMath::Clamp((Upright - 0.7) / 0.2, 0., 1.));   // the MAC-10 is as tall as it is long
	WantHigh = FMath::Max3(Bare, 1.75 * FMath::Max(Box.Max.Z - Mid, Mid - Box.Min.Z), 12.);
	WantLong = FMath::Max(Box.GetSize().Y, 20.);
}

void AGunStage::SetUpParts(AWeapon* Of)
{
	Of->ForEachComponent<UPrimitiveComponent>(false, [](UPrimitiveComponent* Each)
	{
		Each->SetLightingChannels(false, true, false);
		Each->SetRenderCustomDepth(false);
		Each->bForceMipStreaming = true;   // sharp from the first moment
		if (UMeshComponent* Mesh = Cast<UMeshComponent>(Each)) Mesh->SetTextureForceResidentFlag(true);
	});
}

void AGunStage::Dress(const FThings& Things)
{
	if (bNext) { NextThings = Things; return; }
	if (Gun == nullptr || Now == Things) return;
	const FThings Before = Now;
	Now = Things;
	Slides.Reset();
	Gun->Dress(Now);
	SetUpParts(Gun);
	Measure();
	for (const UWeaponAttachment* What : Now)
	{
		if (Before.Contains(What)) continue;
		const FName Tag(*FString::Printf(TEXT("Slot%d"), (int32)What->Slot));
		Gun->ForEachComponent<UStaticMeshComponent>(false, [&](UStaticMeshComponent* Part)
		{
			if (Part->ComponentHasTag(Tag)) Slides.Add({ Part, Part->GetRelativeLocation(), Part->GetRelativeLocation() + GunStage::WayOf(What->Slot), 0.f });
		});
	}
}

void AGunStage::Paint(FName New)
{
	if (Camo == New) return;
	Camo = New;
	if (bNext || IsEmpty()) return;
	if (Gun == nullptr)
	{
		FName Kind, Finish;
		KnifeLook::ReadAny(Camo, Kind, Finish);
		if (!KnifeLook::IsAlike(Kind, Knife.Knife)) { bNext = true; Next = nullptr; return; }   // another knife, and not only another paint
		TakeKnife();
	}
	else
	{
		Gun->SetCamo(Camo);
		if (Gun->Paint) { Gun->Paint->bShowOff = true; Gun->Paint->Restart(); }
	}
	Flash = 1.f;
	if (bGuided && !Seen) Reset();   // on its turntable: its side to the front again
}

void AGunStage::Warm(const TArray<UMaterialInterface*>& Paints)
{
	ToWarm = ObjectPtrWrap(Paints);
	Warming.Reset();
	Warmed = 0;
}

void AGunStage::WarmOne()
{
#if !UE_BUILD_SHIPPING
	static const bool bNever = FParse::Param(FCommandLine::Get(), TEXT("NoWarm"));   // to measure how it was
	if (bNever) return;
#endif
	if (!ToWarm.IsValidIndex(Warmed) || bNext || IsEmpty()) return;
	if (Warming.IsEmpty())
	{
		// One of each kind of mesh that hangs here, with the same settings. The shaders of a paint depend on both
		TInlineComponentArray<UMeshComponent*> Here(Gun ? static_cast<AActor*>(Gun) : Blade.Get());
		bool bSkinned = false, bStatic = false;
		for (UMeshComponent* Each : Here)
		{
			USkeletalMeshComponent* Skinned = Cast<USkeletalMeshComponent>(Each);
			UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Each);
			if (Skinned ? bSkinned || Skinned->GetSkeletalMeshAsset() == nullptr : Static == nullptr || bStatic || Static->GetStaticMesh() == nullptr || Static->ComponentHasTag(TEXT("Glass"))) continue;
			UMeshComponent* Twin = NewObject<UMeshComponent>(this, Skinned ? USkeletalMeshComponent::StaticClass() : UStaticMeshComponent::StaticClass(), NAME_None, RF_Transient);
			Twin->SetMobility(EComponentMobility::Movable);
			Twin->CastShadow = Each->CastShadow;
			Twin->bReceivesDecals = Each->bReceivesDecals;
			Twin->bRenderCustomDepth = Each->bRenderCustomDepth;
			Twin->bAffectDynamicIndirectLighting = Each->bAffectDynamicIndirectLighting;
			Twin->bAffectDistanceFieldLighting = Each->bAffectDistanceFieldLighting;
			if (Skinned) { CastChecked<USkeletalMeshComponent>(Twin)->SetSkeletalMeshAsset(Skinned->GetSkeletalMeshAsset()); bSkinned = true; }
			else { CastChecked<UStaticMeshComponent>(Twin)->SetStaticMesh(Static->GetStaticMesh()); bStatic = true; }
			Warming.Add(Twin);
		}
		if (Warming.IsEmpty()) return;
	}
	UMaterialInterface* Paint = ToWarm[Warmed++];
	if (Paint == nullptr) return;
	for (UMeshComponent* Each : Warming)
	{
		Each->OverrideMaterials.Reset();
		for (int32 i = 0; i < Each->GetNumMaterials(); ++i) Each->OverrideMaterials.Add(Paint);
		Each->PrecachePSOs();
	}
	if (Warmed >= ToWarm.Num()) { ToWarm.Reset(); Warming.Reset(); Warmed = 0; }
}

void AGunStage::LookAt(TOptional<EAttachSlot> Slot)
{
	if (Seen == Slot) return;
	Seen = Slot;
	Reset();
}

void AGunStage::Reset()
{
	bGuided = true;
	bHeld = false;
	Spin = Moved = FVector2f::ZeroVector;
	Idle = TableSpeed = 0.f;
	Table = GunStage::RestYaw;
	Near = 1.f;
}

float AGunStage::GetHeading() const
{
	const FVector Barrel = Pose.GetAxisY();
	return FMath::RadiansToDegrees(FMath::Atan2(-Barrel.X, Barrel.Y));
}

void AGunStage::Turn(const FVector2f& Degrees)
{
	Moved += Degrees;
	bGuided = false;
	Idle = 0.f;
}

void AGunStage::Zoom(float Steps, float Least, float Most)
{
	Near = FMath::Clamp(Near * FMath::Pow(1.12f, Steps), Least, Most);
	Idle = 0.f;
}

FVector AGunStage::PlaceOf(EAttachSlot Slot) const
{
	if (Gun) for (const UWeaponAttachment* On : Now)
	{
		TArray<FBox> Boxes;
		if (On && On->Slot == Slot) Gun->GetBoxes(On, Boxes);
		if (Boxes.Num()) return Boxes[0].GetCenter();
	}
	// These two sit where the gun begins, not where they are seen: the middle of the first one that fits, as if it were on
	if (Gun && (Slot == EAttachSlot::Magazine || Slot == EAttachSlot::Stock))
		for (const FAttachMount& Mount : Gun->Mounts) if (Mount.Slot == Slot) for (const FAttachFit& Fit : Mount.Fits)
		{
			TArray<FBox> Boxes;
			if (Fit.What) Gun->GetBoxes(Fit.What, Boxes);
			if (Boxes.Num() == 0) continue;
			// A long magazine or a stock that is not on reaches past the gun: the point stays on what is there
			const FBox Body = Gun->GetWeaponMesh()->GetSkeletalMeshAsset()->GetBounds().GetBox();
			return Body.ExpandBy(Body.GetSize() * -0.06).GetClosestPointTo(Boxes[0].GetCenter());
		}
	if (Gun) for (const FAttachMount& Mount : Gun->Mounts) if (Mount.Slot == Slot) return Mount.At.GetLocation();
	return Middle;
}

FVector AGunStage::PointAt(const FVector2f& Part, float Aspect, double X) const
{
	const FVector From = Eye->GetRelativeLocation();
	const double Half = FMath::Tan(FMath::DegreesToRadians(Eye->FieldOfView * 0.5)) * 9. / 16. * (X - From.X);
	return GetActorLocation() + FVector(X, From.Y + (Part.X * 2. - 1.) * Half * Aspect, From.Z - (Part.Y * 2. - 1.) * Half);
}

#if !UE_BUILD_SHIPPING
void AGunStage::TakePictures(const FString& Folder)
{
	if (Gun) Gun->SetActorHiddenInGame(true);
	AWeapon* Shown = Gun;
	ASceneCapture2D* Camera = GetWorld()->SpawnActor<ASceneCapture2D>();
	USceneCaptureComponent2D* Lens = Camera->GetCaptureComponent2D();
	Lens->ProjectionType = ECameraProjectionMode::Orthographic;
	Lens->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Lens->bCaptureEveryFrame = Lens->bCaptureOnMovement = false;
	Lens->PostProcessSettings = Eye->PostProcessSettings;
	Lens->PostProcessSettings.BloomIntensity = Lens->PostProcessSettings.VignetteIntensity = 0.f;
	Lens->PostProcessSettings.AutoExposureBias = 0.2f;   // they are shown small, on black
	Lens->PostProcessBlendWeight = 1.f;
	Lens->ShowFlags.SetAtmosphere(false);
	Lens->ShowFlags.SetFog(false);
	for (const FGunOnPage& Each : GunSetup::All())
	{
		Gun = GunSetup::SpawnForShow(GetWorld(), GunSetup::ClassOf(Each.Key), GetActorLocation());
		if (Gun == nullptr) continue;
		SetUpParts(Gun);
		FBox Box(ForceInit);
		TArray<UMeshComponent*> Parts;
		Gun->ForEachComponent<UMeshComponent>(false, [&](UMeshComponent* Part)
		{
			if (Part->bHiddenInGame || !Part->IsVisible() || !Part->IsA<UStaticMeshComponent>() && !Part->IsA<USkeletalMeshComponent>()) return;
			Parts.Add(Part);
			Box += Part->Bounds.GetBox();
			Lens->ShowOnlyComponents.Add(Part);
		});
		Gun->AddActorWorldOffset(GetActorLocation() - Box.GetCenter());   // the lamps stand round this place
		Box = FBox(ForceInit);
		for (UMeshComponent* Part : Parts) { Part->UpdateBounds(); Box += Part->Bounds.GetBox(); }
		const FVector Size = Box.GetSize();
		constexpr double Edge = 2.;   // the bounds are not where the gun ends; what is empty is cut off later
		const double Finest = FMath::Min(2000. / Size.Y, 1100. / Size.Z);
		const FIntPoint Pixels(FMath::CeilToInt(Size.Y * Finest * Edge), FMath::CeilToInt(Size.Z * Finest * Edge));
		Camera->SetActorLocationAndRotation(Box.GetCenter() - FVector(300., 0., 0.), FRotator::ZeroRotator);
		Lens->OrthoWidth = Size.Y * Edge;
		for (int32 bMask = 0; bMask < 2; ++bMask)
		{
			UMaterialInterface* Clay = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BluePrints/HUD/WeaponIcons/M_GunClay.M_GunClay"));
			if (!bMask) for (UMeshComponent* Part : Parts) for (int32 i = 0; i < Part->GetNumMaterials(); ++i)   // the same steel for all of them, a little darker from piece to piece
			{
				UMaterialInstanceDynamic* Steel = UMaterialInstanceDynamic::Create(Clay, this);
				Steel->SetVectorParameterValue(TEXT("Tone"), FLinearColor(0.60f, 0.585f, 0.56f) * (i % 3 == 0 ? 1.f : i % 3 == 1 ? 0.55f : 0.8f) * (Part == Gun->GetWeaponMesh() ? 1.f : 0.6f));
				Part->SetMaterial(i, Steel);
			}
			if (bMask) for (UMeshComponent* Part : Parts) for (int32 i = 0; i < Part->GetNumMaterials(); ++i)
			{
				UMaterialInstanceDynamic* White = UMaterialInstanceDynamic::Create(Clay, this);   // shines so much that every point of it is white
				White->SetScalarParameterValue(TEXT("Shine"), 60.f);
				Part->SetMaterial(i, White);
			}
			UTextureRenderTarget2D* Film = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
			Film->RenderTargetFormat = RTF_RGBA8_SRGB;
			Film->ClearColor = FLinearColor::Black;
			Film->InitAutoFormat(Pixels.X, Pixels.Y);
			Film->UpdateResourceImmediate(true);
			Lens->TextureTarget = Film;
			Lens->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
			for (int32 i = 0; i < 3; ++i) Lens->CaptureScene();
			UKismetRenderingLibrary::ExportRenderTarget(this, Film, Folder, FString::Printf(TEXT("%s%s.png"), Each.Key, bMask ? TEXT("_mask") : TEXT("")));
		}
		UE_LOG(LogTemp, Display, TEXT("[Guns] picture of %s, %dx%d"), Each.Key, Pixels.X, Pixels.Y);
		Lens->ShowOnlyComponents.Reset();
		Gun->Destroy();
	}
	Camera->Destroy();
	Gun = Shown;
	if (Gun) Gun->SetActorHiddenInGame(false);
}
#endif

bool AGunStage::Find(EAttachSlot Slot, FVector2f& Out) const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	FVector2D Pixel, Screen;
	if (Gun == nullptr || PC == nullptr || GetWorld()->GetGameViewport() == nullptr) return false;
	GetWorld()->GetGameViewport()->GetViewportSize(Screen);
	if (Screen.X < 1. || !UGameplayStatics::ProjectWorldToScreen(PC, Gun->GetActorTransform().TransformPosition(PlaceOf(Slot)), Pixel, true)) return false;
	Out = FVector2f(Pixel / Screen);
	return true;
}

void AGunStage::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	using namespace GunStage;
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	Clock += Dt;
	WarmOne();
#if !UE_BUILD_SHIPPING
	// Trying the light without a build: -StageLight=file, "bias n", or a line for each lamp: x y z wide high candela r g b
	static FString File;
	static const bool bTry = FParse::Value(FCommandLine::Get(), TEXT("-StageLight="), File);
	TArray<FString> Rows, Cells;
	if (bTry && Clock < 1.f && FFileHelper::LoadFileToStringArray(Rows, *File))
	{
		int32 i = 0;
		for (const FString& Row : Rows)
		{
			if (Row.ParseIntoArrayWS(Cells) == 2) { Eye->PostProcessSettings.AutoExposureBias = FCString::Atof(*Cells[1]); continue; }
			if (Cells.Num() < 9 || !Lights.IsValidIndex(i)) continue;
			auto N = [&Cells](int32 k) { return FCString::Atof(*Cells[k]); };
			const FVector At(N(0), N(1), N(2));
			Lights[i]->SetRelativeLocationAndRotation(At, (-At).Rotation());
			Lights[i]->SetSourceWidth(N(3));
			Lights[i]->SetSourceHeight(N(4));
			Lights[i]->SetLightColor(FLinearColor(N(6), N(7), N(8)));
			Strength[i++] = N(5);
		}
	}
#endif
	bool bHold = false;
	if (bNext)
	{
		Light = FMath::Max(0.f, Light - Dt / LightsOut);
		if (Light <= 0.f) Swap();
	}
	else
	{
		if (bExtras) TakeExtras(false);
		// The first time after an install a part is drawn only when its shaders are done. All come up together or none
		bHold = Come <= 0.f && Waited < 2.f && Unready();
		if (bHold) Waited += Dt;
		else
		{
			if (Come <= 0.f && Waited > 0.f) UE_LOG(LogTemp, Display, TEXT("[Stage] waited %.2f s for the shaders"), Waited);
			Light = FMath::Min(1.f, Light + Dt / LightsUp);
		}
	}
	Flash = FMath::Max(0.f, Flash - Dt / 0.35f);
	const float Glow = FMath::SmoothStep(0.f, 1.f, Light) * (1.f + 0.35f * Flash * Flash);
	Soft->SetIntensity(Extras.ContainsByPredicate([](const FExtra& Each) { return !FGloves::PairPath(Each.What.Camo).IsEmpty(); }) ? 22.f * Glow : 0.f);
	const bool bCloth = Gun == nullptr && (FGloves::Has(Camo) || Camo == FGloves::Issued);
	for (int32 i = 0; i < Lights.Num(); ++i) Lights[i]->SetIntensity(Strength[i] * (bCloth && i < UE_ARRAY_COUNT(GunStage::OnCloth) ? GunStage::OnCloth[i] : 1.f) * Glow * (i == 1 ? FMath::SmoothStep(0.3f, 1.f, Light) : 1.f));
	for (int32 i = 2; i < 4 && i < Lights.Num(); ++i)
	{
		Lights[i]->SetLightColor(FMath::Lerp(Lamps[i].Colour, RimTone, FMath::Clamp(RimMuch, 0.f, 1.f)));
		Lights[i]->SetIntensity(Lights[i]->Intensity * (1.f + RimMuch));
	}
	Shaking *= FMath::Exp(-Dt * 9.f);
	Pushed = FMath::FInterpTo(Pushed, WantPush, Dt, WantPush > Pushed ? 14.f : 8.f);
	Eye->SetFieldOfView(Fov * (1.f - 0.24f * Pushed));
	const FVector Jolt = FVector(0., FMath::PerlinNoise1D(Clock * 31.f), FMath::PerlinNoise1D(Clock * 27.f + 50.f)) * Shaking * 2.;
	if (IsEmpty())
	{
		// The case of a pack stands here (APackCase)
		const double Half = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5)), Away = 74. / (2. * Half * 0.40), Tall = 2. * Away * Half * 9. / 16.;
		Shift = WantShift;
		Eye->SetRelativeLocation(FVector(-Away, -Shift.X * Tall, Shift.Y * Tall) + Jolt);
		Back->SetRelativeLocationAndRotation(FVector(220., 0., -6.), FRotator(90., 0., 0.));
		Back->SetRelativeScale3D(FVector(14., 14., 1.));
		return;
	}
	Calm = FMath::Min(1.f, Calm + Dt * 0.35f);

	for (int32 i = Slides.Num() - 1; i >= 0; --i)
	{
		FSlide& Each = Slides[i];
		Each.Age += Dt / 0.32f;
		const float Left = FMath::Pow(1.f - FMath::Clamp(Each.Age, 0.f, 1.f), 3.f);
		if (Each.Part.IsValid()) Each.Part->SetRelativeLocation(FMath::Lerp(Each.Home, Each.From, (double)Left));
		if (Each.Age >= 1.f || !Each.Part.IsValid()) Slides.RemoveAtSwap(i);
	}

	FView View = Seen ? ViewOf(*Seen) : FView{ RestYaw, RestLean, 1.f, 0.f };
	// With a drum under it there is no room to go nearer: it would hang into the writing
	const float Drum = FMath::Clamp((Tallness - 1.05f) / 0.45f, 0.f, 1.f);
	if (Seen) { View.Near = FMath::Lerp(View.Near, 0.86f, Drum); View.Pull *= 1.f - 0.8f * Drum; }
	const float Quick = 1.f - FMath::Exp(-Dt * 6.5f * Calm);
	// Round the camera's own axes: whatever way it hangs, it follows the hand. Let go it turns on and slowly comes to rest
	FVector2f Step = Moved;
	Moved = FVector2f::ZeroVector;
	if (bHeld || !Step.IsZero()) Spin = FMath::Lerp(Spin, (Step / FMath::Max(Dt, 0.001f)).GetClampedToMaxSize(620.f), 1.f - FMath::Exp(-Dt * 22.f));
	else
	{
		Step = Spin * Dt;
		Spin *= FMath::Exp(-Dt * 2.3f);
		if (Spin.SizeSquared() < 9.f) Spin = FVector2f::ZeroVector;
	}
	if (!Step.IsZero()) Pose = (FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Step.X)) * FQuat(FVector::YAxisVector, -FMath::DegreesToRadians(Step.Y)) * Pose).GetNormalized();
	// Left alone it comes upright again and goes round by itself. At a place that is being worked on it stays as it is
	Idle = bHeld || !Spin.IsZero() ? 0.f : Idle + Dt;
	if (Idle > Alone && !Seen)
	{
		if (!bGuided) { bGuided = true; Table = GetHeading(); }
		TableSpeed = FMath::FInterpTo(TableSpeed, TableTurns, Dt, 1.2f);
		Table = FRotator::NormalizeAxis(Table + TableSpeed * Dt);
	}
	if (bGuided) Pose = FQuat::Slerp(Pose, Hung(Seen ? View.Yaw : Table, View.Lean), 1.f - FMath::Exp(-Dt * (TableSpeed > 0.f ? 2.6f : 5.2f) * Calm));
	Bank = FMath::FInterpTo(Bank, FMath::Clamp(Spin.X * 0.022f, -7.f, 7.f), Dt, 6.f);   // it leans into the turn
	Turning = FMath::FInterpTo(Turning, bHeld || Spin.SizeSquared() > 400.f ? 1.f : TableSpeed > 2.f ? 0.5f : 0.f, Dt, 5.f);
	Middle = FMath::Lerp(Middle, WantMiddle, (double)Quick);
	Long += (WantLong - Long) * Quick;
	High += (WantHigh - High) * Quick;
	Close += (Near * View.Near - Close) * Quick;
	Shift += (WantShift - Shift) * Quick;
	Share += (WantShare - Share) * Quick;
	Focus = FMath::Lerp(Focus, FMath::Lerp(Middle, Seen ? PlaceOf(*Seen) : Middle, (double)View.Pull), (double)Quick);

	// Never quite still
	const float Still = 1.f - Turning;
	const FQuat Shown = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Bank)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(FMath::Sin(Clock * 0.41f) * 0.6f * Still))
		* FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(FMath::Sin(Clock * 0.55f) * 2.2f * Still)) * Pose;
	FVector Hangs = GetActorLocation() - Shown.RotateVector(Focus);

	// A pistol is not shown as big as a rifle, but nearly
	const double Half = FMath::Tan(FMath::DegreesToRadians(Fov * 0.5));                          // of the width at 16:9
	double Fills = FMath::Max(Long * FMath::Pow(70. / FMath::Max(Long, 1.), 0.28), High * Share / Room);   // the tall ones keep off the lines under them
	Fills = FMath::Max(Fills, FMath::Abs(Pose.GetAxisY().Z) * Long * Share / 0.36);                                   // stood on end it stays on the screen
	const double Away = Fills / (2. * Half * FMath::Max(Share, 0.1f)) / Close;
	const double Tall = 2. * Away * Half * 9. / 16.;
	Eye->SetRelativeLocation(FVector(-Away, -Shift.X * Tall, Shift.Y * Tall) + Jolt);
	if (!bHold) Come = FMath::Min(1.f, Come + Dt / RiseTime);
	Hangs.Z -= DownAt(Come) * Tall;
	if (Gun) Gun->SetActorLocationAndRotation(Hangs, Shown);
	else Knife.Place(FTransform(Shown, Hangs), { 0.f, 0.f });
	MoveExtras(bHold ? 0.f : Dt, Tall);
	// The glow behind it stays behind it
	Back->SetRelativeLocationAndRotation(FVector(220., 0., -6.), FRotator(90., 0., 0.));
	Back->SetRelativeScale3D(FVector(14., 14., 1.));
}
