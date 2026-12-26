// What the range tells about a shot.

#include "RangeWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Shooter/HUD/HudPaint.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

namespace RangeLook
{
	// The same letters as the kill beside the crosshair
	FSlateFontInfo Letters(int32 Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle("BoldCondensed", Size);
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 1;
		F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.4f);
		return F;
	}

	// The spray panel, in the HUD's own units: its size, where the first aim is in it, and how much of the way to the edge is used
	const FVector2f Panel(220.f, 220.f), Heart(110.f, 160.f);
	constexpr float Left = 40.f, Inside = 0.93f;
	constexpr float Wall = 2500.f;                                    // everything is measured on a wall this far away
	constexpr float Steps[] = { 2.f, 4.f, 6.f, 8.f, 12.f, 16.f, 20.f, 26.f, 34.f };   // degrees up to the upper edge
	constexpr float Grids[] = { 25.f, 50.f, 100.f, 200.f, 400.f };   // cm from line to line
	float OnWall(float Degrees) { return Wall * FMath::Tan(FMath::DegreesToRadians(Degrees)); }
}

URangeWidget* URangeWidget::Show(APlayerController* Player)
{
	URangeWidget* Screen = CreateWidget<URangeWidget>(Player, StaticClass());
	if (Screen == nullptr) return nullptr;
	Screen->SetVisibility(ESlateVisibility::HitTestInvisible);
	Screen->AddToViewport();
	return Screen;
}

float URangeWidget::Now() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

void URangeWidget::Hit(const AActor& Target, float Damage, bool bHead, float Metres, float KillSeconds)
{
	const float Time = Now();
	Numbers.RemoveAll([Time](const FNumber& Old) { return Time - Old.Time > NumberSeconds; });
	FNumber* Same = Numbers.FindByPredicate([&Target, Time](const FNumber& Old) { return Old.Target == &Target && Time - Old.Time < Together; });
	if (Same)
	{
		Same->Damage += Damage;
		Same->bHead |= bHead;
	}
	else
	{
		// One number for each target: in rapid fire they would cover one another
		const bool bNext = Numbers.RemoveAll([&Target](const FNumber& Old) { return Old.Target == &Target; }) > 0;
		FNumber& New = Numbers.AddDefaulted_GetRef();
		New.bNext = bNext;
		New.Target = &Target;
		New.At = Target.GetActorLocation() + FVector(0.f, 0.f, 62.f);   // beside the head
		New.Damage = Damage;
		New.Time = Time;
		New.bHead = bHead;
	}
	// The line tells the last shot as a whole
	const bool bSameShot = Time - LineAt < Together;
	LineDamage = bSameShot ? LineDamage + Damage : Damage;
	bLineHead = bHead || (bSameShot && bLineHead);
	LineKill = bSameShot && KillSeconds < 0.f ? LineKill : KillSeconds;
	LineMetres = Metres;
	LineAt = Time;
}

bool URangeWidget::HasSpray(const AWeapon& Gun)
{
	switch (Gun.GetWeaponType())
	{
	case EWeaponType::EWT_RocketLuncher:
	case EWeaponType::EWT_GranadeLuncher:
	case EWeaponType::EWT_Flag: return false;
	default: return true;
	}
}

FVector2f URangeWidget::FSpray::Place(const FVector& Way) const
{
	const FVector Seen = First.UnrotateVector(Way);
	return FVector2f(Seen.Y, Seen.Z) * (RangeLook::Wall / FMath::Max((float)Seen.X, 0.1f));
}

bool URangeWidget::Shot(const AWeapon& Gun, const FRotator& View, const FVector& Aim, const TArray<FVector>& Ways, float SpreadDeg, const FVector2D& Moved)
{
	const float Time = Now();
	// The pause that also ends the gun's climb. A gun that fires once for each pull is aimed anew in between: taps still belong together
	const float Pause = FMath::Max(Gun.FireDelay + (Gun.bAutomatic ? 0.22f : 0.8f), 0.45f);
	const bool bSameGun = Spray.Gun.Get() == Gun.GetClass(), bNew = !bSameGun || Time - Spray.ShotAt > Pause;
	if (bNew)
	{
		Before = bSameGun ? MoveTemp(Spray) : FSpray();
		Spray = FSpray();
		Spray.Gun = Gun.GetClass();
		Spray.First = View;
		Spray.Moved = Moved;
		Spray.Climb.Add(FVector2f::ZeroVector);
	}
	else
	{
		// Up to its highest, and from there back to where the next shot finds it
		const FVector2f Top = Spray.Place(Spray.Peak), Here = Spray.Place(Moved - Spray.Moved);
		Spray.Climb.Add(Top);
		if (FVector2f::Distance(Top, Here) > 5.f) Spray.Climb.Add(Here);
		Spray.Peak = Moved - Spray.Moved;
	}
	Spray.NewFrom = Spray.Bullets.Num();
	// Seen from the muzzle a bullet leaves the crosshair by a small angle: that angle, from where the player looks now
	const FQuat Look = View.Quaternion(), FromAim = Aim.ToOrientationQuat().Inverse();
	for (const FVector& Way : Ways)
	{
		const FVector2f At = Spray.Place(Look.RotateVector(FromAim.RotateVector(Way)));
		for (const FVector2f& Other : Spray.Bullets) Spray.Group = FMath::Max(Spray.Group, (float)FVector2f::Distance(At, Other));
		Spray.Bullets.Add(At);
	}
	Spray.LastAim = Spray.Place(View.Vector());
	Spray.Cone = SpreadDeg;
	Spray.ShotAt = Time;
	++Spray.Shots;
	UE_LOG(LogTemp, Verbose, TEXT("[Spray] %s shot %d at %.0f,%.0f cm aim %.0f,%.0f cone %.2f moved %.2f,%.2f highest %.2f group %.0f view %.2f"), *GetNameSafe(Spray.Gun.Get()), Spray.Shots,
		Spray.Bullets.Last().X, Spray.Bullets.Last().Y, Spray.LastAim.X, Spray.LastAim.Y, SpreadDeg, Moved.X - Spray.Moved.X, Moved.Y - Spray.Moved.Y, Spray.Highest, Spray.Group, FRotator::NormalizeAxis(View.Pitch));
	return bNew;
}

float URangeWidget::NeededReach() const
{
	using namespace RangeLook;
	const float Up = Heart.Y * Inside, Down = (Panel.Y - Heart.Y) * Inside, Aside = Heart.X * Inside;
	float Most = 0.f;
	auto Show = [&](const FVector2f& At, float Round) { Most = FMath::Max(Most, FMath::Max3((At.Y + Round) / Up, (Round - At.Y) / Down, (FMath::Abs(At.X) + Round) / Aside) * Heart.Y); };
	for (const FVector2f& At : Spray.Bullets) Show(At, 0.f);
	for (const FVector2f& At : Spray.Climb) Show(At, 0.f);
	Show(Spray.Place(Spray.Peak), 0.f);
	Show(Spray.LastAim, OnWall(Spray.Cone));
	for (const float Step : Steps) if (OnWall(Step) >= Most) return OnWall(Step);
	return OnWall(Steps[UE_ARRAY_COUNT(Steps) - 1]);   // the view was thrown far away: what is out there is out of the picture
}

void URangeWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (Spray.Shots == 0) return;
	const AShooterCharacter* Me = Cast<AShooterCharacter>(GetOwningPlayerPawn());
	const AWeapon* Gun = Me && !Me->IsElimed() && Me->GetCombat() ? Me->GetCombat()->GetHudEquippedWeapon() : nullptr;
	const bool bHeld = Gun && Gun->GetClass() == Spray.Gun.Get();
	Shown = FMath::FInterpTo(Shown, bHeld ? 1.f : 0.f, InDeltaTime, bHeld ? 14.f : 8.f);
	if (bHeld && Now() - Spray.ShotAt < 1.f)
	{
		const FVector2D Moved = Me->GetRecoilMoved() - Spray.Moved;
		if (Moved.Y > Spray.Peak.Y) Spray.Peak = Moved;
		Spray.Highest = FMath::Max(Spray.Highest, (float)Moved.Y);
	}
	const float Wanted = NeededReach();
	Reach = Reach <= 0.f || Shown < 0.05f ? Wanted : FMath::Exp(FMath::FInterpTo(FMath::Loge(Reach), FMath::Loge(Wanted), InDeltaTime, 7.f));
}

void URangeWidget::DrawSpray(FHudPaint& P, int32& Layer, const FGeometry& Geometry) const
{
	using namespace HudColor;
	using namespace RangeLook;
	const FVector2f Corner(Left, FMath::RoundToFloat(Geometry.GetLocalSize().Y * 0.5f - Panel.Y * 0.5f)), Middle = Corner + Heart;
	const float Pixels = Heart.Y / Reach;   // for a cm
	auto On = [&](const FVector2f& At) { return Middle + FVector2f(At.X, -At.Y) * Pixels; };

	P.Alpha = Shown;
	P.Box(Layer, Corner, Panel, FLinearColor(0.02f, 0.02f, 0.028f, 0.30f), FHudPaint::Round());
	P.Out.PushClip(FSlateClippingZone(Geometry.ToPaintGeometry(Panel, FSlateLayoutTransform(Corner))));
	++Layer;
	// The grid gets coarser as the picture gets smaller: every other line fades
	float Named = 0.f;
	for (int32 i = 0; i < UE_ARRAY_COUNT(Grids); ++i)
	{
		const float Apart = Grids[i] * Pixels, Strength = i + 1 == UE_ARRAY_COUNT(Grids) ? 1.f : FMath::SmoothStep(29.f, 37.f, Apart);
		if (Strength <= 0.f) continue;
		if (Named == 0.f && Strength > 0.5f) Named = Grids[i];
		const FLinearColor Tone(1.f, 1.f, 1.f, 0.07f * Strength);
		const bool bLast = Strength >= 1.f;
		for (int32 n = -12; n <= 12; ++n)
		{
			if (!bLast && n % 2 == 0) continue;   // the coarser grid has this one
			const FVector2f At = Middle + FVector2f(n, n) * Apart;
			if (At.X > Corner.X && At.X < Corner.X + Panel.X) P.Box(Layer, FVector2f(At.X - 0.5f, Corner.Y), FVector2f(1.f, Panel.Y), Tone);
			if (At.Y > Corner.Y && At.Y < Corner.Y + Panel.Y) P.Box(Layer, FVector2f(Corner.X, At.Y - 0.5f), FVector2f(Panel.X, 1.f), Tone);
		}
		if (bLast) break;
	}
	// Where the first shot was aimed
	P.Box(Layer, Middle - FVector2f(5.f, 0.5f), FVector2f(10.f, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.35f));
	P.Box(Layer, Middle - FVector2f(0.5f, 5.f), FVector2f(1.f, 10.f), FLinearColor(1.f, 1.f, 1.f, 0.35f));
	++Layer;

	auto Dot = [&](const FVector2f& At, float Size, const FLinearColor& C) { P.Box(Layer, On(At) - FVector2f(Size * 0.5f), FVector2f(Size), C, FHudPaint::Disc()); };
	for (const FVector2f& At : Before.Bullets) Dot(At, 3.5f, FLinearColor(1.f, 1.f, 1.f, 0.2f));
	P.Ring(Layer, On(Spray.LastAim), OnWall(Spray.Cone) * Pixels, FLinearColor(1.f, 1.f, 1.f, 0.22f), 1.f);

	TArray<FVector2f> Way;
	for (const FVector2f& At : Spray.Climb) Way.Add(On(At));
	Way.Add(On(Spray.Place(Spray.Peak)));
	P.Line(Layer, Way, FLinearColor(White.R, White.G, White.B, 0.5f), 1.f);
	++Layer;

	// The first ones light, the last ones gold; the newest lands
	const float Landed = FMath::SmoothStep(0.f, 0.1f, Now() - Spray.ShotAt);
	for (int32 i = 0; i < Spray.Bullets.Num(); ++i)
	{
		const float Late = (float)i / FMath::Max(Spray.Bullets.Num() - 1, 9);
		FLinearColor C = FMath::Lerp(White, Amber, FMath::Clamp(Late * 1.15f, 0.f, 1.f));
		const bool bNewest = i >= Spray.NewFrom;
		C.A = bNewest ? 0.95f * FMath::Lerp(0.4f, 1.f, Landed) : 0.95f;
		Dot(Spray.Bullets[i], (i == 0 ? 6.5f : 4.5f) * (bNewest ? FMath::Lerp(1.7f, 1.f, Landed) : 1.f), C);
	}
	++Layer;
	const FSlateFontInfo Value = Letters(10, 40), Word = Letters(8, 20);
	if (Named > 0.f) P.Text(Layer, Corner + FVector2f(7.f, Panel.Y - 4.f), Named < 100.f ? FString::Printf(TEXT("%.0f cm  at  25 m"), Named) : FString::Printf(TEXT("%.0f m  at  25 m"), Named / 100.f), Word, FLinearColor(Muted.R, Muted.G, Muted.B, 0.75f), 0.f, 1.f);
	P.Out.PopClip();

	struct FPart { FString Value; const TCHAR* Word; };
	TArray<FPart, TInlineAllocator<4>> Parts;
	Parts.Add({ FString::FromInt(Spray.Shots), Spray.Shots == 1 ? TEXT("shot") : TEXT("shots") });
	Parts.Add({ FString::Printf(TEXT("%.1f\u00B0"), Spray.Highest), TEXT("climb") });
	Parts.Add({ FString::Printf(TEXT("%.1f\u00B0"), Spray.Cone), TEXT("bloom") });
	if (Spray.Bullets.Num() > 1) Parts.Add({ Spray.Group < 99.5f ? FString::Printf(TEXT("%.0f cm"), Spray.Group) : FString::Printf(TEXT("%.1f m"), Spray.Group / 100.f), TEXT("group") });
	constexpr float Gap = 3.f;
	float Whole = 0.f;
	for (const FPart& Part : Parts) Whole += P.Measure(Part.Value, Value).X + Gap + P.Measure(Part.Word, Word).X;
	const float Apart = FMath::Clamp((Panel.X - Whole) / 3.f, 6.f, 14.f);
	FVector2f Pen = Corner + FVector2f(1.f, Panel.Y + 14.f);
	for (const FPart& Part : Parts)
	{
		Pen.X += P.Text(Layer, Pen, Part.Value, Value, White, 0.f, 0.5f).X + Gap;
		Pen.X += P.Text(Layer, Pen + FVector2f(0.f, 1.f), Part.Word, Word, Muted, 0.f, 0.5f).X + Apart;
	}
	++Layer;
}

int32 URangeWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled) + 1;
	const APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr) return Layer;
	using namespace HudColor;
	FHudPaint P(AllottedGeometry, OutDrawElements, FSlateFontInfo(), false);
	const float Time = Now(), Scale = FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(this));
	OutDrawElements.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);   // slow movement would step from pixel to pixel

	if (Shown > 0.01f && Reach > 0.f) DrawSpray(P, Layer, AllottedGeometry);

	const FSlateFontInfo Figure = RangeLook::Letters(15, 60);
	for (const FNumber& Number : Numbers)
	{
		const float Age = (Time - Number.Time) / NumberSeconds;
		FVector2D At;
		if (Age < 0.f || Age >= 1.f || !PC->ProjectWorldLocationToScreen(Number.At, At, true)) continue;
		P.Alpha = (Number.bNext ? 1.f : FMath::SmoothStep(0.f, 0.07f, Age)) * (1.f - FMath::SmoothStep(0.55f, 1.f, Age));
		const float Up = 30.f * (1.f - FMath::Square(1.f - Age));
		P.Text(Layer, FVector2f(At / Scale) + FVector2f(26.f, -Up), FString::FromInt(FMath::RoundToInt(Number.Damage)), Figure, Number.bHead ? Amber : White, 0.f, 0.5f);
	}

	const float Age = Time - LineAt;
	if (Age < LineSeconds)
	{
		// Where a match has its clock: how far, how much, and once it is down how long that took
		P.Alpha = 0.9f * (1.f - FMath::SmoothStep(LineSeconds - 0.8f, LineSeconds, Age));
		const FSlateFontInfo Value = RangeLook::Letters(14, 90), Word = RangeLook::Letters(8, 260);
		struct FPart { FString Value; const TCHAR* Word; FLinearColor Tone; };
		TArray<FPart, TInlineAllocator<3>> Parts;
		Parts.Add({ FString::FromInt(FMath::RoundToInt(LineMetres)), TEXT("METRES"), White });
		Parts.Add({ FString::FromInt(FMath::RoundToInt(LineDamage)), bLineHead ? TEXT("HEAD") : TEXT("DAMAGE"), bLineHead ? Amber : White });
		if (LineKill >= 0.f) Parts.Add({ LineKill < 0.02f ? FString(TEXT("ONE")) : FString::Printf(TEXT("%.2f"), LineKill), LineKill < 0.02f ? TEXT("SHOT") : TEXT("SECONDS"), Amber });
		constexpr float Gap = 6.f, Apart = 30.f;
		float Whole = Apart * (Parts.Num() - 1);
		for (const FPart& Part : Parts) Whole += P.Measure(Part.Value, Value).X + Gap + P.Measure(Part.Word, Word).X;
		FVector2f Pen(AllottedGeometry.GetLocalSize().X * 0.5f - Whole * 0.5f, 44.f);
		for (const FPart& Part : Parts)
		{
			Pen.X += P.Text(Layer, Pen, Part.Value, Value, Part.Tone, 0.f, 0.5f).X + Gap;
			Pen.X += P.Text(Layer, Pen + FVector2f(0.f, 1.5f), Part.Word, Word, Muted, 0.f, 0.5f).X + Apart;
		}
	}
	OutDrawElements.PopPixelSnappingMethod();
	return Layer;
}
