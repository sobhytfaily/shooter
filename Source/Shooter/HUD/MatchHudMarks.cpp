// Marks in the world on the match HUD: a small pointer over the head of every team mate, the pings of the team, and the calm sign
// that says the new soldier cannot be hurt yet. Nothing here ever shows an enemy, except the place where a team mate called one out.

#include "MatchHudWidget.h"
#include "HudPaint.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "SceneView.h"
#include "Shooter/Chat/MatchChat.h"
#include "Shooter/Chat/VoiceSign.h"
#include "Shooter/HUD/MatchBoardWidget.h"
#include "Shooter/HUD/MatchIntro.h"
#include "Shooter/PickUps/AmmoPickUp.h"
#include "Shooter/PickUps/GrenadePickUp.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerController/TeamPing.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/SmokeCloud.h"

namespace MatchHud
{
	FString WeaponName(EWeaponType Type);        // MatchHudWidget.cpp
	FString WeaponName(const AWeapon* Weapon);
}

/** One picture of the game, and how to find a place of the world in it */
struct FMarkView
{
	FHudPaint P;
	int32 Layer = 0;
	FVector2f S, Mid;
	float Pen = 1.f;       // Slate does not scale the width of a line with the screen
	float Dt = 0.f;
	float Time = 0.f;
	float Quiet = 95.f;    // while aiming nothing comes nearer to the middle than this
	float Whole = 1.f;     // on everything: a flashbang takes the marks as well
	FVector Eye = FVector::ZeroVector;
	FRotator Look = FRotator::ZeroRotator;
	bool bValid = false;
	TArray<FSlateRect, TInlineAllocator<32>> Taken;   // where words are already

	FMarkView(const FGeometry& G, FSlateWindowElementList& Out, const FSlateFontInfo& Font, bool bHasFont, const APlayerController& PC)
		: P(G, Out, Font, bHasFont), S(FVector2f(G.GetLocalSize())), Mid(S * 0.5f), Pen(FMath::Max(0.6f, G.Scale))
	{
		const ULocalPlayer* Player = PC.GetLocalPlayer();
		FSceneViewProjectionData Data;
		if (Player == nullptr || Player->ViewportClient == nullptr || PC.PlayerCameraManager == nullptr || S.Y < 1.f) return;
		if (!Player->GetProjectionData(Player->ViewportClient->Viewport, Data) || Data.GetConstrainedViewRect().Height() < 1) return;
		ToClip = Data.ComputeViewProjectionMatrix();
		Rect = Data.GetConstrainedViewRect();
		// The HUD is as high as the picture; on very wide screens it is not as wide
		Scale = Rect.Height() / S.Y;
		Aside = (Rect.Width() / Scale - S.X) * 0.5f;
		Eye = PC.PlayerCameraManager->GetCameraLocation();
		Look = PC.PlayerCameraManager->GetCameraRotation();
		bValid = true;
	}
	/** False behind the eye */
	bool Find(const FVector& World, FVector2f& At) const
	{
		FVector2D Raw;
		if (!FSceneView::ProjectWorldToScreen(World, Rect, ToClip, Raw)) return false;
		At = FVector2f((Raw - FVector2D(Rect.Min)) / Scale) - FVector2f(Aside, 0.f);
		return true;
	}
	bool IsIn(const FVector2f& At, float Room) const { return At.X > -Aside - Room && At.X < S.X + Aside + Room && At.Y > -Room && At.Y < S.Y + Room; }
	float OffMiddle(const FVector2f& At) const { return FVector2f::Distance(At, Mid); }

private:
	FMatrix ToClip = FMatrix::Identity;
	FIntRect Rect;
	float Scale = 1.f;
	float Aside = 0.f;
};

namespace MatchMarks
{
	const FLinearColor EnemyRed(1.f, 0.10f, 0.06f, 1.f);
	constexpr float SkullSeconds = 2.f;
	// The name is the mark; under it only a tiny pointer to whose it is
	constexpr int32 NameSize = 13;
	constexpr float TipSize = 4.5f;

	FLinearColor Thin(FLinearColor C, float Share) { C.A *= Share; return C; }

	/** The first and only thing about a mate that is measured in the world, and not in every picture */
	bool CanSee(const UWorld* World, const FVector& Eye, const FVector& To, const AActor* Viewer, const AActor* Mate)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(MateMark), false, Viewer);
		Params.AddIgnoredActor(Mate);
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Eye, To, ECC_Visibility, Params))
		{
			const AActor* In = Hit.GetActor();
			if (In == nullptr || !(In->IsA<APawn>() || In->IsA<AWeapon>())) return false;   // somebody walking past does not count
		}
		return !ASmokeCloud::Hides(World, Eye, To);
	}

	/** Small and soft, its tip on the spot. With a rim: a real player */
	void Pointer(const FMarkView& V, const FVector2f& Tip, float R, const FLinearColor& C, bool bRim)
	{
		const float H = R * 1.15f;
		const FVector2f L = Tip + FVector2f(-R, -H), Q = Tip + FVector2f(R, -H);
		const TArray<FVector2f> Edge = { L, Q, Tip, L };
		V.P.Line(V.Layer, Edge, FLinearColor(0.f, 0.f, 0.f, 0.4f), 3.2f * V.Pen);
		V.P.Quad(V.Layer + 1, { L, Q, Tip, Tip }, { C, C, C, C });
		// The line smooths the edge of the triangle as well
		V.P.Line(V.Layer + 2, Edge, bRim ? Thin(HudColor::White, 0.92f) : C, (bRim ? 1.2f : 1.f) * V.Pen);
	}

	void Diamond(const FHudPaint& P, int32 L, const FVector2f& Mid, float R, const FLinearColor& C, float Pen, bool bFull = true)
	{
		const TArray<FVector2f> Edge = { Mid + FVector2f(0.f, -R), Mid + FVector2f(R, 0.f), Mid + FVector2f(0.f, R), Mid + FVector2f(-R, 0.f), Mid + FVector2f(0.f, -R) };
		if (!bFull) { P.Line(L, Edge, C, Pen); return; }
		P.Spun(L, Mid, FVector2f(R * 1.42f + 1.f), UE_PI * 0.25f, FLinearColor(0.f, 0.f, 0.f, 0.42f));
		P.Line(L + 1, Edge, FLinearColor(0.f, 0.f, 0.f, 0.35f), 3.4f * Pen);
		P.Line(L + 2, Edge, C, 1.6f * Pen);
		P.Spun(L + 2, Mid, FVector2f(R * 0.55f), UE_PI * 0.25f, C);
	}

	FSlateFontInfo Small(const FHudPaint& P, int32 Size)
	{
		FSlateFontInfo F = P.Font(Size);
		F.OutlineSettings.OutlineSize = 1;
		F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.7f);
		return F;
	}

	FString Shorten(const FHudPaint& P, const FString& Name, const FSlateFontInfo& Font)
	{
		constexpr float Widest = 140.f;
		if (P.Measure(Name, Font).X <= Widest) return Name;
		int32 Keep = Name.Len() - 1;
		while (Keep > 3 && P.Measure(Name.Left(Keep).TrimEnd() + TEXT("..."), Font).X > Widest) --Keep;
		return Name.Left(Keep).TrimEnd() + TEXT("...");
	}
}

FLinearColor UMatchHudWidget::MateTone(bool bReal, bool bMap)
{
	if (bReal) return FLinearColor(0.15f, 0.55f, 1.f);
	return bMap ? FLinearColor(0.10f, 0.32f, 0.62f) : FLinearColor(0.14f, 0.45f, 0.84f);
}

bool UMatchHudWidget::IsLying(const AActor* Thing)
{
	if (!IsValid(Thing) || Thing->IsHidden()) return false;
	if (const AWeapon* Gun = Cast<AWeapon>(Thing)) return Gun->GetOwner() == nullptr && Gun->GetIsReplicated();   // not one on the stage of a page
	if (const APickUp* PickUp = Cast<APickUp>(Thing)) return !PickUp->IsConsumed();
	if (const ABomb* Bomb = Cast<ABomb>(Thing)) return Bomb->GetState() == EBombState::Dropped || Bomb->GetState() == EBombState::Planted;
	return false;
}

FString UMatchHudWidget::NameOf(const AActor* Thing)
{
	if (!IsLying(Thing)) return FString();
	if (const AWeapon* Gun = Cast<AWeapon>(Thing)) return MatchHud::WeaponName(Gun);
	if (const AAmmoPickUp* Ammo = Cast<AAmmoPickUp>(Thing)) return MatchHud::WeaponName(Ammo->GetAmmoWeaponType()) + TEXT(" AMMO");
	if (const AGrenadePickUp* Throw = Cast<AGrenadePickUp>(Thing))
	{
		// To the game a flashbang is the smoke's pickup with another body (docs/wave_0.5.0/make_throwables_case.py)
		return !Throw->IsSmoke() ? TEXT("FRAG GRENADE") : Throw->GetClass()->GetName().Contains(TEXT("Flash")) ? TEXT("FLASHBANG") : TEXT("SMOKE GRENADE");
	}
	if (Thing->IsA<ABomb>()) return TEXT("BOMB");
	return TEXT("SUPPLIES");
}

void UMatchHudWidget::PaintMarks(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const
{
	AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	if (PC == nullptr || GetWorld() == nullptr || bNoMarks) return;
	FMarkView View(Geometry, Out, BaseFont, bHasFont, *PC);
	View.Layer = Layer;
	View.Dt = FMath::Clamp(float(Now - MarksTime), 0.f, 0.1f);
	View.Time = GetWorld()->GetTimeSeconds();
	View.Whole = (1.f - 0.92f * FMath::Clamp(PC->GetDazzle(), 0.f, 1.f)) * (1.f - UMatchBoardWidget::Presence());
	MarksTime = Now;

	// Aiming: the middle belongs to the target, in a red dot or a tube sight all of its glass
	const AShooterCharacter* Me = Cast<AShooterCharacter>(PC->GetPawn());
	const bool bAims = Me && !Me->IsElimed() && Me->IsAimingConst();
	MarksAim = FMath::FInterpConstantTo(MarksAim, bAims ? 1.f : 0.f, View.Dt, bAims ? 8.f : 5.f);
	FVector2f Glass;
	float Opening = 0.f, Roll = 0.f;
	if (MarksAim > 0.f && Me && Me->FirstPersonRig && Me->FirstPersonRig->GetOpticView(Glass, Opening, Roll)) View.Quiet = FMath::Clamp(Opening * View.S.X * 0.5f, View.Quiet, View.S.Y * 0.45f);

	// Slow movement would step from pixel to pixel
	Out.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);
	if (View.bValid && !(IsValid(PC->Intro) && PC->Intro->GetHeightShare() > 0.1f))
	{
		PaintPings(View);   // first: a name makes room for them
		PaintMates(View);
	}
	PaintShield(View);
	Out.PopPixelSnappingMethod();
}

void UMatchHudWidget::PaintMates(FMarkView& View) const
{
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const AShooterPlayerState* Mine = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	const float Whole = View.Whole * (1.f - ScopeShown);   // nothing at all in a scope
	if (Mine == nullptr || !PC->IsTeamMatch() || Mine->GetTeam() == ETeam::ET_NoTeam || Whole <= 0.01f) return;
	using namespace MatchMarks;
	FHudPaint& P = View.P;
	const float Time = View.Time;
	const APawn* Own = PC->GetPawn();
	const AShooterCharacter* Watched = PC->GetWatched();
	const AActor* Viewer = Watched ? static_cast<const AActor*>(Watched) : Own;
	// While aiming: from nothing round the aim point to all of it further out
	auto Aside = [&](const FVector2f& At) { return FMath::Lerp(1.f, FMath::SmoothStep(View.Quiet, View.Quiet + 130.f, View.OffMiddle(At)), MarksAim); };
	struct FLabel { const AShooterCharacter* Mate; FVector2f At, Foot; FSlateRect Room; float Strength, Order; bool bCut; };
	TArray<FLabel, TInlineAllocator<16>> Labels;

	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const AShooterCharacter* Mate = *It;
		if (Mate->IsElimed())
		{
			if (FMateMark* Fallen = MateMarks.Find(Mate); Fallen && Fallen->FellAt < 0.f) Fallen->FellAt = Time;
			continue;
		}
		const AShooterPlayerState* Who = Mate->GetPlayerState<AShooterPlayerState>();
		const USkeletalMeshComponent* Body = Mate->GetMesh();
		if (Mate == Own || Mate == Watched || Body == nullptr || Mate->IsHidden() || !Mine->IsMateOf(Who)) continue;

		FMateMark& Mark = MateMarks.FindOrAdd(Mate);
		Mark.bReal = !Who->IsABot();
		Mark.FellAt = -1.f;
		// Over the head as it is: crouching, sliding, lying. Bodies nobody sees keep an old pose on clients: there the capsule tells the height
		const FVector Feet = Body->GetComponentLocation();
		FVector Head = Body->GetSocketLocation(TEXT("head")) - Feet;
		if (!Mate->HasAuthority() && !Body->WasRecentlyRendered(0.3f)) Head = Mate->GetActorLocation() + FVector(0.f, 0.f, Mate->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 14.f) - Feet;
		const bool bCut = Time - Mark.Time > 0.3f || FVector::DistSquared(Head, Mark.Head) > FMath::Square(150.0);
		Mark.Head = bCut ? Head : FMath::VInterpTo(Mark.Head, Head, View.Dt, 9.f);
		Mark.At = Feet + Mark.Head + FVector(0.f, 0.f, 31.f);
		Mark.Time = Time;

		FVector2f At;
		if (!View.Find(Mark.At, At) || !View.IsIn(At, 60.f)) continue;
		if (bCut || Time > Mark.LookAgain)
		{
			Mark.LookAgain = Time + FMath::FRandRange(0.1f, 0.2f);
			Mark.bClear = CanSee(GetWorld(), View.Eye, Feet + Mark.Head, Viewer, Mate);
		}
		const float Clear = Mark.bClear ? 1.f : 0.f;
		Mark.Seen = bCut ? Clear : FMath::FInterpTo(Mark.Seen, Clear, View.Dt, 7.f);
		if (Mark.Name != Who->GetPlayerName() || Mark.Label.IsEmpty())
		{
			Mark.Name = Who->GetPlayerName();
			Mark.Label = Shorten(P, Mark.Name, Small(P, NameSize));
			Mark.Size = P.Measure(Mark.Label, Small(P, NameSize));
		}

		// Its tip right over the head, the name on top of it
		At.Y -= 2.f;
		const FVector2f Foot = At - FVector2f(0.f, TipSize * 1.15f + 1.f);
		const FSlateRect Room(Foot.X - Mark.Size.X * 0.5f, Foot.Y - Mark.Size.Y + 3.f, Foot.X + Mark.Size.X * 0.5f, Foot.Y - 1.f);
		const FVector2f Nearest(FMath::Clamp(View.Mid.X, Room.Left, Room.Right), FMath::Clamp(View.Mid.Y, Room.Top, At.Y));
		const float Metres = float(FVector::Dist(View.Eye, Mark.At)) / 100.f;
		// Further away still easy to read, only quieter; behind walls it is a hint, and less than that from the other end of the map
		const float Strength = Whole * Aside(Nearest) * FMath::Lerp(1.f, 0.7f, FMath::SmoothStep(25.f, 110.f, Metres)) * FMath::Lerp(FMath::Lerp(0.45f, 0.3f, FMath::SmoothStep(30.f, 90.f, Metres)), 1.f, Mark.Seen);
		// Whoever is in sight comes before those behind walls; and a name that is up keeps its place against one that is only a little closer
		Labels.Add({ Mate, At, Foot, Room.ExtendBy(FMargin(2.f, 0.f)), Strength, Metres * (Mark.Named > 0.5f ? 0.85f : 1.f) + (Mark.bClear ? 0.f : 1000.f), bCut });
	}

	// Mates standing together: the names of the nearer ones stay, those that would run into them fade and leave only their pointer
	Labels.Sort([](const FLabel& A, const FLabel& B) { return A.Order < B.Order; });
	auto& Taken = View.Taken;
	const UMatchChat* Chat = UMatchChat::Of(PC);
	for (const FLabel& Each : Labels)
	{
		FMateMark* Mark = MateMarks.Find(Each.Mate);
		if (Mark == nullptr) continue;
		const bool bFree = !Taken.ContainsByPredicate([&Each](const FSlateRect& Other) { return FSlateRect::DoRectanglesIntersect(Each.Room, Other); });
		if (bFree && Each.Strength > 0.02f) Taken.Add(Each.Room);
		Taken.Add(FSlateRect(Each.At.X - TipSize, Each.At.Y - TipSize * 1.15f, Each.At.X + TipSize, Each.At.Y));
		Mark->Named = Each.bCut ? (bFree ? 1.f : 0.f) : FMath::FInterpTo(Mark->Named, bFree ? 1.f : 0.f, View.Dt, 12.f);
		if (Each.Strength < 0.02f) continue;
		const FLinearColor Tone = MateTone(Mark->bReal, false);
		P.Alpha = Each.Strength;
		Pointer(View, Each.At, TipSize, Tone, Mark->bReal);
		P.Alpha = Each.Strength * Mark->Named;
		// Real players nearly white, bots in the plain blue of the team
		if (P.Alpha > 0.02f) P.Text(View.Layer + 2, Each.Foot, Mark->Label, Small(P, NameSize), FMath::Lerp(Tone, HudColor::White, Mark->bReal ? 0.6f : 0.12f), 0.5f, 1.f);
		if (P.Alpha > 0.02f && Mark->bReal && Chat && Chat->IsTalking(Each.Mate->GetPlayerState())) VoiceSign::Draw(P, View.Layer + 2, FVector2f(Each.Foot.X + Mark->Size.X * 0.5f + 5.f, Each.Foot.Y - Mark->Size.Y * 0.5f), 11.f, HudColor::White);
	}

	// Somebody fell: a small skull stays for a moment and fades
	for (auto It = MateMarks.CreateIterator(); It; ++It)
	{
		const FMateMark& Mark = It->Value;
		const float Age = Time - Mark.FellAt;
		if (Mark.FellAt < 0.f ? Time - Mark.Time > 1.f : Age > SkullSeconds) { It.RemoveCurrent(); continue; }
		FVector2f At;
		if (Mark.FellAt < 0.f || !View.Find(Mark.At, At) || !View.IsIn(At, 20.f)) continue;
		P.Alpha = Whole * Aside(At) * 0.6f * FMath::SmoothStep(0.f, 0.15f, Age) * (1.f - FMath::SmoothStep(0.5f, SkullSeconds, Age));
		if (P.Alpha > 0.02f) P.Skull(View.Layer, At - FVector2f(5.9f, 14.f), 13.f, MateTone(Mark.bReal, false));
	}
	P.Alpha = 1.f;
}

void UMatchHudWidget::PaintPings(FMarkView& View) const
{
	AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	if (PC == nullptr || PC->Pings.Num() == 0) return;
	using namespace MatchMarks;
	const float Time = View.Time;
	PC->Pings.RemoveAll([Time](const FTeamPing& Each) { return Each.By == nullptr || Each.Age(Time) > FTeamPing::Seconds; });
	FHudPaint& P = View.P;
	const FVector2f Room(View.S.X * 0.5f - 64.f, View.S.Y * 0.5f - 96.f);
	for (FTeamPing& Ping : PC->Pings)
	{
		// Somebody took it: nothing to point at any more
		if (Ping.bOnThing && !IsLying(Ping.Thing)) Ping.Since = FMath::Min(Ping.Since, Time - FTeamPing::Seconds + FTeamPing::Fade);
		const float Age = Ping.Age(Time);
		const bool bOwn = Ping.By.Get() == PC->PlayerState.Get(), bEnemy = Ping.Kind == EPingKind::Enemy;
		const FLinearColor Tone = bEnemy ? EnemyRed : bOwn ? HudColor::Amber : MateTone(true, false);

		// Out of the picture: it waits at the edge, on the side to turn to. The corners of that edge are round, as the panels sit there
		FVector2f At;
		const bool bAhead = View.Find(Ping.At, At);
		if (!bAhead)
		{
			const FVector Off = View.Look.UnrotateVector(Ping.At - View.Eye);
			At = View.Mid + (FVector2f((float)Off.Y, -(float)Off.Z).GetSafeNormal() + FVector2f(0.f, 1.e-4f)) * View.S.X * 4.f;
		}
		const FVector2f Away = At - View.Mid;
		const float Long = FMath::Max(Away.Size(), 0.01f);
		const FVector2f Dir = Away / Long;
		const float Over = Long * FMath::Pow(FMath::Pow(FMath::Abs(Dir.X) / Room.X, 4.f) + FMath::Pow(FMath::Abs(Dir.Y) / Room.Y, 4.f), 0.25f);
		const bool bIn = bAhead && Over <= 1.f;
		if (!bIn) At = View.Mid + Away / FMath::Max(Over, 1.f);

		constexpr float R = 9.f;
		const float Lift = bIn ? (R + 7.f) * (1.f - FMath::SmoothStep(0.8f, 1.f, Over)) : 0.f;
		const FVector2f Spot = At;
		At.Y -= Lift;

		// The sender sees that it has gone out; after that it steps back from the aim point, and out of every scope
		const float Off = View.OffMiddle(Spot), Fresh = bOwn ? 1.f - FMath::SmoothStep(0.5f, 1.f, Age) : 0.f;
		const float Aimed = FMath::Lerp(1.f, FMath::Max(FMath::SmoothStep(View.Quiet, View.Quiet + 90.f, Off), bEnemy ? 0.f : 0.25f), MarksAim);
		const float Hip = FMath::Lerp(0.5f, 1.f, FMath::SmoothStep(30.f, 110.f, Off));
		const float Strength = View.Whole * Ping.Strength(Time) * FMath::Max(Fresh, Aimed * Hip * (1.f - ScopeShown)) * (bIn ? 1.f : 0.85f);
		if (Strength < 0.02f) continue;
		P.Alpha = Strength;
		if (Age < 0.5f)
		{
			const float T = Age / 0.5f;
			Diamond(P, View.Layer, At, R + 17.f * (1.f - FMath::Square(1.f - T)), Thin(Tone, 0.8f * FMath::Square(1.f - T)), 1.5f * View.Pen, false);
		}
		Diamond(P, View.Layer, At, bIn ? R : R - 1.f, Tone, View.Pen);
		const FString Metres = FString::Printf(TEXT("%d m"), FMath::RoundToInt(float(FVector::Dist(View.Eye, Ping.At)) / 100.f));
		if (!bIn)
		{
			P.Arrow(View.Layer + 2, At + Dir * (R + 9.f), 8.f, FMath::Atan2(Dir.X, -Dir.Y), Tone);
			P.Text(View.Layer + 2, At - Dir * FVector2f(R + 23.f, R + 12.f), Metres, Small(P, 11), Thin(HudColor::White, 0.9f), 0.5f, 0.5f);
			continue;
		}
		// A hair from the mark down to the very spot
		if (Lift > R + 2.f) P.Line(View.Layer + 1, { At + FVector2f(0.f, R + 1.f), Spot }, Thin(Tone, 0.8f), 1.3f * View.Pen);
		const FString Line = bOwn ? Metres : Ping.By->GetPlayerName().Left(16) + TEXT("   ") + Metres;
		const FVector2f Below = P.Text(View.Layer + 2, At - FVector2f(0.f, R + 4.f), Line, Small(P, 11), Thin(HudColor::White, 0.9f), 0.5f, 1.f);
		FVector2f Above = FVector2f::ZeroVector;
		if (!Ping.Word.IsEmpty()) Above = P.Text(View.Layer + 2, At - FVector2f(0.f, R + 2.f + Below.Y), Ping.Word, Small(P, 13), Tone, 0.5f, 1.f);
		const float Half = FMath::Max3(Below.X, Above.X, R * 2.f) * 0.5f;
		if (Strength > 0.3f) View.Taken.Add(FSlateRect(At.X - Half, At.Y - R - 2.f - Below.Y - Above.Y, At.X + Half, At.Y + R));
	}
	P.Alpha = 1.f;
}

void UMatchHudWidget::PaintPingMap(const FHudPaint& Map, int32 Layer, TFunctionRef<FVector2f(const FVector&)> ToMap, float Mark, float Named) const
{
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	if (PC == nullptr || PC->Pings.Num() == 0 || GetWorld() == nullptr) return;
	using namespace MatchMarks;
	const float Time = GetWorld()->GetTimeSeconds(), Pen = FMath::Max(0.6f, Map.G.Scale);
	FHudPaint P = Map;
	for (const FTeamPing& Ping : PC->Pings)
	{
		const float Age = Ping.Age(Time), Strength = Ping.Strength(Time);
		if (Ping.By == nullptr || Strength <= 0.01f) continue;
		const FLinearColor Tone = Ping.Kind == EPingKind::Enemy ? EnemyRed : Ping.By.Get() == PC->PlayerState.Get() ? HudColor::Amber : MateTone(true, true);
		const FVector2f M = ToMap(Ping.At);
		P.Alpha = Map.Alpha * Strength;
		const float Beat = FMath::Frac(Age * 0.85f);
		if (Age < 2.35f) P.Ring(Layer, M, (5.f + 11.f * Beat) * Mark, Thin(Tone, 0.8f * FMath::Square(1.f - Beat)), 1.6f * Pen);
		Diamond(P, Layer, M, 6.5f * Mark, Tone, Pen);
		if (Named <= 0.f) continue;
		P.Alpha *= Named;
		P.Text(Layer + 2, M - FVector2f(0.f, 8.f * Mark + 2.f), Ping.Word.IsEmpty() ? Ping.By->GetPlayerName().Left(16) : Ping.Word, Small(P, 10), FMath::Lerp(Tone, HudColor::White, 0.5f), 0.5f, 1.f);
	}
}

void UMatchHudWidget::PaintShield(FMarkView& View) const
{
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	// Not before the dive has ended: its three seconds only start there
	const bool bThere = Me && !Me->IsElimed() && !IsValid(PC->Intro) && PC->GetViewTarget() == Me;
	const float Left = bThere ? Me->GetSpawnProtectionLeft() : 0.f;
	ShieldShown = FMath::FInterpConstantTo(ShieldShown, FMath::Clamp(Left / 0.45f, 0.f, 1.f), View.Dt, 5.f);
	if (ShieldShown <= 0.f) { ShieldFull = 0.f; return; }
	ShieldFull = FMath::Max(ShieldFull, Left);
	ShieldLeft = Left > 0.f ? Left : FMath::Max(0.f, ShieldLeft - View.Dt);
	FHudPaint& P = View.P;
	P.Alpha = View.Whole * FMath::SmoothStep(0.f, 1.f, ShieldShown) * (1.f - 0.6f * MarksAim) * (1.f - ScopeShown);
	if (P.Alpha < 0.02f) { P.Alpha = 1.f; return; }

	// A thin shield under the crosshair, and round it what is left of the time
	const FLinearColor Ink(0.80f, 0.91f, 1.f, 0.85f), Shade(0.f, 0.f, 0.f, 0.3f);
	const FVector2f At = View.Mid + FVector2f(0.f, 112.f);
	constexpr float R = 15.f;
	TArray<FVector2f> Shape;
	for (const FVector2f& Each : { FVector2f(0.f, -7.5f), FVector2f(2.8f, -6.f), FVector2f(6.f, -5.2f), FVector2f(6.f, -0.5f), FVector2f(5.1f, 2.6f), FVector2f(3.1f, 5.3f), FVector2f(0.f, 7.6f) }) Shape.Add(At + Each);
	for (int32 i = 5; i >= 0; --i) Shape.Add(FVector2f(2.f * At.X - Shape[i].X, Shape[i].Y));
	P.Line(View.Layer, Shape, Shade, 3.2f * View.Pen);
	P.Line(View.Layer + 1, Shape, Ink, 1.5f * View.Pen);

	const float Share = FMath::Clamp(ShieldLeft / FMath::Max(ShieldFull, 0.1f), 0.f, 1.f);
	P.Ring(View.Layer, At, R, MatchMarks::Thin(Ink, 0.16f), 1.5f * View.Pen);
	TArray<FVector2f> Arc;
	for (int32 i = 0; i <= 40; ++i)
	{
		const float Angle = -UE_HALF_PI - UE_TWO_PI * Share * i / 40.f;
		Arc.Add(At + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * R);
	}
	if (Share > 0.01f) P.Line(View.Layer + 1, Arc, Ink, 1.6f * View.Pen);
	P.Alpha = 1.f;
}
