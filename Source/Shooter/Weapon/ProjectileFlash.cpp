#include "ProjectileFlash.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Shooter/Weapon/SmokeCloud.h"

float AProjectileFlash::PowerAt(const UWorld* World, const FVector& At, const FVector& Eye, const FVector& Look, const AActor* Who, const AActor* Grenade)
{
	const FVector Way = At - Eye;
	const float Far = Way.Size();
	if (World == nullptr || Far > Reach) return 0.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(Flash), true, Who);
	Params.AddIgnoredActor(Grenade);
	// Soldiers are no cover from light
	for (TActorIterator<AShooterCharacter> It(World); It; ++It) Params.AddIgnoredActor(*It);
	FHitResult Wall;
	if (Far > 30.f && World->LineTraceSingleByChannel(Wall, At + FVector(0.f, 0.f, 12.f), Eye, ECC_Visibility, Params)) return 0.f;
	const float Near = 1.f - FMath::SmoothStep(500.f, Reach, Far);
	// In the middle of the view full, at the edge much less, from behind only a glimpse
	const float Facing = FVector::DotProduct(Look, Way / FMath::Max(Far, 1.f));
	const float Seen = FMath::GetMappedRangeValueClamped(FVector2f(-0.1f, 0.62f), FVector2f(0.14f, 1.f), Facing);
	// Thick smoke takes most of it, never all
	return FMath::Clamp(Near * Seen * FMath::Lerp(0.3f, 1.f, ASmokeCloud::ClearView(World, Eye, At)), 0.f, 1.f);
}

bool AProjectileFlash::Spares(const AShooterCharacter* Who) const
{
	const AShooterCharacter* Thrower = Cast<AShooterCharacter>(GetInstigator());
	if (Who == nullptr || Thrower == nullptr || Who == Thrower) return false;
	const AShooterPlayerState* Theirs = Thrower->GetPlayerState<AShooterPlayerState>();
	const AShooterPlayerState* Own = Who->GetPlayerState<AShooterPlayerState>();
	return Theirs && Own && Own->GetTeam() != ETeam::ET_NoTeam && Own->GetTeam() == Theirs->GetTeam();
}

void AProjectileFlash::Destroyed()
{
	UWorld* World = GetWorld();
	const FVector At = GetActorLocation();
	if (World && !World->bIsTearingDown)
	{
		if (HasAuthority())
		{
			UAISense_Hearing::ReportNoiseEvent(this, At, 1.f, GetInstigator(), 0.f, TEXT("Explosion"));
			for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			{
				AShooterAIController* Bot = Cast<AShooterAIController>(It->GetController());
				if (Bot && !It->IsElimed() && *It != GetInstigator() && !Spares(*It)) Bot->Dazzle(PowerAt(World, At, It->GetPawnViewLocation(), It->GetControlRotation().Vector(), *It, this));
			}
		}
		if (GetNetMode() != NM_DedicatedServer)
		{
			World->SpawnActor<AFlashPop>(AFlashPop::StaticClass(), FTransform(At + FVector(0.f, 0.f, 10.f)));
			UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
			if (Audio && Audio->HasSet(TEXT("Blast_Flash"))) Audio->PlayWorld(TEXT("Blast_Flash"), At + FVector(0.f, 0.f, 60.f), 1.5f, ECarry::Blast);
			else if (USoundBase* Bang = LoadObject<USoundBase>(nullptr, TEXT("/Game/Sound/Interface/SW_Flash_Bang.SW_Flash_Bang")))
			{
				USoundAttenuation* Carry = NewObject<USoundAttenuation>(GetTransientPackage());
				Carry->Attenuation.AttenuationShapeExtents = FVector(500.f);
				Carry->Attenuation.FalloffDistance = 6500.f;
				Carry->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
				UGameplayStatics::PlaySoundAtLocation(World, Bang, At, 1.f, FMath::FRandRange(0.96f, 1.04f), 0.f, Carry);
			}
			if (AShooterPlayerController* PC = Cast<AShooterPlayerController>(World->GetFirstPlayerController()))
			{
				// Alive: the own eyes. Out of the round: the helmet camera sees what its soldier sees
				const AShooterCharacter* Who = Cast<AShooterCharacter>(PC->GetPawn());
				if (Who == nullptr || Who->IsElimed()) Who = PC->GetWatched();
				if (Who && !Who->IsElimed() && !Spares(Who)) PC->Dazzle(PowerAt(World, At, Who->GetPawnViewLocation(), Who->GetBaseAimRotation().Vector(), Who, this));
			}
		}
	}
	AActor::Destroyed();   // no smoke, no damage
}

AFlashPop::AFlashPop()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(false);
	Ball = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ball"));
	RootComponent = Ball;
	Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ball->SetCanEverAffectNavigation(false);
	Ball->SetCastShadow(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Ball);
	Light->SetAttenuationRadius(2600.f);
	Light->SetCastShadows(true);
	Light->SetLightColor(FLinearColor(1.f, 0.97f, 0.9f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/BluePrints/Spawn/M_FlashPop"));
	if (Sphere.Succeeded()) Ball->SetStaticMesh(Sphere.Object);
	Look = Mat.Object;
}

void AFlashPop::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Copy == nullptr) Copy = Ball->CreateDynamicMaterialInstance(0, Look);
	constexpr float Life = 0.22f;
	const float T = Age / Life;
	if (T >= 1.f) { Destroy(); return; }
	const float Left = FMath::Square(1.f - T);
	Ball->SetWorldScale3D(FVector(0.5f + 1.9f * FMath::Sqrt(T)));
	if (Copy) Copy->SetScalarParameterValue(TEXT("Strength"), Left);
	Light->SetIntensity(120000.f * Left);
	Age += DeltaTime;
}
