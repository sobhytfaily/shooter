// Fill out your copyright notice in the Description page of Project Settings.


#include "PickUp.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundCue.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
APickUp::APickUp()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	OverlapSphere = CreateDefaultSubobject<USphereComponent>(TEXT("overlapSphere"));
	OverlapSphere->SetupAttachment(RootComponent);
	OverlapSphere->SetSphereRadius(150.f);
	OverlapSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	OverlapSphere->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	OverlapSphere->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Overlap);
	PickUpMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickUp Mesh"));
	PickUpMesh->SetupAttachment(OverlapSphere);
	PickUpMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PickUpMesh->SetRenderCustomDepth(true);
	PickUpMesh->SetCustomDepthStencilValue(CUSTOM_DEPTH_PURPLE);
}

void APickUp::Destroyed()
{
	Super::Destroyed();
	if (!bTakenEarly) PlayPickSound();
}

void APickUp::PlayPickSound()
{
	if (GetWorld() == nullptr || GetWorld()->bIsTearingDown || GetNetMode() == NM_DedicatedServer) return;
	const FName Set = *FString::Printf(TEXT("Pick_%s"), GetPickSound());
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this); Audio && Audio->HasSet(Set)) Audio->PlayWorld(Set, GetActorLocation(), 0.9f, ECarry::Close);
	else if (PickUpSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, PickUpSound, GetActorLocation());
	}
}

void APickUp::TakeEarly(APawn* By)
{
	bConsumed = bTakenEarly = true;
	SetActorHiddenInGame(true);
	PlayPickSound();
	const APlayerState* State = By ? By->GetPlayerState() : nullptr;
	GetWorldTimerManager().SetTimer(GiveBackTimer, this, &APickUp::GiveBack, 1.f + (State ? State->GetPingInMilliseconds() * 0.002f : 0.f));
}

void APickUp::GiveBack()
{
	bConsumed = bTakenEarly = false;
	SetActorHiddenInGame(false);
}

void APickUp::BotTouch(AActor* Toucher)
{
	if (!HasAuthority() || bConsumed || IsActorBeingDestroyed() || Toucher == nullptr) return;
	OnSphereOverlap(OverlapSphere, Toucher, nullptr, 0, false, FHitResult());
}

void APickUp::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimer(BindOverlapTimer, this, &APickUp::BindOverlapTimerFinished, BindOverlapTime);
}

void APickUp::OnSphereOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{

}

void APickUp::BindOverlapTimerFinished()
{

	OverlapSphere->OnComponentBeginOverlap.AddDynamic(this, &APickUp::OnSphereOverlap);

	// Anyone already standing inside the sphere never gets a BeginOverlap, so check once now
	TArray<AActor*> OverlappingActors;
	OverlapSphere->GetOverlappingActors(OverlappingActors, APawn::StaticClass());
	for (AActor* OverlappingActor : OverlappingActors)
	{
		if (bConsumed || IsActorBeingDestroyed())
		{
			break;
		}
		OnSphereOverlap(OverlapSphere, OverlappingActor, nullptr, 0, false, FHitResult());
	}
}

