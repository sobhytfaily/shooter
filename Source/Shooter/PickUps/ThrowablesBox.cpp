#include "ThrowablesBox.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GrenadePickUp.h"
#include "TimerManager.h"

AThrowablesBox::AThrowablesBox()
{
	PrimaryActorTick.bCanEverTick = false;
	// The crate is part of the map; only the grenades in it are sent to the players
	bReplicates = false;
	Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
	SetRootComponent(Box);
	Lid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lid"));
	Lid->SetupAttachment(Box);
}

FTransform AThrowablesBox::SlotPlace(int32 Slot) const
{
	const float Side = (Slot - (Contents.Num() - 1) * 0.5f) * Spacing;
	return FTransform(FRotator(0.f, 35.f * Slot, 0.f), FVector(Side, 0.f, Height)) * FTransform(GetActorQuat(), GetActorLocation());
}

void AThrowablesBox::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITOR
	// While placing it in the editor: show what will lie in it
	if (GetWorld() == nullptr || GetWorld()->IsGameWorld()) return;
	for (int32 i = 0; i < Contents.Num(); ++i)
	{
		const APickUp* Thing = Contents[i] ? Contents[i]->GetDefaultObject<APickUp>() : nullptr;
		if (Thing == nullptr || Thing->GetPickUpMesh() == nullptr) continue;
		UStaticMeshComponent* Preview = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Preview->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Preview->SetStaticMesh(Thing->GetPickUpMesh()->GetStaticMesh());
		Preview->SetupAttachment(Box);
		Preview->SetUsingAbsoluteScale(true);
		Preview->SetWorldTransform(Thing->GetPickUpMesh()->GetRelativeTransform() * SlotPlace(i));
		PostCreateBlueprintComponent(Preview);
		Preview->RegisterComponent();
	}
#endif
}

void AThrowablesBox::BeginPlay()
{
	Super::BeginPlay();
	// Not HasAuthority: this actor is not replicated, so every machine has its own
	if (GetNetMode() == NM_Client) return;
	Lying.SetNum(Contents.Num());
	for (int32 i = 0; i < Contents.Num(); ++i) Fill(i);
}

void AThrowablesBox::Fill(int32 Slot)
{
	if (!Contents.IsValidIndex(Slot) || Contents[Slot] == nullptr) return;
	const FTransform Place = SlotPlace(Slot);
	APickUp* New = GetWorld()->SpawnActorDeferred<APickUp>(Contents[Slot], Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (New == nullptr) return;
	if (AGrenadePickUp* Grenade = Cast<AGrenadePickUp>(New)) Grenade->SetAmount(1);
	New->FinishSpawning(Place);
	New->OnDestroyed.AddDynamic(this, &AThrowablesBox::OnTaken);
	Lying[Slot] = New;
}

void AThrowablesBox::OnTaken(AActor* PickUp)
{
	const int32 Slot = Lying.IndexOfByKey(PickUp);
	if (Slot == INDEX_NONE || GetWorld() == nullptr || GetWorld()->bIsTearingDown) return;
	Lying[Slot] = nullptr;
	FTimerHandle Timer;
	GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &AThrowablesBox::Fill, Slot), RespawnSeconds, false);
}
