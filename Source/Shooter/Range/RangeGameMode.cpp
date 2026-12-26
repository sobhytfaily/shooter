// The shooting range: one player, every gun, targets that never shoot back.

#include "RangeGameMode.h"
#include "RangeTarget.h"
#include "RangeWidget.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/GameState.h"
#include "GameFramework/PlayerStart.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/ShooterHud.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/ShotMarks.h"
#include "TimerManager.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ARangeGameMode::ARangeGameMode()
{
	bDelayedStart = false;   // straight in: no warm-up
	WarmUpTime = 0.f;
	GameStateClass = AGameState::StaticClass();   // without the match's own state the HUD has no clock and no score to show
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(TEXT("/Game/MilitaryPolygon/Characters_Rigged_to_UE_Skeleton/SM_Chr_Pilot_Male_01.SM_Chr_Pilot_Male_01"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Helmet(TEXT("/Game/BluePrints/Characters/RangePilot/SM_PilotHelmet.SM_PilotHelmet"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Arms(TEXT("/Game/BluePrints/Characters/RangePilot/SK_FP_Arms_Pilot.SK_FP_Arms_Pilot"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Black(TEXT("/Game/BluePrints/Characters/RangePilot/M_PilotBlack.M_PilotBlack"));
	PlayerLook.Body = Body.Object;
	PlayerLook.Headwear = Helmet.Object;
	PlayerLook.Arms = Arms.Object;
	PlayerLook.Clothes = Black.Object;
}

bool ARangeGameMode::Is(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World && World->GetAuthGameMode<ARangeGameMode>() != nullptr;
}

void ARangeGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	// The same soldier, controller and HUD as in a match, whatever that blueprint has set
	if (UClass* Match = LoadClass<AGameModeBase>(nullptr, TEXT("/Game/BluePrints/GameModes/BP_ShooterGameMode.BP_ShooterGameMode_C")))
	{
		const AGameModeBase* Like = Match->GetDefaultObject<AGameModeBase>();
		DefaultPawnClass = Like->DefaultPawnClass;
		PlayerControllerClass = Like->PlayerControllerClass;
		PlayerStateClass = Like->PlayerStateClass;
		HUDClass = Like->HUDClass;
	}
	Super::InitGame(MapName, Options, ErrorMessage);
}

void ARangeGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (TActorIterator<APlayerStart> Start(GetWorld()); Start) Home = Start->GetActorLocation();
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It) if (It->ActorHasTag(TEXT("SprayWall"))) Board = *It;
	UCombatComponent::OnOwnShot.AddUObject(this, &ARangeGameMode::OwnShot);
	GetWorldTimerManager().SetTimer(CareTimer, this, &ARangeGameMode::LookAfter, 0.5f, true, 0.1f);
}

void ARangeGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UCombatComponent::OnOwnShot.RemoveAll(this);
	Super::EndPlay(EndPlayReason);
}

void ARangeGameMode::OwnShot(AWeapon& Gun, const FVector& Aim, const TArray<FVector>& Ways, float SpreadDeg)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	if (Me == nullptr || PC->PlayerCameraManager == nullptr || Screen == nullptr || !URangeWidget::HasSpray(Gun)) return;
	if (Screen->Shot(Gun, PC->PlayerCameraManager->GetCameraRotation(), Aim, Ways, SpreadDeg, Me->GetRecoilMoved())) WipeBoard(Gun, Ways);
}

void ARangeGameMode::WipeBoard(const AWeapon& Gun, const TArray<FVector>& Ways)
{
	if (!Board.IsValid()) return;
	const FBox Box = Board->GetComponentsBoundingBox().ExpandBy(8.f);
	const FVector From = Gun.GetShotOrigin();
	if (!Ways.ContainsByPredicate([&](const FVector& Way) { return FMath::LineBoxIntersection(Box, From, From + Way * 10000.f, Way * 10000.f); })) return;
	// The holes belong to AShotMarks, which uses the oldest again: out of sight they wait for that
	for (TActorIterator<AShotMarks> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<UDecalComponent*> Holes(*It);
		for (UDecalComponent* Hole : Holes) if (Hole && Box.IsInside(Hole->GetComponentLocation())) Hole->SetWorldLocation(FVector(0.f, 0.f, -90000.f));
	}
}

void ARangeGameMode::Tick(float DeltaTime)
{
	AGameMode::Tick(DeltaTime);   // not the match's: it counts down to the end and to the next match
}

APawn* ARangeGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	UClass* Body = GetDefaultPawnClassForController(NewPlayer);
	AShooterCharacter* Soldier = Body && Body->IsChildOf<AShooterCharacter>()
		? GetWorld()->SpawnActorDeferred<AShooterCharacter>(Body, SpawnTransform, nullptr, GetInstigator(), ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn) : nullptr;
	if (Soldier == nullptr) return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	Soldier->SetFlags(RF_Transient);
	Soldier->bOnStage = true;   // not brought by the drone: back at the guns at once
	Soldier->OwnLook = PlayerLook;
	Soldier->FinishSpawning(SpawnTransform);
	return Soldier;
}

void ARangeGameMode::PlayerEliminated(AShooterCharacter* ElimedCharacter, AController* VictemController, AController* AttackerController)
{
	if (ElimedCharacter == nullptr || ElimedCharacter->IsElimed()) return;
	Super::PlayerEliminated(ElimedCharacter, VictemController, AttackerController);   // a target has no player state: it falls, and nothing goes to the kill feed
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC == nullptr) return;
	if (VictemController == PC)
	{
		GetWorldTimerManager().SetTimer(AgainTimer, this, &ARangeGameMode::Again, DownSeconds, false);
		return;
	}
	if (const ARangeTargetController* Mind = Cast<ARangeTargetController>(VictemController); Mind && Mind->Place.IsValid()) Mind->Place->Fell();
	if (AttackerController != PC) return;

	// As in a match: the count in the corner, and the kill beside the crosshair. Instead of a name how far it was
	if (AShooterPlayerState* Mine = PC->GetPlayerState<AShooterPlayerState>()) Mine->AddToScore(1.f);
	AShooterCharacter* Me = Cast<AShooterCharacter>(PC->GetPawn());
	AShooterHud* Hud = Cast<AShooterHud>(PC->GetHUD());
	if (Me == nullptr || Hud == nullptr) return;
	const bool bHead = ElimedCharacter->bLastHitHead;
	if (UShooterAudioSubsystem* Audio = bHead ? UShooterAudioSubsystem::Get(this) : nullptr) Audio->PlayInterface(TEXT("SW_Headshot_Kill"));
	Hud->AddKill(FString::Printf(TEXT("%d M"), FMath::RoundToInt(FVector::Dist(Me->GetActorLocation(), ElimedCharacter->GetActorLocation()) / 100.f)), bHead, false);
	Me->ShowKillMarker();
	Hud->HidePictureOf(TEXT("WBP_Kill"));   // its sound stays, as in AShooterHud::AddElimAnnouncement
}

void ARangeGameMode::RequestRespawn(ACharacter* ElimmedCharacter, AController* ElimmedController)
{
	APlayerController* PC = Cast<APlayerController>(ElimmedController);
	if (PC == nullptr) return;   // a target: its place puts up the next one
	GetWorldTimerManager().ClearTimer(AgainTimer);
	Super::RequestRespawn(ElimmedCharacter, PC);
	if (PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.35f, FLinearColor::Black, false, false);
}

void ARangeGameMode::Again()
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) RequestRespawn(Cast<ACharacter>(PC->GetPawn()), PC);
}

void ARangeGameMode::ShowHit(const AShooterCharacter& Target, AController* By, float Damage, bool bHead, float KillSeconds)
{
	const APawn* Me = By && By->IsPlayerController() ? By->GetPawn() : nullptr;
	if (Me && Screen) Screen->Hit(Target, Damage, bHead, FVector::Dist(Me->GetActorLocation(), Target.GetActorLocation()) / 100.f, KillSeconds);
}

void ARangeGameMode::LookAfter()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC == nullptr || !HasMatchStarted()) return;
	if (Screen == nullptr && PC->IsLocalController()) Screen = URangeWidget::Show(PC);

	for (TActorIterator<ARangeTargetPlace> It(GetWorld()); It; ++It) It->Check();

	// Guns put down
	const float Now = GetWorld()->GetTimeSeconds();
	for (TActorIterator<AWeapon> It(GetWorld()); It; ++It)
	{
		if (It->IsLeftBehind()) PutDown.FindOrAdd(*It, Now);
	}
	for (auto It = PutDown.CreateIterator(); It; ++It)
	{
		AWeapon* Gun = It.Key().Get();
		const bool bLies = Gun && Gun->IsLeftBehind(), bOver = Now - It.Value() > PutDownSeconds;
		if (bLies && !bOver) continue;
		It.RemoveCurrent();
		if (bLies) Gun->Destroy();
	}

	AShooterCharacter* Me = Cast<AShooterCharacter>(PC->GetPawn());
	if (GetWorldTimerManager().IsTimerActive(AgainTimer)) return;
	if (Me == nullptr || FVector::DistSquared(Me->GetActorLocation(), Home) > FMath::Square(FarAway))
	{
		Again();
		return;
	}
	if (Me->IsElimed()) return;
	// The magazine is real, what is in the pockets never runs out: always ten magazines
	if (UCombatComponent* Combat = Me->GetCombat())
	{
		if (AWeapon* Gun = Combat->GetHudEquippedWeapon()) Combat->PickUpAmmo(Gun->GetWeaponType(), Gun->GetMagCapacity() * 10 - Combat->GetHudCarriedAmmo());
		Combat->PickUpGrenades(false, 9);
		Combat->PickUpGrenades(true, 9);
	}
}
