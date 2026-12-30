#include "BotSightsTest.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotBrainComponent.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon/Projectile.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogBotSights, Display, All);

namespace BotSightsTesting
{
	const TCHAR* Guns[] = { TEXT("BP_AK"), TEXT("BP_AssualtRifle"), TEXT("BP_LMG"), TEXT("BP_SMG"), TEXT("BP_shotgun"), TEXT("BP_SniperRifle"), TEXT("BP_Glock"), TEXT("BP_Pistol"), TEXT("BP_RocketLuncher"), TEXT("BP_GranadeLuncher"), TEXT("BP_DesertEagle"), TEXT("BP_Dragunov") };

	float Of(const TArray<FString>& A, int32 I) { return A.IsValidIndex(I) ? FCString::Atof(*A[I]) : 0.f; }

	AShooterCharacter* Me(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	}

	/** A block to stand on, its top at that point */
	void Block(UWorld* World, const FVector& Top, float Slope)
	{
		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Top, FRotator(Slope, 0.f, 0.f));
		if (Actor == nullptr) return;
		Actor->SetMobility(EComponentMobility::Movable);
		Actor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Actor->SetActorScale3D(FVector(3.f, 2.f, 0.5f));
		Actor->SetActorLocation(Top - Actor->GetActorUpVector() * 25.f);
	}

	FString Spread(TArray<float> Values)
	{
		if (Values.Num() == 0) return TEXT("-");
		Values.Sort();
		return FString::Printf(TEXT("%.2f/%.2f/%.2f (%d)"), Values[0], Values[Values.Num() / 2], Values.Last(), Values.Num());
	}

#if !UE_BUILD_SHIPPING
	FAutoConsoleCommandWithWorldAndArgs PoseCommand(TEXT("bot.Pose"), TEXT("Test: poses bots. See BotSightsTest.h"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (UBotSightsTest* Test = World ? World->GetSubsystem<UBotSightsTest>() : nullptr) Test->Pose(A);
	}));
	FAutoConsoleCommandWithWorldAndArgs StatsCommand(TEXT("bot.Stats"), TEXT("Test: start | print, how bots aim and hit. See BotSightsTest.h"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (UBotSightsTest* Test = World ? World->GetSubsystem<UBotSightsTest>() : nullptr) Test->Stats(A);
	}));
	FAutoConsoleCommandWithWorldAndArgs LooksCommand(TEXT("bot.Looks"), TEXT("Test: start | print, where bots look. See BotSightsTest.h"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (UBotSightsTest* Test = World ? World->GetSubsystem<UBotSightsTest>() : nullptr) Test->Looks(A);
	}));
#endif
}

bool UBotSightsTest::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	FString File;
	return World && World->IsGameWorld() && FParse::Value(FCommandLine::Get(), TEXT("Playtest="), File) && Super::ShouldCreateSubsystem(Outer);
#endif
}

TStatId UBotSightsTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBotSightsTest, STATGROUP_Tickables);
}

void UBotSightsTest::Take(AShooterCharacter* Bot, const FVector& Offset, float Height, float Slope)
{
	const AShooterCharacter* Me = BotSightsTesting::Me(GetWorld());
	if (Me == nullptr || Bot == nullptr) return;
	if (AController* Mind = Bot->GetController())
	{
		Mind->StopMovement();
		Mind->SetActorTickEnabled(false);
		for (UActorComponent* Part : Mind->GetComponents()) if (Part) Part->SetComponentTickEnabled(false);
	}
	FVector At = Me->GetActorLocation() + Offset;
	FHitResult Ground;
	FCollisionQueryParams Params(NAME_None, false, Me);
	Params.AddIgnoredActor(Bot);
	if (GetWorld()->LineTraceSingleByChannel(Ground, At + FVector(0.f, 0.f, 250.f), At - FVector(0.f, 0.f, 6000.f), ECC_Visibility, Params)) At.Z = Ground.ImpactPoint.Z;
	At.Z += Height;
	if (Height != 0.f || Slope != 0.f) BotSightsTesting::Block(GetWorld(), At, Slope);
	Bot->TeleportTo(At + FVector(0.f, 0.f, 100.f), FRotator(0.f, 180.f, 0.f));
	FPosed New;
	New.Bot = Bot;
	New.From = At;
	Posed.Add(New);
}

void UBotSightsTest::Arm(AShooterCharacter* Bot, const FString& Name)
{
	UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *Name, *Name));
	if (Bot == nullptr || Class == nullptr || Bot->GetCombatComponent() == nullptr) return;
	Bot->DropOrDestroyWeapons();
	if (AWeapon* Gun = GetWorld()->SpawnActor<AWeapon>(Class, Bot->GetActorTransform())) Bot->GetCombatComponent()->EquipWeapon(Gun);
}

void UBotSightsTest::Pose(const TArray<FString>& A)
{
	using namespace BotSightsTesting;
	AShooterCharacter* Mine = Me(GetWorld());
	if (Mine == nullptr || !Mine->HasAuthority() || A.Num() == 0) return;
	const FString& What = A[0];
	auto IsPosed = [this](const AShooterCharacter* Bot) { return Posed.ContainsByPredicate([Bot](const FPosed& Each) { return Each.Bot == Bot; }); };
	if (What == TEXT("take") || What == TEXT("row"))
	{
		TArray<AShooterCharacter*> Free;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (!It->IsPlayerControlled() && It->GetController() && !It->IsElimed() && !IsPosed(*It)) Free.Add(*It);
		if (What == TEXT("take") && Free.Num() > 0) Take(Free[0], FVector(Of(A, 1), Of(A, 2), 0.f), Of(A, 3), Of(A, 4));
		if (What == TEXT("row"))
		{
			const int32 Num = FMath::Min(Free.Num(), (int32)UE_ARRAY_COUNT(Guns));
			for (int32 i = 0; i < Num; ++i)
			{
				const float Aside = (i - (Num - 1) * 0.5f) * Of(A, 2);
				Take(Free[i], Of(A, 3) > 0.f ? FVector(Of(A, 1) + Aside, 0.f, 0.f) : FVector(Of(A, 1), Aside, 0.f), 0.f, 0.f);
				Arm(Free[i], Guns[(i + (int32)Of(A, 4)) % UE_ARRAY_COUNT(Guns)]);
			}
			UE_LOG(LogBotSights, Display, TEXT("[POSE] row of %d"), Num);
		}
		return;
	}
	if (What == TEXT("lift"))
	{
		const FVector Top = Mine->GetActorLocation() + FVector(0.f, 0.f, Of(A, 1));
		Block(GetWorld(), Top, 0.f);
		Mine->TeleportTo(Top + FVector(0.f, 0.f, 100.f), Mine->GetActorRotation());
		return;
	}
	if (What == TEXT("free")) { Posed.Reset(); return; }
	if (What == TEXT("run")) { bRun = Of(A, 1) > 0.f; }
	if (What == TEXT("look")) { bLookAtMe = A.Num() < 3; bLookAtOther = bLookAtMe && A.Num() > 1 && A[1] == TEXT("other"); LookTo = FRotator(Of(A, 1), Of(A, 2), 0.f); }
	if (What == TEXT("log")) { LogPose(A.Num() > 1 ? A[1] : FString()); return; }
	for (const FPosed& Each : Posed)
	{
		AShooterCharacter* Bot = Each.Bot.Get();
		if (Bot == nullptr || Bot->IsElimed() || Bot->GetCombatComponent() == nullptr) continue;
		if (What == TEXT("gun") && A.Num() > 1) Arm(Bot, A[1]);
		else if (What == TEXT("aim")) Bot->SetBotAiming(Of(A, 1) > 0.f);
		else if (What == TEXT("crouch")) { if (Of(A, 1) > 0.f) Bot->Crouch(); else Bot->UnCrouch(); }
		else if (What == TEXT("fire")) Bot->GetCombatComponent()->FireButtonPressed(Of(A, 1) > 0.f);
		else if (What == TEXT("reload")) Bot->GetCombatComponent()->Reload();
		else if (What == TEXT("run")) Bot->SetBotSprint(bRun);
	}
}

void UBotSightsTest::LogPose(const FString& Text)
{
	const AShooterCharacter* Mine = BotSightsTesting::Me(GetWorld());
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const AWeapon* Gun = It->GetEqiuppedWeapon();
		const USkeletalMeshComponent* Body = It->GetMesh();
		if (*It == Mine || Gun == nullptr || Gun->GetWeaponMesh() == nullptr || Body == nullptr || Body->GetSkeletalMeshAsset() == nullptr || (Posed.Num() > 0 && !Posed.ContainsByPredicate([&It](const FPosed& Each) { return Each.Bot == *It; }))) continue;
		auto Angle = [](const FVector& From, const FVector& To) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(From.GetSafeNormal() | To.GetSafeNormal(), -1., 1.))); };
		// How far a joint is turned away from the skeleton's own pose
		auto Bent = [Body](const TCHAR* Bone)
		{
			const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
			const int32 Index = Skeleton.FindBoneIndex(Bone);
			return Index == INDEX_NONE ? -1.f : FMath::RadiansToDegrees((float)Skeleton.GetRefBonePose()[Index].GetRotation().AngularDistance(Body->GetSocketTransform(Bone, RTS_ParentBoneSpace).GetRotation()));
		};
		auto Elbow = [Body, &Angle](const TCHAR* Upper, const TCHAR* Lower, const TCHAR* Hand)
		{
			const FVector Middle = Body->GetBoneLocation(Lower);
			return Angle(Body->GetBoneLocation(Upper) - Middle, Body->GetBoneLocation(Hand) - Middle);
		};
		FVector Start, Way;
		It->GetSeenAimLine(Start, Way);
		const FVector Muzzle = Gun->GetWeaponMesh()->GetSocketLocation(TEXT("MuzzleFlash")), Barrel = Gun->GetWeaponMesh()->GetComponentQuat().GetAxisY();
		UE_LOG(LogBotSights, Display, TEXT("[POSE] %s %s aims=%d crouch=%d state=%d speed=%.0f: barrel %.1f off the look, %.1f off my eyes, roll %.1f | wrist r %.0f l %.0f elbow r %.0f l %.0f left hand to grip %.1f"), *Text, *GetNameSafe(Gun->GetClass()),
			It->IsAimingConst(), It->bIsCrouched, (int32)It->GetCombatState(), It->GetVelocity().Size2D(), Angle(Barrel, Way), Mine ? Angle(Barrel, Mine->GetPawnViewLocation() - Muzzle) : -1.f,
			90. - Angle(Gun->GetWeaponMesh()->GetComponentQuat().GetAxisX(), FVector::UpVector), Bent(TEXT("hand_r")), Bent(TEXT("hand_l")), Elbow(TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r")), Elbow(TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l")),
			FVector::Dist(Body->GetBoneLocation(TEXT("hand_l")), Gun->GetWeaponMesh()->GetSocketLocation(TEXT("LeftHandSocket"))));
	}
}

void UBotSightsTest::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const AShooterCharacter* Mine = BotSightsTesting::Me(GetWorld());
	if (bLookAtOther) for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (It->IsPlayerControlled() && !It->IsLocallyControlled()) Mine = *It;
	for (FPosed& Each : Posed)
	{
		AShooterCharacter* Bot = Each.Bot.Get();
		if (Bot == nullptr || Bot->IsElimed() || Bot->GetController() == nullptr || Mine == nullptr) continue;
		FRotator Look = bLookAtMe ? (Mine->GetPawnViewLocation() - FVector(0.f, 0.f, 25.f) - Bot->GetPawnViewLocation()).Rotation() : LookTo;
		if (bRun)
		{
			// To and fro past its place
			if (((Bot->GetActorLocation() - Each.From) | FRotator(0.f, LookTo.Yaw, 0.f).Vector()) * Each.Way > 450.) Each.Way *= -1.f;
			if (Each.Way < 0.f) Look.Yaw += 180.f;
			Bot->AddMovementInput(FRotator(0.f, Look.Yaw, 0.f).Vector());
		}
		Bot->GetController()->SetControlRotation(Look);
		Bot->FaceRotation(Look, DeltaTime);
	}
	if (!ArmAll.IsEmpty() && GetWorld()->GetTimeSeconds() > NextArm)
	{
		NextArm = GetWorld()->GetTimeSeconds() + 1.f;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
			if (!It->IsPlayerControlled() && It->GetController() && !It->IsElimed() && !(It->GetEqiuppedWeapon() && It->GetEqiuppedWeapon()->GetClass()->GetName().StartsWith(ArmAll))) Arm(*It, ArmAll);
	}
	if (bCounting) Count(DeltaTime);
	if (bWatching) Watch(DeltaTime);
}

void UBotSightsTest::Stats(const TArray<FString>& A)
{
	if (A.Num() > 1 && A[0] == TEXT("arm")) { ArmAll = A[1]; return; }
	if (A.Num() > 0 && A[0] == TEXT("start")) { bCounting = true; Deaths = -1; Watched.Reset(); Totals[0] = FTotals(); Totals[1] = FTotals(); return; }
	for (int32 i = 0; i < 2; ++i)
	{
		FTotals& T = Totals[i];
		if (T.Seconds <= 0.f) continue;
		const float Alive = FMath::Max(T.Alive, 0.01f);
		UE_LOG(LogBotSights, Display, TEXT("[STATS] sights=%d: %.0f s, kills %d = %.1f a minute, damage %.0f a minute | in the sights %.0f%% of the time, %.0f%% with an enemy in view | ups %.1f a minute each, up under 0.65 s: %d, down under 0.4 s: %d | stands %.0f%%, longest %.1f s, %.0f cm/s"), i, T.Seconds, T.Kills,
			T.Kills * 60.f / T.Seconds, T.Damage * 60.f / T.Seconds, 100.f * T.InSights / Alive, 100.f * T.FightInSights / FMath::Max(T.Fight, 0.01f), T.Ups * 60.f / Alive, T.QuickDown, T.QuickUp, 100.f * T.Still / Alive, T.LongestStill, T.Way / Alive);
		UE_LOG(LogBotSights, Display, TEXT("[STATS] sights=%d: sniper min/median/max: up to shot %s, shot to down %s, first sight to shot %s, shot to shot %s"), i, *BotSightsTesting::Spread(T.Settle), *BotSightsTesting::Spread(T.Lower), *BotSightsTesting::Spread(T.First), *BotSightsTesting::Spread(T.Gap));
		T.Guns.KeySort(TLess<FString>());
		for (const TPair<FString, FTally>& Each : T.Guns) UE_LOG(LogBotSights, Display, TEXT("[STATS] sights=%d: %s shots %d aimed %d hits %d aimed hits %d deadly %d damage %.0f"), i, *Each.Key, Each.Value.Shots, Each.Value.Aimed, Each.Value.Hits, Each.Value.AimedHits, Each.Value.Deadly, Each.Value.Damage);
	}
}

void UBotSightsTest::Looks(const TArray<FString>& A)
{
	if (A.Num() == 0) return;
	if (A[0] == TEXT("start")) { bWatching = true; LookTotals[0].Reset(); LookTotals[1].Reset(); Episodes.Reset(); return; }
	for (int32 i = 0; i < 2; ++i)
	{
		FLook Sum;
		LookTotals[i].ValueSort([](const FLook& L, const FLook& R) { return L.Up + L.Back > R.Up + R.Back; });
		for (const TPair<FString, FLook>& Each : LookTotals[i]) { Sum.All += Each.Value.All; Sum.Up += Each.Value.Up; Sum.Down += Each.Value.Down; Sum.Back += Each.Value.Back; Sum.Ups += Each.Value.Ups; Sum.Backs += Each.Value.Backs; }
		if (Sum.All <= 0.f) continue;
		UE_LOG(LogBotSights, Display, TEXT("[LOOKS] calm=%d ALL: %.0f s, up %.2f%% (%d long), down %.2f%%, backwards %.2f%% (%d long)"), i, Sum.All, 100.f * Sum.Up / Sum.All, Sum.Ups, 100.f * Sum.Down / Sum.All, 100.f * Sum.Back / Sum.All, Sum.Backs);
		for (const TPair<FString, FLook>& Each : LookTotals[i]) if (Each.Value.Up + Each.Value.Back + Each.Value.Down > 0.3f)
			UE_LOG(LogBotSights, Display, TEXT("[LOOKS] calm=%d %-34s %.1f s, up %.1f (%d) down %.1f back %.1f (%d)"), i, *Each.Key, Each.Value.All, Each.Value.Up, Each.Value.Ups, Each.Value.Down, Each.Value.Back, Each.Value.Backs);
	}
}

void UBotSightsTest::Watch(float DeltaTime)
{
	static const TCHAR* Kinds[] = { TEXT("ahead"), TEXT("order"), TEXT("throw"), TEXT("enemy"), TEXT("noise"), TEXT("hit"), TEXT("memory") };
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const AShooterAIController* AI = Cast<AShooterAIController>(It->GetController());
		if (AI == nullptr || It->IsElimed() || It->getDisabledGameplay() || It->bLinkClimb) continue;
		const FRotator Aim = AI->GetControlRotation().GetNormalized();
		const FVector Velocity = It->GetVelocity();
		const FString State = AI->GetBotBrain() ? AI->GetBotBrain()->Describe() : TEXT("-");
		const FString Key = FString::Printf(TEXT("%s | %s"), Kinds[(int32)AI->GetLookKind()], *State);
		FLook& L = LookTotals[BotLooks::IsCalm() ? 1 : 0].FindOrAdd(Key);
		FEpisode& E = Episodes.FindOrAdd(*It);
		const float Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Velocity.Rotation().Yaw, Aim.Yaw));
		const bool bUp = Aim.Pitch > 20.f, bBack = Velocity.SizeSquared2D() > FMath::Square(200.f) && Off > 110.f;
		L.All += DeltaTime;
		L.Up += bUp ? DeltaTime : 0.f;
		L.Down += Aim.Pitch < -25.f ? DeltaTime : 0.f;
		L.Back += bBack ? DeltaTime : 0.f;
		E.Up = bUp ? E.Up + DeltaTime : 0.f;
		E.Back = bBack ? E.Back + DeltaTime : 0.f;
		if (!bUp) E.bUpTold = false;
		if (!bBack) E.bBackTold = false;
		const FVector To = AI->GetLookPoint() - It->GetPawnViewLocation();
		if (E.Up > 0.5f && !E.bUpTold) { E.bUpTold = true; ++L.Ups; }
		else if (E.Back > 0.7f && !E.bBackTold) { E.bBackTold = true; ++L.Backs; }
		else continue;
		UE_LOG(LogBotSights, Display, TEXT("[LOOK] calm=%d %s %s at %s: %s, pitch %.0f, off %.0f, speed %.0f, point %.0f away %.0f higher"), BotLooks::IsCalm() ? 1 : 0, bUp ? TEXT("UP") : TEXT("BACK"), *It->GetName().Right(6), *It->GetActorLocation().ToCompactString(), *Key, Aim.Pitch, Off, Velocity.Size2D(), To.Size2D(), To.Z);
	}
}

void UBotSightsTest::Count(float DeltaTime)
{
	const IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("bot.Sights"));
	FTotals& T = Totals[Switch && Switch->GetInt() == 0 ? 0 : 1];
	const float Now = GetWorld()->GetTimeSeconds();
	T.Seconds += DeltaTime;
	int32 Died = 0;
	if (const AGameStateBase* Match = GetWorld()->GetGameState()) for (APlayerState* State : Match->PlayerArray) if (const AShooterPlayerState* Each = Cast<AShooterPlayerState>(State)) Died += Each->GetDeaths();
	if (Deaths >= 0) T.Kills += FMath::Max(0, Died - Deaths);
	Deaths = Died;

	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		It->OnTakeAnyDamage.AddUniqueDynamic(this, &UBotSightsTest::OnHit);
		const AShooterAIController* AI = Cast<AShooterAIController>(It->GetController());
		if (AI == nullptr || It->IsElimed() || It->getDisabledGameplay()) continue;
		const bool bKnown = Watched.Contains(*It);
		FWatched& W = Watched.FindOrAdd(*It);
		AWeapon* Gun = It->GetEqiuppedWeapon();
		const FVector At = It->GetActorLocation();
		if (!bKnown) { W.At = At; W.StillSince = Now; }
		FBotTargetMemory Target;
		const bool bKnows = AI->GetBestTarget(Target) && Target.Actor.IsValid();
		const bool bSees = bKnows && Target.bCurrentlyVisible;
		if (bSees)
		{
			if (Now - W.LastSeen > 0.75f) { W.SeenSince = Now; W.bShotSinceSeen = false; }
			W.LastSeen = Now;
		}

		const bool bUp = It->IsAimingConst();
		T.Alive += DeltaTime;
		T.InSights += bUp ? DeltaTime : 0.f;
		T.Fight += bSees ? DeltaTime : 0.f;
		T.FightInSights += bSees && bUp ? DeltaTime : 0.f;
		const float Step = FVector::Dist2D(At, W.At);
		if (Step < 400.f) T.Way += Step;   // not a new life
		W.At = At;
		if (It->GetVelocity().SizeSquared2D() > FMath::Square(30.f)) W.StillSince = Now; else T.Still += DeltaTime;
		T.LongestStill = FMath::Max(T.LongestStill, Now - W.StillSince);
		const bool bBolt = Gun && Gun->HasBolt();
		if (bUp != W.bUp)
		{
			if (bUp) ++T.Ups;
			if (!bUp && Now - W.ChangedAt < 0.65f && It->GetCombatState() == ECombatState::ECS_Unoccupied && !It->bSprintButtonHeld && !bBolt) ++T.QuickDown;
			if (bUp && Now - W.ChangedAt < 0.4f) ++T.QuickUp;
			if (!bUp && W.bWaitsForDown) { T.Lower.Add(Now - W.FiredAt); W.bWaitsForDown = false; }
			W.bUp = bUp;
			W.ChangedAt = Now;
		}
		if (W.Gun.Get() != Gun) { W.Gun = Gun; W.FiredAt = Gun ? Gun->FiredAt : -100.f; W.bWaitsForDown = false; }
		if (Gun && Gun->FiredAt > W.FiredAt)
		{
			const float Far = bKnows ? FVector::Dist(At, Target.Actor->GetActorLocation()) * 0.01f : -1.f;
			W.Key = FString::Printf(TEXT("%-22s %s"), *Gun->GetClass()->GetName(), Far < 0.f ? TEXT("nobody") : Far < 3.5f ? TEXT("00-03 m") : Far < 8.f ? TEXT("03-08 m") : Far < 15.f ? TEXT("08-15 m") : Far < 25.f ? TEXT("15-25 m") : TEXT("25+   m"));
			if (bBolt)
			{
				if (bUp) { T.Settle.Add(Gun->FiredAt - W.ChangedAt); W.bWaitsForDown = true; }
				if (Gun->FiredAt - W.FiredAt < 8.f) T.Gap.Add(Gun->FiredAt - W.FiredAt);
				if (!W.bShotSinceSeen && W.SeenSince >= 0.f) T.First.Add(Gun->FiredAt - W.SeenSince);
			}
			W.bShotSinceSeen = true;
			W.FiredAt = Gun->FiredAt;
			W.bShotAimed = bUp;
			FTally& G = T.Guns.FindOrAdd(W.Key);
			++G.Shots;
			G.Aimed += bUp;
		}
	}
}

void UBotSightsTest::OnHit(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	AShooterCharacter* By = InstigatedBy ? Cast<AShooterCharacter>(InstigatedBy->GetPawn()) : nullptr;
	const FWatched* W = By ? Watched.Find(By) : nullptr;
	if (!bCounting || W == nullptr || W->Key.IsEmpty() || By == DamagedActor) return;
	const IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("bot.Sights"));
	FTotals& T = Totals[Switch && Switch->GetInt() == 0 ? 0 : 1];
	AShooterCharacter* Hit = Cast<AShooterCharacter>(DamagedActor);
	if (Hit == nullptr || Hit->IsPlayerControlled() || (Hit->GetTeam() != ETeam::ET_NoTeam && Hit->GetTeam() == By->GetTeam())) return;
	T.Damage += FMath::Min(Damage, 100.f);
	FTally& G = T.Guns.FindOrAdd(W->Key);
	++G.Hits;
	G.AimedHits += W->bShotAimed;
	G.Deadly += Damage >= 99.f;
	G.Damage += FMath::Min(Damage, 100.f);
}
