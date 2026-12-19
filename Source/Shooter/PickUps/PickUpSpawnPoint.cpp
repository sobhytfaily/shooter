
#include "PickUpSpawnPoint.h"
#include "PickUp.h"
#include "Components/StaticMeshComponent.h"

APickUpSpawnPoint::APickUpSpawnPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
}

void APickUpSpawnPoint::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITOR
	// While placing it in the editor: show the thing that will lie here. Made now and not in the constructor, where the
	// Blueprint's root does not exist yet and this would take its place
	const APickUp* Thing = PickUpClasses.Num() > 0 && PickUpClasses[0] ? PickUpClasses[0]->GetDefaultObject<APickUp>() : nullptr;
	if (GetWorld() == nullptr || GetWorld()->IsGameWorld() || RootComponent == nullptr || Thing == nullptr || Thing->GetPickUpMesh() == nullptr) return;
	UStaticMeshComponent* Preview = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Preview->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	Preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Preview->SetStaticMesh(Thing->GetPickUpMesh()->GetStaticMesh());
	Preview->SetRelativeTransform(Thing->GetPickUpMesh()->GetRelativeTransform());
	Preview->SetupAttachment(RootComponent);
	PostCreateBlueprintComponent(Preview);
	Preview->RegisterComponent();
#endif
}

void APickUpSpawnPoint::BeginPlay()
{
	Super::BeginPlay();
	if (bReadyAtStart && HasAuthority()) GetWorldTimerManager().SetTimer(SpawnPickUpTimer, this, &APickUpSpawnPoint::SpawnPickUpTimerFinished, FMath::FRandRange(0.5f, 1.5f));
	else StartPickUpTimer((AActor*)nullptr);
}

void APickUpSpawnPoint::SpawnPickUpTimerFinished()
{
	if (HasAuthority())
	{
		SpawnPickUp();
	}
}
void APickUpSpawnPoint::StartPickUpTimer(AActor* DestroyedActor)
{
	const float SpawnTime = FMath::FRandRange(SpawnPickUpTimeMin, SpawnPickUpTimeMax);
	GetWorldTimerManager().SetTimer(SpawnPickUpTimer,
		this,
		&APickUpSpawnPoint::SpawnPickUpTimerFinished,
		SpawnTime);
}
void APickUpSpawnPoint::SpawnPickUp()
{
	int32 numPickUpClasses = PickUpClasses.Num();
	if (numPickUpClasses > 0)
	{
		int32 selection = FMath::RandRange(0, numPickUpClasses - 1);
		SpawnedPickUp = GetWorld()->SpawnActor<APickUp>(PickUpClasses[selection], GetActorTransform());
		if (HasAuthority() && SpawnedPickUp)
		{
			SpawnedPickUp->OnDestroyed.AddDynamic(this, &APickUpSpawnPoint::StartPickUpTimer);
			return;
		}
	}
	// Spawn failed or nothing configured: retry later so the spawn point never dies
	StartPickUpTimer((AActor*)nullptr);
}

