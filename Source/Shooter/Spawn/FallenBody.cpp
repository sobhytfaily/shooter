#include "FallenBody.h"
#include "Shooter/ShooterComponent/BodyGlove.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/ShooterComponent/Gloves.h"
#include "Shooter/Spawn/SpawnDrone.h"
#include "UObject/ConstructorHelpers.h"

AFallenBody::AFallenBody()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f;
	SetReplicates(false);
	Body = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	Body->SetGenerateOverlapEvents(false);
	Headwear = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Headwear"));
	Headwear->SetupAttachment(Body);
	Headwear->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Headwear->SetCanEverAffectNavigation(false);
	Headwear->SetGenerateOverlapEvents(false);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fade(TEXT("/Game/BluePrints/Spawn/M_BodyFade"));
	FadeLook = Fade.Object;
}

AFallenBody* AFallenBody::Leave(AShooterCharacter* Soldier)
{
	UWorld* World = Soldier ? Soldier->GetWorld() : nullptr;
	const USkeletalMeshComponent* From = Soldier ? Soldier->GetMesh() : nullptr;
	if (World == nullptr || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer || From == nullptr || From->GetSkeletalMeshAsset() == nullptr) return nullptr;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Around the hips: they may be far from where the soldier stood
	FTransform At = From->GetComponentTransform();
	At.SetLocation(From->GetBoneLocation(TEXT("pelvis")) - FVector(0.f, 0.f, 20.f));
	AFallenBody* New = World->SpawnActor<AFallenBody>(StaticClass(), At, Params);
	if (New == nullptr) return nullptr;
	New->SetActorTransform(At);
	New->CopyPose(*From);
	if (const UStaticMeshComponent* Hat = Soldier->GetHeadwear(); Hat && Hat->GetStaticMesh())
	{
		New->Headwear->SetStaticMesh(Hat->GetStaticMesh());
		New->Headwear->SetMaterial(0, Hat->GetMaterial(0));
		New->Headwear->SetWorldTransform(Hat->GetComponentTransform());
	}
	if (const UKnifeComponent* Hands = Soldier->GetKnife(); Hands && From->GetSkeletalMeshAsset() != Soldier->GetWholeBody()) FGloves::DressBody(New->Body, Hands->GetSeenGloves(), New->Gloves);
	return New;
}

void AFallenBody::CopyPose(const USkeletalMeshComponent& From)
{
	Body->SetSkinnedAssetAndUpdate(From.GetSkeletalMeshAsset());
	for (int32 i = 0; i < From.GetNumMaterials(); ++i) Body->SetMaterial(i, From.GetMaterial(i));
	// From where the bones really are: physics does not write the bone-to-bone numbers back
	const FReferenceSkeleton& Bones = From.GetSkeletalMeshAsset()->GetRefSkeleton();
	const TArray<FTransform>& Pose = From.GetComponentSpaceTransforms();
	if (Pose.Num() != Bones.GetNum() || Body->BoneSpaceTransforms.Num() != Pose.Num()) return;
	const FTransform Move = From.GetComponentTransform().GetRelativeTransform(Body->GetComponentTransform());
	for (int32 i = 0; i < Pose.Num(); ++i)
	{
		const int32 Parent = Bones.GetParentIndex(i);
		Body->BoneSpaceTransforms[i] = Parent == INDEX_NONE ? Pose[i] * Move : Pose[i].GetRelativeTransform(Pose[Parent]);
	}
	Body->MarkRefreshTransformDirty();
	Body->RefreshBoneTransforms();
}

void AFallenBody::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	// A new round of Search and Destroy starts on clean ground
	const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
	if (GS && GS->Search.Phase == ESearchPhase::Prepare) { Destroy(); return; }
	if (Age < LieSeconds) return;
	if (Fading.Num() == 0)
	{
		if (FadeLook == nullptr || !Body->WasRecentlyRendered(0.5f)) { Destroy(); return; }   // nobody is looking
		Age = LieSeconds;
		SetActorTickInterval(0.f);
		for (UMeshComponent* Each : { static_cast<UMeshComponent*>(Body), static_cast<UMeshComponent*>(Headwear) })
		{
			if (UMaterialInstanceDynamic* Look = ASpawnDrone::Dress(FadeLook, Each->GetMaterial(0), this)) { Each->SetMaterial(0, Look); Fading.Add(Look); }
		}
		if (Fading.Num() == 0) { Destroy(); return; }
	}
	const float Left = 1.f - (Age - LieSeconds) / FadeSeconds;
	if (Left <= 0.f) { Destroy(); return; }
	if (Left < 0.6f && Gloves.IsValid()) Gloves->DestroyComponent();
	for (UMaterialInstanceDynamic* Each : Fading) Each->SetScalarParameterValue(TEXT("Fade"), FMath::SmoothStep(0.f, 1.f, Left));
}
