#include "PackShapes.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Shooter/ShooterComponent/Gloves.h"

namespace PackShapes
{
	constexpr float Upright = 90.f;
	constexpr double Cell = 100.;   // each of the two has a square of this size, side by side
}

APackShapes::APackShapes()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Plain(TEXT("/Game/BluePrints/Weapon/Camos/Pack/M_Pack_Shape"));
	White = Plain.Object;
	Lens = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Lens"));
	Lens->SetupAttachment(RootComponent);
	Lens->SetRelativeLocation(FVector(-300., 0., 0.));
	Lens->ProjectionType = ECameraProjectionMode::Orthographic;
	Lens->OrthoWidth = PackShapes::Cell * 2.;
	Lens->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Lens->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDRNoAlpha;
	Lens->bCaptureEveryFrame = Lens->bCaptureOnMovement = false;
	Lens->ShowFlags.SetPostProcessing(false);
	Lens->ShowFlags.SetLighting(false);
	Lens->ShowFlags.SetFog(false);
	Lens->ShowFlags.SetAtmosphere(false);
	Lens->ShowFlags.SetTemporalAA(false);
	Lens->ShowFlags.SetMotionBlur(false);
}

void APackShapes::BeginPlay()
{
	Super::BeginPlay();
	Film = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
	Film->RenderTargetFormat = RTF_RGBA16f;
	Film->ClearColor = FLinearColor::Black;
	Film->InitAutoFormat(2048, 1024);
	Film->UpdateResourceImmediate(true);
	Lens->TextureTarget = Film;
	TArray<FName> All;
	for (const FKnifeShape& Shape : KnifeLook::All()) All.Add(Shape.Key);
	for (int32 Cut = 0; Cut < FGloves::NumShapes; ++Cut) All.Add(FGloves::All().FindByPredicate([Cut](const FGloves::FLook& Each) { return Each.Shape == Cut; })->Key);
	for (const FName Key : All)
	{
		FKnifeParts& Knife = Knives.AddDefaulted_GetRef();
		Knife.Take(this, Key, NAME_None, [this](UStaticMeshComponent* Part)
		{
			Part->SetupAttachment(RootComponent);
			Part->SetCastShadow(false);
			Part->SetLightingChannels(false, false, true);
			Part->bAffectDistanceFieldLighting = false;   // only a shadow: entering it into the room's light cost 14 ms each time one came up
			Part->bAffectDynamicIndirectLighting = false;
		});
		for (const TWeakObjectPtr<UStaticMeshComponent>& Part : Knife.Pieces) if (Part.IsValid()) for (int32 i = 0; i < Part->GetNumMaterials(); ++i) Part->SetMaterial(i, White);
		Boxes.Add(Knife.GetBox());
		Knife.Show(false);
	}
}

void APackShapes::SetWall(UMaterialInstanceDynamic* New)
{
	Wall = New;
	if (Wall) Wall->SetTextureParameterValue(TEXT("Shapes"), Film);
}

void APackShapes::Next(float Over)
{
	if (Bag.Num() == 0)
	{
		const int32 Last = Sides[Now].Which;
		for (int32 i = 0; i < Knives.Num(); ++i) Bag.Insert(i, FMath::RandRange(0, Bag.Num()));
		if (Bag.Num() > 1 && Bag.Last() == Last) Bag.Swap(0, Bag.Num() - 1);
	}
	if (Bag.Num() == 0) return;
	Now = 1 - Now;
	FSide& Side = Sides[Now];
	if (Knives.IsValidIndex(Side.Which)) Knives[Side.Which].Show(false);
	const float Way = -Sides[1 - Now].Way;
	Side = FSide();
	Side.Which = Bag.Pop();
	Side.Way = Way;
	Side.Tilt = Way * FMath::FRandRange(53.f, 62.f);   // the wall lies on its side: seen from the front it leans a good 30 degrees
	if (FGloves::Has(Knives[Side.Which].Knife)) Side.Tilt = PackShapes::Upright + FMath::FRandRange(-9.f, 9.f);   // fingers up
	Knives[Side.Which].Show(true);
	Pace = 1.f / FMath::Max(Over, 0.01f);
	bOn = true;
}

void APackShapes::Off(float Over)
{
	Pace = 1.f / FMath::Max(Over, 0.01f);
	bOn = false;
}

void APackShapes::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	Lens->ShowOnlyComponents.Reset();
	for (int32 i = 0; i < 2; ++i)
	{
		FSide& Side = Sides[i];
		if (!Knives.IsValidIndex(Side.Which)) continue;
		Side.Age += Dt;
		Side.Much = FMath::Clamp(Side.Much + (bOn && i == Now ? Dt : -Dt) * Pace, 0.f, 1.f);
		FKnifeParts& Knife = Knives[Side.Which];
		if (Side.Much <= 0.f && !(bOn && i == Now)) { Knife.Show(false); Side.Which = INDEX_NONE; continue; }
		// It turns past the side it is known from, slower the longer it is there, and comes a little closer
		const float Turn = Side.Way * (-46.f + 62.f * (1.f - FMath::Exp(-Side.Age * 1.5f)));
		const FQuat Pose = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Side.Tilt)) * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Turn)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Side.Way * -14.f));
		const double Size = PackShapes::Cell * (FGloves::Has(Knife.Knife) ? 0.74 : 0.90) / FMath::Max(Boxes[Side.Which].GetSize().Y, 1.) * (0.93 + 0.07 * (1. - FMath::Exp(-Side.Age * 1.2)));
		const FVector At = GetActorLocation() + FVector(0., PackShapes::Cell * (i ? 0.5 : -0.5), 0.) - Pose.RotateVector(Boxes[Side.Which].GetCenter() * Size);
		Knife.Place(FTransform(Pose, At, FVector(Size)), { 0.f, 0.f });
		for (const TWeakObjectPtr<UStaticMeshComponent>& Part : Knife.Pieces) if (Part.IsValid()) Lens->ShowOnlyComponents.Add(Part.Get());
	}
	if (Lens->ShowOnlyComponents.Num()) Lens->CaptureScene();
	if (Wall) for (int32 i = 0; i < 2; ++i) Wall->SetScalarParameterValue(i ? TEXT("ShapeB") : TEXT("ShapeA"), Sides[i].Which == INDEX_NONE ? 0.f : FMath::SmoothStep(0.f, 1.f, Sides[i].Much));
}
