// Pings (middle mouse): what is under the crosshair is found here on the player's own machine and shown at once; the server
// checks it, limits how often, and tells the team. In Free for All it stays with the player.

#include "TeamPing.h"
#include "CollisionQueryParams.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ShooterPlayerController.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Flag.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/HUD/MatchHudWidget.h"
#include "Shooter/HUD/MatchIntro.h"
#include "Shooter/PickUps/PickUp.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/SmokeCloud.h"

namespace TeamPing
{
	constexpr double Reach = 60000.0;
	constexpr double ThingReach = 8000.0;   // further away nobody can tell what lies there
	// Three in four seconds. The server looks at a little less time: on the way there they can bunch up
	constexpr int32 Most = 3;
	constexpr float Within = 4.f;
	constexpr float WithinOnServer = 3.2f;

	bool TakeTurn(TArray<float>& Times, float Now, float Span)
	{
		Times.RemoveAll([Now, Span](float Each) { return Now - Each > Span || Each > Now; });
		if (Times.Num() >= Most) return false;
		Times.Add(Now);
		return true;
	}

	/** What the crosshair is on. False: nothing but sky */
	bool Find(const AShooterPlayerController& PC, AShooterCharacter& Me, FTeamPing& Ping)
	{
		UWorld* World = PC.GetWorld();
		const AShooterPlayerState* Mine = PC.GetPlayerState<AShooterPlayerState>();
		if (World == nullptr || Mine == nullptr) return false;
		FVector Eye;
		FRotator Look;
		PC.GetPlayerViewPoint(Eye, Look);
		const FVector Way = Look.Vector();
		// Over the shoulder: what stands between the camera and the player is not meant
		const FVector From = Me.IsInFirstPersonView() ? Eye : Eye + Way * FMath::Max(0.0, FVector::DotProduct(Me.GetActorLocation() - Eye, Way));

		FCollisionQueryParams Params(SCENE_QUERY_STAT(TeamPing), true, &Me);
		TArray<AActor*> Held;
		Me.GetAttachedActors(Held);
		Params.AddIgnoredActors(Held);
		TArray<AShooterCharacter*> Foes;
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			AShooterCharacter* Each = *It;
			if (Each == &Me) continue;
			const AShooterPlayerState* Theirs = Each->GetPlayerState<AShooterPlayerState>();
			// Friends and the fallen are in nobody's way. Nor is a man in smoke: a mark that stops at him in mid-air gives him away
			if (Theirs == nullptr || Each->IsElimed() || Each->IsHidden() || (PC.IsTeamMatch() && Mine->IsMateOf(Theirs)) || ASmokeCloud::Hides(World, From, Each->GetActorLocation())) Params.AddIgnoredActor(Each);
			else Foes.Add(Each);
		}
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, From, From + Way * Reach, ECC_Visibility, Params);

		// ---- an enemy, also when the crosshair is only just beside them; never one who cannot be seen ----
		AShooterCharacter* Foe = bHit ? Cast<AShooterCharacter>(Hit.GetActor()) : nullptr;
		double Closest = 1.0;
		if (Foe == nullptr) for (AShooterCharacter* Each : Foes)
		{
			const FVector Body = Each->GetActorLocation();
			const double Ahead = FVector::DotProduct(Body - From, Way);
			if (Ahead < 50.0 || Ahead > Reach) continue;
			FVector Off = From + Way * Ahead - Body;
			Off.Z = FMath::Max(0.0, FMath::Abs(Off.Z) - 70.0);
			const double Share = Off.Size() / (40.0 + FMath::Min(0.01 * Ahead, 60.0));
			FVector Spot;
			if (Share < Closest && Each->GetVisibleSpot(From, &Me, Spot, true)) { Closest = Share; Foe = Each; }
		}
		if (Foe && !ASmokeCloud::Hides(World, From, Foe->GetActorLocation()))
		{
			Ping.Kind = EPingKind::Enemy;
			Ping.Thing = Foe;
			Ping.At = Foe->GetActorLocation() + FVector(0.f, 0.f, 20.f);
			Ping.Word = TEXT("ENEMY");
			return true;
		}

		// ---- a gun or a pickup: most of them have nothing a line could hit, so the one nearest to it counts ----
		const double Far = FMath::Min(bHit ? Hit.Distance + 80.0 : ThingReach, ThingReach);
		AActor* Thing = nullptr;
		FBox Room(ForceInit);
		double Nearest = UE_BIG_NUMBER;
		auto Try = [&](AActor* Each, const FBox& Box)
		{
			const FVector Middle = Box.GetCenter();
			const double Ahead = FVector::DotProduct(Middle - From, Way);
			if (Ahead <= 0.0 || Ahead > Far) return;
			const FVector Near = From + Way * Ahead;
			const double Miss = FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(Near));
			if (Miss > 12.0 + 0.012 * Ahead) return;
			// On a rack they lie side by side: the middle decides as well
			const double Score = Miss + 0.25 * FVector::Dist(Near, Middle);
			if (Score < Nearest) { Nearest = Score; Thing = Each; Room = Box; }
		};
		for (TActorIterator<AWeapon> It(World); It; ++It)
		{
			if (!UMatchHudWidget::IsLying(*It)) continue;
			const bool bFlag = It->IsA<AFlag>() || It->GetWeaponMesh() == nullptr;
			Try(*It, bFlag ? FBox::BuildAABB(It->GetActorLocation() + FVector(0.f, 0.f, 75.f), FVector(25.f, 25.f, 75.f)) : It->GetWeaponMesh()->Bounds.GetBox());
		}
		for (TActorIterator<APickUp> It(World); It; ++It) if (UMatchHudWidget::IsLying(*It) && It->GetPickUpMesh()) Try(*It, It->GetPickUpMesh()->Bounds.GetBox());
		if (ABomb* Bomb = ABomb::Get(&PC); UMatchHudWidget::IsLying(Bomb)) Try(Bomb, FBox::BuildAABB(Bomb->GetActorLocation() + FVector(0.f, 0.f, 12.f), FVector(22.f, 22.f, 14.f)));
		if (Thing)
		{
			FHitResult Wall;
			Params.AddIgnoredActor(Thing);
			const bool bWall = World->LineTraceSingleByChannel(Wall, From, Room.GetCenter(), ECC_Visibility, Params) && FVector::DistSquared(Wall.ImpactPoint, Room.GetCenter()) > FMath::Square(45.0);
			if (!bWall)
			{
				Ping.Kind = EPingKind::Thing;
				Ping.Thing = Thing;
				Ping.At = FVector(Room.GetCenter().X, Room.GetCenter().Y, Room.Max.Z);
				Ping.Word = UMatchHudWidget::NameOf(Thing);
				return true;
			}
		}

		if (!bHit) return false;
		Ping.At = Hit.ImpactPoint;
		return true;
	}
}

bool AShooterPlayerController::CanPing() const
{
	const AShooterCharacter* Me = Cast<AShooterCharacter>(GetPawn());
	if (Me == nullptr || Me->IsElimed() || GetWorld() == nullptr) return false;
	// Held in place before a round: the best time to say where to go
	const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
	return !Me->getDisabledGameplay() || (GS && GS->Search.Phase == ESearchPhase::Prepare);
}

void AShooterPlayerController::PingPressed()
{
	AShooterCharacter* Me = Cast<AShooterCharacter>(GetPawn());
	AShooterPlayerState* Mine = GetPlayerState<AShooterPlayerState>();
	if (Me == nullptr || Mine == nullptr || !CanPing() || (IsValid(Intro) && !Intro->IsWithBody())) return;
	FTeamPing Ping;
	if (!TeamPing::Find(*this, *Me, Ping) || !TeamPing::TakeTurn(PingsSent, GetWorld()->GetTimeSeconds(), TeamPing::Within)) return;
	Ping.By = Mine;
	Ping.Id = ++PingCount;
	ShowPing(Ping);
	if (IsTeamMatch() && Mine->GetTeam() != ETeam::ET_NoTeam) ServerPing(Ping);
}

void AShooterPlayerController::ServerPing_Implementation(const FTeamPing& Ping)
{
	AShooterCharacter* Me = Cast<AShooterCharacter>(GetPawn());
	AShooterPlayerState* Mine = GetPlayerState<AShooterPlayerState>();
	if (Me == nullptr || Mine == nullptr || !CanPing() || !IsTeamMatch() || Mine->GetTeam() == ETeam::ET_NoTeam) return;
	if (Ping.At.ContainsNaN() || FVector::DistSquared(Ping.At, Me->GetActorLocation()) > FMath::Square(TeamPing::Reach * 1.1)) return;
	if (!TeamPing::TakeTurn(PingsTaken, GetWorld()->GetTimeSeconds(), TeamPing::WithinOnServer)) return;

	FTeamPing Told;
	Told.At = Ping.At;
	Told.Id = Ping.Id;
	Told.By = Mine;
	if (Ping.Kind == EPingKind::Enemy)
	{
		// Only somebody the pinger can see, from the eyes or over the shoulder. If not, it is just a place
		const AShooterCharacter* Foe = Cast<AShooterCharacter>(Ping.Thing);
		const AShooterPlayerState* Theirs = Foe ? Foe->GetPlayerState<AShooterPlayerState>() : nullptr;
		if (Theirs && Theirs != Mine && !Mine->IsMateOf(Theirs) && !Foe->IsElimed() && FVector::DistSquared(Foe->GetActorLocation(), Ping.At) < FMath::Square(500.0))
		{
			const FVector Eye = Me->GetActorLocation() + FVector(0.f, 0.f, 65.f);
			const FVector Shoulder = Eye + FRotator(0.f, GetControlRotation().Yaw, 0.f).RotateVector(FVector(0.f, 100.f, 50.f));
			FVector Spot;
			if (Foe->GetVisibleSpot(Eye, Me, Spot, true) || Foe->GetVisibleSpot(Shoulder, Me, Spot, true))
			{
				Told.Kind = EPingKind::Enemy;
				Told.Word = TEXT("ENEMY");
			}
		}
	}
	else if (Ping.Kind == EPingKind::Thing && UMatchHudWidget::IsLying(Ping.Thing) && FVector::DistSquared(Ping.Thing->GetActorLocation(), Ping.At) < FMath::Square(400.0))
	{
		Told.Kind = EPingKind::Thing;
		Told.Thing = Ping.Thing;
		Told.Word = UMatchHudWidget::NameOf(Ping.Thing);
	}

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AShooterPlayerController* Other = Cast<AShooterPlayerController>(It->Get());
		const AShooterPlayerState* State = Other ? Other->GetPlayerState<AShooterPlayerState>() : nullptr;
		if (State && State->GetTeam() == Mine->GetTeam()) Other->ClientPing(Told);
	}
}

void AShooterPlayerController::ClientPing_Implementation(const FTeamPing& Ping)
{
	if (Ping.By == nullptr) return;
	if (Ping.By.Get() == PlayerState.Get())
	{
		// The own one is on the screen already; the server may only have made less of it
		for (FTeamPing& Each : Pings)
		{
			if (Each.By != Ping.By || Each.Id != Ping.Id || Each.Kind == Ping.Kind) continue;
			Each.Kind = Ping.Kind;
			Each.Word = Ping.Word;
		}
		return;
	}
	ShowPing(Ping);
}

void AShooterPlayerController::ShowPing(const FTeamPing& Ping)
{
	if (!IsLocalController() || GetWorld() == nullptr) return;
	const float Now = GetWorld()->GetTimeSeconds();
	// One each: a new one takes the place of the old one
	Pings.RemoveAll([&](const FTeamPing& Each) { return Each.By == nullptr || Each.By == Ping.By || Each.Age(Now) > FTeamPing::Seconds; });
	FTeamPing& New = Pings.Add_GetRef(Ping);
	New.Since = Now;
	New.bOnThing = Ping.Kind == EPingKind::Thing && IsValid(Ping.Thing);
	const bool bEnemy = Ping.Kind == EPingKind::Enemy;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Cook_Tick"), bEnemy ? 0.4f : 0.28f, bEnemy ? 0.9f : 1.25f);
	UE_LOG(LogTemp, Verbose, TEXT("[Ping] kind=%d '%s' at %s own=%d"), (int32)Ping.Kind, *Ping.Word, *Ping.At.ToCompactString(), Ping.By.Get() == PlayerState.Get());
}
