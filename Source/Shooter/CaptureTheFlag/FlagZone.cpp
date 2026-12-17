
#include "FlagZone.h"
#include "Components/SphereComponent.h"
#include "Shooter/Team.h"
#include "Shooter/Flag.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/CaptureTheFlagGameMode.h"

AFlagZone::AFlagZone()
{
	PrimaryActorTick.bCanEverTick = false;
	ZoneSphere = CreateDefaultSubobject<USphereComponent>(TEXT("Zone Sphere"));
	SetRootComponent(ZoneSphere);
}

void AFlagZone::BeginPlay()
{
	Super::BeginPlay();
	ZoneSphere->OnComponentBeginOverlap.AddDynamic(this, &AFlagZone::OnSphereOverlap);
}

void AFlagZone::OnSphereOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority()) return;

	AFlag* OverlapingFlag = Cast<AFlag>(OtherActor);
	if (OverlapingFlag == nullptr || OverlapingFlag->GetTeam() == Team) return;

	// Only a flag currently carried by a player of this zone's team captures (not thrown / kicked / loose flags)
	AShooterCharacter* Carrier = Cast<AShooterCharacter>(OverlapingFlag->GetOwner());
	if (Carrier == nullptr || Carrier->IsElimed() || !Carrier->IsHoldingTheFlag() || Carrier->GetTeam() != Team) return;

	ACaptureTheFlagGameMode* GameMode = GetWorld()->GetAuthGameMode<ACaptureTheFlagGameMode>();
	if (GameMode)
	{
		GameMode->FlagCaptured(OverlapingFlag, this);
		OverlapingFlag->ResetFlag();
	}
}
