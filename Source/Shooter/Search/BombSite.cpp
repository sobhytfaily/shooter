#include "BombSite.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ABombSite::ABombSite()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(1.f);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Paint = CreateDefaultSubobject<UDecalComponent>(TEXT("Paint"));
	Paint->SetupAttachment(RootComponent);
	Paint->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));   // straight down
	Paint->SortOrder = 2;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> A(TEXT("/Game/BluePrints/Search/MI_SiteA")), B(TEXT("/Game/BluePrints/Search/MI_SiteB"));
	Letters[0] = A.Object;
	Letters[1] = B.Object;
}

void ABombSite::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABombSite, Index);
	DOREPLIFETIME(ABombSite, Radius);
}

void ABombSite::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	OnRep_Look();
}

void ABombSite::OnRep_Look()
{
	Paint->SetDecalMaterial(Letters[FMath::Clamp(Index, 0, 1)]);
	// Only the ground: deeper, the letters were painted over the soldiers and the bomb standing on the site
	Paint->DecalSize = FVector(25.f, Radius * 0.5f, Radius * 0.5f);
	Paint->MarkRenderStateDirty();
}

bool ABombSite::Contains(const FVector& At) const
{
	const FVector Off = At - GetActorLocation();
	return Off.SizeSquared2D() < FMath::Square(Radius) && FMath::Abs(Off.Z) < 350.f;
}
