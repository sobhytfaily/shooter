#include "MatchHudWidget.h"
#include "Shooter/Loadout/PlayerGuns.h"
#include "Shooter/Weapon/GunStats.h"
#include "Shooter/ShooterHud.h"
#include "Camera/PlayerCameraManager.h"

#include "HudPaint.h"
#include "Shooter/Search/SearchShop.h"
#include "SightReticle.h"
#include "MatchBoardWidget.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "ShooterUITheme.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Engine/Texture2D.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/CombatState.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/Weapon/Shotgun.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/Knife/KnifeLook.h"
#include "Misc/PackageName.h"
#include "GameFramework/PlayerInput.h"
#include "Blueprint/WidgetLayoutLibrary.h"

namespace MatchHud
{
	const FLinearColor Amber(1.f, 0.62f, 0.15f, 1.f);
	const FLinearColor AmberDim(1.f, 0.62f, 0.15f, 0.35f);
	const FLinearColor Red(0.95f, 0.30f, 0.29f, 1.f);
	const FLinearColor RedSoft(0.94f, 0.58f, 0.58f, 1.f);
	const FLinearColor White(1.f, 0.97f, 0.92f, 1.f);
	const FLinearColor Grey(0.70f, 0.70f, 0.70f, 1.f);
	const FLinearColor Glass(0.04f, 0.04f, 0.055f, 0.58f);
	const FLinearColor Empty(1.f, 1.f, 1.f, 0.09f);
	const FLinearColor Frag(0.47f, 0.62f, 0.22f, 1.f);
	const FLinearColor FragDark(0.24f, 0.33f, 0.10f, 1.f);
	const FLinearColor Smoke(0.72f, 0.74f, 0.76f, 1.f);
	const FLinearColor SmokeBand(0.35f, 0.37f, 0.40f, 1.f);

	FString WeaponName(EWeaponType Type)
	{
		switch (Type)
		{
		case EWeaponType::EWT_AssualtRifle:   return TEXT("RIFLE");
		case EWeaponType::EWT_RocketLuncher:  return TEXT("ROCKET LAUNCHER");
		case EWeaponType::EWT_Pistol:         return TEXT("PISTOL");
		case EWeaponType::EWT_LMG:            return TEXT("LMG");
		case EWeaponType::EWT_SMG:            return TEXT("SMG");
		case EWeaponType::EWT_ShotGun:        return TEXT("SHOTGUN");
		case EWeaponType::EWT_SniperRifle:    return TEXT("SNIPER");
		case EWeaponType::EWT_Marksman:       return TEXT("MARKSMAN RIFLE");
		case EWeaponType::EWT_GranadeLuncher: return TEXT("GRENADE LAUNCHER");
		case EWeaponType::EWT_Flag:           return TEXT("FLAG");
		default:                              return TEXT("");
		}
	}

	/** Names like M4A1 need plain letters: in the font of the numbers an A looks like an R */
	FSlateFontInfo NameLetters(int32 Size)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle("BoldCondensed", Size);
		F.LetterSpacing = 70;
		F.OutlineSettings.OutlineSize = 1;
		F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.4f);
		return F;
	}

	FString WeaponName(const AWeapon* Weapon)
	{
		// Its own name, as on the weapons page and in the unlock note
		const ELevelGun Gun = LevelGuns::Of(Weapon, false);
		if (Gun != ELevelGun::Other) return LevelGuns::Label(LevelGuns::Key(Gun));
		return Weapon->HudName.IsEmpty() ? WeaponName(Weapon->GetWeaponTypeConst()) : Weapon->HudName;
	}
}

UTexture2D* UMatchHudWidget::IconFor(const AWeapon* Weapon) const
{
	return Weapon->HudIcon ? Weapon->HudIcon.Get() : IconFor((uint8)Weapon->GetWeaponTypeConst());
}

void UMatchHudWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	LoadMap();

	const TPair<EWeaponType, const TCHAR*> Icons[] = {
		{ EWeaponType::EWT_AssualtRifle, TEXT("AR") }, { EWeaponType::EWT_RocketLuncher, TEXT("Rocket") },
		{ EWeaponType::EWT_Pistol, TEXT("Pistol") }, { EWeaponType::EWT_SMG, TEXT("SMG") },
		{ EWeaponType::EWT_ShotGun, TEXT("Shotgun") }, { EWeaponType::EWT_SniperRifle, TEXT("Sniper") },
		{ EWeaponType::EWT_GranadeLuncher, TEXT("GrenadeLauncher") }, { EWeaponType::EWT_LMG, TEXT("LMG") }, { EWeaponType::EWT_Marksman, TEXT("Dragunov") } };
	for (const TPair<EWeaponType, const TCHAR*>& It : Icons)
	{
		const FString Path = FString::Printf(TEXT("/Game/BluePrints/HUD/WeaponIcons/T_WeaponIcon_%s.T_WeaponIcon_%s"), It.Value, It.Value);
		if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *Path))
		{
			WeaponIcons.Add((uint8)It.Key, Tex);
		}
	}
	for (const FKnifeShape& Each : KnifeLook::All())   // docs/weapons/knives/make_silhouettes.js
	{
		const FString Name = FString(TEXT("T_WeaponIcon_Knife_")) + Each.Key, Package = TEXT("/Game/BluePrints/HUD/WeaponIcons/") + Name;
		if (FPackageName::DoesPackageExist(Package)) if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".") + Name))) KnifeIcons.Add(Each.Key, Tex);
	}
}

UTexture2D* UMatchHudWidget::IconFor(uint8 WeaponType) const
{
	const TObjectPtr<UTexture2D>* Found = WeaponIcons.Find(WeaponType);
	return Found ? Found->Get() : nullptr;
}

FSlateFontInfo UMatchHudWidget::Font(int32 Size, bool bOutline) const
{
	FSlateFontInfo F = bHasFont ? BaseFont : FCoreStyle::GetDefaultFontStyle("Bold", Size);
	F.Size = Size;
	F.OutlineSettings.OutlineSize = bOutline ? 2 : 0;
	F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.75f);
	return F;
}

FVector2f UMatchHudWidget::Measure(const FString& Text, const FSlateFontInfo& InFont) const
{
	if (!FSlateApplication::IsInitialized()) return FVector2f::ZeroVector;
	const TSharedRef<FSlateFontMeasure> M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	return FVector2f(M->Measure(Text, InFont));
}

int32 UMatchHudWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Base = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const int32 LBack = Base + 1, LFill = Base + 2, LText = Base + 3;
	const FVector2f S = FVector2f(AllottedGeometry.GetLocalSize());
	const double Now = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;
	using namespace MatchHud;

	auto Box = [&](const FGeometry& G, int32 L, FVector2f Pos, FVector2f Size, const FLinearColor& C, const FSlateBrush* Brush)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, L, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Brush, ESlateDrawEffect::None, C);
	};
	auto Rect = [&](FVector2f Pos, FVector2f Size, const FLinearColor& C) { Box(AllottedGeometry, LBack, Pos, Size, C, &RoundBrush); };
	auto Text = [&](int32 L, FVector2f Pos, const FString& Str, const FSlateFontInfo& F, const FLinearColor& C)
	{
		FSlateDrawElement::MakeText(OutDrawElements, L, AllottedGeometry.ToPaintGeometry(Measure(Str, F), FSlateLayoutTransform(Pos)), Str, F, ESlateDrawEffect::None, C);
	};
	auto Slanted = [&](FVector2f Pos, FVector2f Size)
	{
		return AllottedGeometry.MakeChild(Size, FSlateLayoutTransform(Pos), FSlateRenderTransform(FShear2D(-0.14f, 0.f)), FVector2f(0.5f, 0.5f));
	};

	const float M = 28.f;
	APlayerController* PC = GetOwningPlayer();

	// ---------------- crosshair ----------------
	if (const AShooterHud* Hud = PC ? Cast<AShooterHud>(PC->GetHUD()) : nullptr)
	{
		const FHUDPackage& Cross = Hud->GetHUDPackage();
		const float Dt = FMath::Clamp((float)(Now - CrosshairTime), 0.f, 0.1f);
		CrosshairTime = Now;
		const bool bCross = Cross.bShowCrosshair && UMatchBoardWidget::Presence() <= 0.f;   // it would shine through the rows of the open board
		CrosshairAlpha = FMath::FInterpConstantTo(CrosshairAlpha, bCross ? 1.f : 0.f, Dt, bCross ? 8.f : 14.f);
		CrosshairOpen = FMath::FInterpConstantTo(CrosshairOpen, Cross.bDotOnly ? 0.f : 1.f, Dt, 9.f);
		// The glass of a tube sight sits in the tube: asked for now, not taken from the last tick, or it would trail behind the gun
		const AShooterCharacter* Holder = Cast<AShooterCharacter>(PC->GetPawn());
		FVector2f GlassAt;
		float Opening = 0.f, Roll = 0.f;
		if (Cross.OpticAlpha > 0.f && Holder && Holder->FirstPersonRig && Holder->FirstPersonRig->GetOpticView(GlassAt, Opening, Roll))
		{
			PaintOptic(AllottedGeometry, OutDrawElements, Base, S * 0.5f + GlassAt * S.X * 0.5f, Opening * S.X * 0.5f, Roll, Cross.OpticAlpha, Cross.OpticLabel, Cross.Reticle, Cross.ReticleTone);
		}
		else if (Cross.OpticAlpha > 0.f)
		{
			// Window sights: each has its own design, exactly on the aim point
			FHudPaint P(AllottedGeometry, OutDrawElements, BaseFont, bHasFont);
			P.Alpha = Cross.OpticAlpha;
			FSightReticle::Paint(P, LBack, S * 0.5f, Cross.ReticleSize, Cross.Reticle, Cross.ReticleTone);
		}
		// Sniper scope: lens, edge and cross are one picture round the point the shot goes to, so they cannot come apart.
		// In: the eye dips into the dark tube and the picture opens. Out: it fades
		const bool bInto = Cross.ScopeAlpha >= ScopeShown;
		ScopeShown = bInto ? Cross.ScopeAlpha : FMath::FInterpConstantTo(ScopeShown, Cross.ScopeAlpha, Dt, 9.f);
		if (ScopeShown > 0.f && Cross.ScopeRadius > 0.f)
		{
			const FVector2f C = S * 0.5f;
			const float Full = Cross.ScopeRadius * S.Y;
			const float R = Full * (bInto ? FMath::Lerp(0.8f, 1.f, FMath::SmoothStep(0.3f, 1.f, ScopeShown)) : 1.f) * (1.f - 0.05f * Cross.ScopeKick);
			const float Dark = bInto ? FMath::SmoothStep(0.f, 0.3f, ScopeShown) : 0.8f * ScopeShown;
			const float Inside = bInto ? Dark * (1.f - FMath::SmoothStep(0.35f, 0.9f, ScopeShown)) : 0.f;

			// Rings from the middle outwards: how far, how light, how dense. The colours in between are blended by the graphics card
			struct FRing { float At; float Grey; float Alpha; };
			const FRing Rings[] = { { 0.f, 0.f, 0.f }, { 0.78f * R, 0.f, 0.f }, { 0.88f * R, 0.f, 0.07f }, { 0.94f * R, 0.f, 0.24f }, { 0.975f * R, 0.f, 0.58f }, { R, 0.f, 1.f },
				{ R * 1.008f, 0.022f, 1.f }, { R * 1.03f, 0.006f, 1.f }, { R * 1.1f, 0.001f, 1.f }, { (float)S.Size(), 0.f, 1.f } };
			constexpr int32 Sides = 180, Count = UE_ARRAY_COUNT(Rings);
			const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(FHudPaint::Blank());
			if (const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy())
			{
				const FSlateRenderTransform ToScreen = AllottedGeometry.ToPaintGeometry().GetAccumulatedRenderTransform();
				TArray<FSlateVertex> Points;
				TArray<SlateIndex> Corners;
				Points.Reserve(Count * (Sides + 1));
				Corners.Reserve((Count - 1) * Sides * 6);
				for (int32 k = 0; k < Count; ++k) for (int32 i = 0; i <= Sides; ++i)
				{
					const float Turn = UE_TWO_PI * i / Sides;
					const uint8 Shade = (uint8)FMath::RoundToInt(FMath::Sqrt(Rings[k].Grey) * 255.f);
					const FColor Tone(Shade, Shade, Shade, (uint8)FMath::RoundToInt(FMath::Max(Rings[k].Alpha * Dark, Inside) * 255.f));
					Points.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(ToScreen, C + FVector2f(FMath::Cos(Turn), FMath::Sin(Turn)) * Rings[k].At, Proxy->StartUV + Proxy->SizeUV * 0.5f, Tone));
				}
				for (int32 k = 0; k + 1 < Count; ++k) for (int32 i = 0; i < Sides; ++i)
				{
					const SlateIndex A = k * (Sides + 1) + i, B = A + Sides + 1;
					Corners.Append({ A, B, (SlateIndex)(A + 1), (SlateIndex)(A + 1), B, (SlateIndex)(B + 1) });
				}
				FSlateDrawElement::MakeCustomVerts(OutDrawElements, Base, Handle, Points, Corners, nullptr, 0, 0);
			}

			// The cross, in whole screen pixels: an even number of them is the same on both sides of the middle
			const float Pixel = 1.f / FMath::Max(AllottedGeometry.Scale, 0.01f);
			const float Thin = 2.f * FMath::Max(1, FMath::RoundToInt(S.Y / Pixel / 1400.f)) * Pixel;
			auto Snap = [Pixel](float Length) { return FMath::RoundToFloat(Length / Pixel) * Pixel; };
			const float A = bInto ? FMath::SmoothStep(0.5f, 1.f, ScopeShown) : 0.f;   // no cross once the gun comes down
			const FLinearColor Ink(0.004f, 0.004f, 0.005f, 0.94f * A);
			const FLinearColor Lit(0.95f, 0.05f, 0.03f, A);
			const FSlateBrush* Plain = FCoreStyle::Get().GetBrush("WhiteBrush");
			// From, To: distance from the middle along D; Width across it
			auto Bar = [&](FVector2f D, float From, float To, float Width, const FLinearColor& Color)
			{
				const FVector2f P = D * Snap(From), Q = D * Snap(To), Half = FVector2f(FMath::Abs(D.Y), FMath::Abs(D.X)) * (Width * 0.5f);
				const FVector2f Lo(FMath::Min(P.X, Q.X), FMath::Min(P.Y, Q.Y)), Hi(FMath::Max(P.X, Q.X), FMath::Max(P.Y, Q.Y));
				Box(AllottedGeometry, LBack, C + Lo - Half, Hi - Lo + Half * 2.f, Color, Plain);
			};
			// A jump shot goes anywhere in the cone: the lines open as far as it reaches and the middle is empty
			const float Air = Cross.AirShare;
			const float LensFov = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 20.f;
			const float Cone = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Cross.CrosshairSpreadDeg, 0.f, 60.f))) / FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(LensFov, 1.f, 170.f) * 0.5f)) * S.X * 0.5f;
			const float Hole = Air > 0.f ? FMath::Min(Cone, 0.6f * R) : 0.f;
			// A scope that was put on brings its own cross, on the same middle
			const bool bOwnCross = Cross.Reticle.ToString().StartsWith(TEXT("Long"));
			if (bOwnCross && A > 0.f)
			{
				FHudPaint P(AllottedGeometry, OutDrawElements, BaseFont, bHasFont);
				P.Alpha = A * (1.f - 0.85f * Air);
				const bool bScreen = Cross.Reticle == TEXT("LongDigital");   // glows by itself, the others are etched into the glass
				FSightReticle::Paint(P, LBack, C, R / 150.f, Cross.Reticle, bScreen ? Cross.ReticleTone : FLinearColor(0.004f, 0.004f, 0.005f, 0.94f));
				FSightReticle::Paint(P, LFill, C, R / 150.f, TEXT("LongDot"), Cross.ReticleTone);
			}
			else for (const FVector2f D : { FVector2f(1, 0), FVector2f(-1, 0), FVector2f(0, 1), FVector2f(0, -1) })
			{
				const bool bUp = D.Y < 0.f, bDown = D.Y > 0.f;
				if (Hole < 0.1f * Full) Bar(D, FMath::Max(0.03f * Full, Hole), 0.1f * Full, Thin, Ink);
				Bar(D, FMath::Max(0.1f * Full, Hole), FMath::Max((bUp ? 0.97f : 0.62f) * R, Hole), Thin, Ink);
				if (!bUp) Bar(D, 0.62f * R, 0.97f * R, Thin * 3.f, Ink);
				for (int32 i = 1; i <= 5; ++i)
				{
					if (0.1f * i * Full < Hole) continue;
					const float At = Snap(0.1f * i * Full), Half = Snap((bDown ? 0.018f + 0.009f * i : i % 2 ? 0.014f : 0.024f) * Full);
					Bar(D, At - Thin * 0.5f, At + Thin * 0.5f, Half * 2.f, Ink);
				}
			}
			if (!bOwnCross) Box(AllottedGeometry, LFill, C - FVector2f(Thin * 1.5f), FVector2f(Thin * 3.f), Lit * FLinearColor(1.f, 1.f, 1.f, 1.f - Air), &RoundBrush);

			// How far it is zoomed: clear after a change, then only faint
			const AShooterCharacter* Viewer = Cast<AShooterCharacter>(PC->GetPawn());
			if (const UCombatComponent* Arms = Viewer ? Viewer->GetCombat() : nullptr; Arms && A > 0.f)
			{
				const FHudPaint P(AllottedGeometry, OutDrawElements, BaseFont, bHasFont);
				const float Fresh = 1.f - FMath::SmoothStep(1.2f, 1.8f, float(Now - Arms->ScopeSteppedAt));
				const FVector2f At = C + FVector2f(0.f, R + (S.Y * 0.5f - R) * 0.42f);
				P.Text(LText, At, FString::Printf(TEXT("%dx"), Arms->GetScopeTimes()), P.Font(15 + FMath::RoundToInt(3.f * Fresh)), FMath::Lerp(FLinearColor(1.f, 1.f, 1.f, 0.4f), Amber, Fresh) * FLinearColor(1.f, 1.f, 1.f, A), 0.5f, 0.5f);
				if (!Arms->bKnowsScopeZoom && Arms->GetScopeSteps() > 1) P.Text(LText, At + FVector2f(0.f, 20.f), Viewer->IsUsingGamepadLook() ? ShooterBindings::PromptFor(this, TEXT("FireMode")) + TEXT(" to zoom") : FString(TEXT("Mouse wheel to zoom")), FHudPaint::Plain(11, false), FLinearColor(1.f, 1.f, 1.f, 0.6f * A), 0.5f, 0.5f);
			}
		}
		// A gun with a second way to look over it says so until it has been used once
		if (const UCombatComponent* Arms = Holder ? Holder->GetCombat() : nullptr; Arms && !UCombatComponent::bKnowsSights && Cross.OpticAlpha > 0.f && Arms->CanStepSight())
		{
			const FHudPaint P(AllottedGeometry, OutDrawElements, BaseFont, bHasFont);
			P.Text(LText, S * 0.5f + FVector2f(0.f, S.Y * 0.30f), Holder->IsUsingGamepadLook() ? ShooterBindings::PromptFor(this, TEXT("FireMode")) + TEXT(" to change sight") : FString(TEXT("Mouse wheel to change sight")), FHudPaint::Plain(11, false), FLinearColor(1.f, 1.f, 1.f, 0.6f * Cross.OpticAlpha), 0.5f, 0.5f);
		}
		if (CrosshairAlpha > 0.f)
		{
			// Distance from the centre to the edge of the real shot cone, so the marks show where shots can land
			const float Fov = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 90.f;
			const float HalfFovTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov, 5.f, 170.f) * 0.5f));
			const float ConeTan = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Cross.CrosshairSpreadDeg, 0.f, 60.f)));
			const float Gap = FMath::Min(Hud->GetCrosshairMinGap() + 3.f + ConeTan / HalfFovTan * S.Y * 16.f / 9.f * 0.5f + Cross.CrosshairKickPx + CrosshairBusy * 9.f, Hud->GetCrosshairMaxGap());

			const bool bOnEnemy = Cross.CrosshairColor.G < 0.5f;
			const FLinearColor Tint = bOnEnemy ? Red : Amber;
			const FVector2f C = S * 0.5f;

			// The marks live with the player: they bob with the steps, trail quick turns, and open and tilt while the hands are busy
			const AShooterCharacter* Me = Cast<AShooterCharacter>(PC->GetPawn());
			const float Speed = Me ? Me->GetVelocity().Size2D() : 0.f;
			const bool bAir = Me && FMath::Abs(Me->GetVelocity().Z) > 60.f;
			CrosshairBusy = FMath::FInterpTo(CrosshairBusy, Me && (Me->GetCombatState() != ECombatState::ECS_Unoccupied || Me->IsInspecting()) ? 1.f : 0.f, Dt, 9.f);
			CrosshairMove = FMath::FInterpTo(CrosshairMove, bAir ? 0.f : FMath::Clamp(Speed / 600.f, 0.f, 1.2f), Dt, 8.f);
			CrosshairStep = FMath::Fmod(CrosshairStep + Speed * Dt / 260.f * UE_TWO_PI, UE_TWO_PI);
			const FRotator Look = PC->GetControlRotation();
			const FRotator Turn = (Look - CrosshairView).GetNormalized();
			CrosshairView = Look;
			const FVector2f TurnRate = Dt > UE_SMALL_NUMBER ? FVector2f(Turn.Yaw, -Turn.Pitch) / Dt : FVector2f::ZeroVector;
			const FVector2f LagTarget(FMath::Clamp(-TurnRate.X * 0.025f, -7.f, 7.f), FMath::Clamp(-TurnRate.Y * 0.025f, -7.f, 7.f));
			CrosshairLag += (LagTarget - CrosshairLag) * FMath::Clamp(Dt * 10.f, 0.f, 1.f);

			FVector2f Drift = CrosshairLag;
			Drift.X += FMath::Sin(CrosshairStep) * 3.f * CrosshairMove + FMath::Sin(Now * 1.1) * 0.6f;
			Drift.Y += FMath::Abs(FMath::Cos(CrosshairStep)) * 2.4f * CrosshairMove + FMath::Sin(Now * 1.7) * 0.6f;
			Drift += FVector2f(FMath::Sin(Now * 3.1) * 3.f, 7.f + FMath::Sin(Now * 4.3) * 2.f) * CrosshairBusy;
			const float Tilt = FMath::DegreesToRadians(FMath::Sin(CrosshairStep) * 1.5f * CrosshairMove + (14.f + FMath::Sin(Now * 2.6) * 4.f) * CrosshairBusy);
			const float TiltS = FMath::Sin(Tilt), TiltC = FMath::Cos(Tilt);
			const float Dim = 1.f - 0.55f * CrosshairBusy;

			auto Stroke = [&](TArray<FVector2f> Points, float Width, float Alpha)
			{
				Alpha *= Dim;
				for (FVector2f& P : Points)
				{
					const FVector2f V = P - C;
					P = C + Drift + FVector2f(V.X * TiltC - V.Y * TiltS, V.X * TiltS + V.Y * TiltC);
				}
				if (Points.Num() == 2)
				{
					// Straight marks as solid bars: hairlines get lost at small sizes
					const FVector2f Mid = (Points[0] + Points[1]) * 0.5f, Along = Points[1] - Points[0];
					const FSlateRenderTransform Spin(FQuat2D(FMath::Atan2(Along.Y, Along.X)));
					for (int32 Pass = 0; Pass < 2; ++Pass)
					{
						const float Grow = Pass == 0 ? 2.f : 0.f;
						const FVector2f Size(Along.Size() + Grow, Width + Grow);
						FSlateDrawElement::MakeBox(OutDrawElements, Pass == 0 ? LBack : LFill, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(Mid - Size * 0.5f), Spin, FVector2f(0.5f, 0.5f)),
							FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Pass == 0 ? FLinearColor(0.f, 0.f, 0.f, 0.5f * Alpha * CrosshairAlpha) : Tint * FLinearColor(1.f, 1.f, 1.f, Alpha * CrosshairAlpha));
					}
					return;
				}
				// Dark edge first, so the amber reads on sky, sand and muzzle flash alike
				FSlateDrawElement::MakeLines(OutDrawElements, LBack, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.55f * Alpha * CrosshairAlpha), true, Width + 2.f);
				FSlateDrawElement::MakeLines(OutDrawElements, LFill, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Tint * FLinearColor(1.f, 1.f, 1.f, Alpha * CrosshairAlpha), true, Width);
			};
			auto Arc = [&](float Radius, float FromDeg, float ToDeg, float Width, float Alpha)
			{
				TArray<FVector2f> Points;
				for (int32 i = 0; i <= 12; ++i)
				{
					const float A = FMath::DegreesToRadians(FMath::Lerp(FromDeg, ToDeg, i / 12.f));
					Points.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Radius);
				}
				Stroke(Points, Width, Alpha);
			};
			// Thin toward the target, solid on the outside
			auto Mark = [&](FVector2f Dir, float Length, float Alpha)
			{
				Stroke({ C + Dir * Gap, C + Dir * (Gap + Length) }, 1.75f, Alpha);
				Stroke({ C + Dir * (Gap + Length * 0.5f), C + Dir * (Gap + Length) }, 3.5f, Alpha);
			};

			const float Open = CrosshairOpen;
			if (Open > 0.01f)
			{
				const FVector2f L(-1.f, 0.f), R(1.f, 0.f), D(0.f, 1.f);
				switch ((EWeaponType)Cross.WeaponType)
				{
				case EWeaponType::EWT_ShotGun:
					// The pellet circle
					for (int32 q = 0; q < 4; ++q) Arc(Gap + 4.f, q * 90.f + 18.f, q * 90.f + 72.f, 2.5f, Open);
					break;
				case EWeaponType::EWT_RocketLuncher:
				case EWeaponType::EWT_GranadeLuncher:
					// Chevron with drop marks under it
					Stroke({ C + FVector2f(-9.f, 13.f), C + FVector2f(0.f, 5.f), C + FVector2f(9.f, 13.f) }, 2.5f, Open);
					Stroke({ C + FVector2f(-6.f, 22.f), C + FVector2f(6.f, 22.f) }, 2.f, Open * 0.75f);
					Stroke({ C + FVector2f(-3.5f, 30.f), C + FVector2f(3.5f, 30.f) }, 2.f, Open * 0.5f);
					Arc(Gap + 22.f, 150.f, 210.f, 2.f, Open * 0.8f);
					Arc(Gap + 22.f, -30.f, 30.f, 2.f, Open * 0.8f);
					break;
				case EWeaponType::EWT_SniperRifle:
				case EWeaponType::EWT_Marksman:
					Mark(L, 18.f, Open);
					Mark(R, 18.f, Open);
					Mark(D, 12.f, Open * 0.8f);
					break;
				case EWeaponType::EWT_Pistol:
					Mark(L, 11.f, Open);
					Mark(R, 11.f, Open);
					Mark(D, 9.f, Open);
					break;
				default:
					// Open at the top so it never covers a head
					Mark(L, 15.f, Open);
					Mark(R, 15.f, Open);
					Mark(D, 12.f, Open);
					// Short upright caps close off the side marks
					for (const float Side : { -1.f, 1.f })
					{
						const FVector2f Cap = C + FVector2f(Side * (Gap + 19.f), 0.f);
						Stroke({ Cap - FVector2f(0.f, 5.f), Cap + FVector2f(0.f, 5.f) }, 2.f, Open * 0.85f);
					}
					break;
				}
			}
			// The dot is the true aim point, so it only moves when there is nothing to shoot
			const float Dot = bOnEnemy ? 6.f : 5.f;
			const FVector2f DotC = C + Drift * CrosshairBusy;
			const UCombatComponent* Hands = Me ? Me->GetCombat() : nullptr;
			const bool bLaserDot = Hands && Hands->GetHudEquippedWeapon() && Hands->GetHudEquippedWeapon()->bLaserDot;
			if (!bLaserDot) Box(AllottedGeometry, LBack, DotC - FVector2f(Dot * 0.5f + 1.f), FVector2f(Dot + 2.f), FLinearColor(0.f, 0.f, 0.f, 0.6f * CrosshairAlpha * Dim), &RoundBrush);
			if (!bLaserDot) Box(AllottedGeometry, LFill, DotC - FVector2f(Dot * 0.5f), FVector2f(Dot), Tint * FLinearColor(1.f, 1.f, 1.f, CrosshairAlpha * Dim), &RoundBrush);
		}
	}

	// Where the hits come from
	if (const AShooterCharacter* Struck = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr; Struck && Struck->HitsFrom.Num() > 0 && !Struck->IsElimed() && PC->PlayerCameraManager && UMatchBoardWidget::Presence() <= 0.f)
	{
		FHitFrom::Paint(FHudPaint(AllottedGeometry, OutDrawElements, BaseFont, bHasFont), LBack, S * 0.5f, S.Y, Struck->HitsFrom, Struck->GetActorLocation(), PC->PlayerCameraManager->GetCameraRotation().Yaw, Struck->GetWorld()->GetTimeSeconds());
	}
	PaintMarks(AllottedGeometry, OutDrawElements, LBack, Now);
	PaintMinimap(AllottedGeometry, OutDrawElements, LBack, Now);
	PaintStats(AllottedGeometry, OutDrawElements, LBack, Now);
	PaintScore(AllottedGeometry, OutDrawElements, LBack, Now);
	PaintKill(AllottedGeometry, OutDrawElements, LBack, Now);

	PaintSearch(AllottedGeometry, OutDrawElements, LBack, Now);
	PaintMoney(AllottedGeometry, OutDrawElements, LBack);
	PaintPickup(AllottedGeometry, OutDrawElements, LBack, Now);

	// ---------------- weapon panel (bottom right) ----------------
	AShooterCharacter* Pawn = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	UCombatComponent* Combat = Pawn ? Pawn->getCombatComponent() : nullptr;
	AWeapon* Weapon = Combat ? Combat->GetHudEquippedWeapon() : nullptr;

	// Cooking a frag: a hairline round the aim point runs out with the fuse, and warms to red at its end. No numbers, no blinking
	float FuseLeft = 0.f, Fuse = 1.f;
	if (Combat && Combat->GetCooking(FuseLeft, Fuse))
	{
		const float Left = FMath::Clamp(FuseLeft / FMath::Max(Fuse, 0.1f), 0.f, 1.f);
		const FLinearColor Tint = FMath::Lerp(FLinearColor(1.f, 0.10f, 0.06f), FLinearColor(1.f, 1.f, 1.f), FMath::SmoothStep(0.6f, 1.5f, FuseLeft)).CopyWithNewOpacity(0.85f);
		const FVector2f C = S * 0.5f;
		TArray<FVector2f> Points;
		for (int32 i = 0; i <= 48; ++i)
		{
			const float A = -UE_HALF_PI - UE_TWO_PI * Left * i / 48.f;
			Points.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 24.f);
		}
		if (Left > 0.01f) FSlateDrawElement::MakeLines(OutDrawElements, LFill, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Tint, true, 1.5f);
	}
	// ---- What the weapon block is made of ----
	constexpr float BlockWide = 150.f, ActiveMaxH = 38.f, BackMaxH = 22.f, BackScale = 0.58f;
	auto Paint = [&](UTexture2D* Tex, FVector2f BR, FVector2f Size, const FLinearColor& C)
	{
		if (Tex == nullptr || Size.X < 1.f) return;
		FSlateBrush Brush;
		Brush.SetResourceObject(Tex);
		Brush.ImageSize = FVector2D(Size);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		FSlateDrawElement::MakeBox(OutDrawElements, LFill, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(BR - Size + FVector2f(1.5f, 1.5f))), &Brush, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, 0.45f * C.A));
		FSlateDrawElement::MakeBox(OutDrawElements, LText, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(BR - Size)), &Brush, ESlateDrawEffect::None, C);
	};
	auto Fit = [&](UTexture2D* Tex, float Wide, bool bActive)
	{
		if (Tex == nullptr) return FVector2f::ZeroVector;
		const FVector2f Own((float)Tex->GetSizeX(), (float)Tex->GetSizeY());
		return Own * FMath::Min(Wide * (bActive ? 1.f : BackScale) / Own.X, (bActive ? ActiveMaxH : BackMaxH) / Own.Y);
	};
	auto DisplayWidth = [](EWeaponType T) -> float
	{
		switch (T)
		{
		case EWeaponType::EWT_LMG:            return 146.f;
		case EWeaponType::EWT_SniperRifle:
		case EWeaponType::EWT_Marksman:       return 146.f;
		case EWeaponType::EWT_RocketLuncher:  return 142.f;
		case EWeaponType::EWT_AssualtRifle:   return 128.f;
		case EWeaponType::EWT_ShotGun:        return 118.f;
		case EWeaponType::EWT_GranadeLuncher: return 106.f;
		case EWeaponType::EWT_SMG:            return 66.f;
		case EWeaponType::EWT_Pistol:         return 62.f;
		default:                              return 100.f;
		}
	};
	auto FitSize = [&](const AWeapon* Of, bool bActive) { return Fit(IconFor(Of), DisplayWidth(Of->GetWeaponTypeConst()), bActive); };
	// Two rows round this middle, the lower one from SmokeY on. Gives back how far to the left they reach
	const bool bShop = SearchShop::IsHere(GetWorld());
	auto Grenades = [&](float InfoC, float SmokeY) -> float
	{
		const int32 Frags = Combat->GetGernades(), MaxFrags = FMath::Max(bShop ? SearchShop::MostOf(EShopKind::Frag) : Combat->GetMaxGernades(), Frags);
		const int32 Smokes = Combat->GetSmokeGernades(), Others = bShop ? Combat->GetOtherTactical() : 0;   // there both kinds are carried, the one that is not chosen stands behind
		const int32 MaxSmokes = FMath::Max(bShop ? SearchShop::MostTactical : Combat->GetMaxSmokeGernades(), Smokes + Others);
		const float FragY = SmokeY - 16.f;
		float X = InfoC + (MaxSmokes * 11.f - 4.f) * 0.5f;
		for (int32 i = MaxSmokes - 1; i >= 0; --i)
		{
			X -= 7.f;
			const bool bHave = i < Smokes + Others, bBehind = bHave && i >= Smokes;
			const FLinearColor Dim(1.f, 1.f, 1.f, bBehind ? 0.4f : 1.f);
			if (Combat->HasFlash() != bBehind)
			{
				// Flashbang: a slim tube with its holes
				Box(AllottedGeometry, LFill, FVector2f(X + 1.f, SmokeY), FVector2f(5.f, 12.f), bHave ? Amber * Dim : Empty, &RoundBrush);
				if (bHave) for (const float Hole : { 3.f, 6.f, 9.f }) Box(AllottedGeometry, LText, FVector2f(X + 2.5f, SmokeY + Hole - 0.75f), FVector2f(2.f, 1.5f), SmokeBand, FCoreStyle::Get().GetBrush("WhiteBrush"));
				X -= 4.f;
				continue;
			}
			Box(AllottedGeometry, LFill, FVector2f(X, SmokeY), FVector2f(7.f, 12.f), bHave ? Smoke * Dim : Empty, &RoundBrush);
			if (bHave) Box(AllottedGeometry, LText, FVector2f(X, SmokeY + 4.5f), FVector2f(7.f, 2.f), SmokeBand, FCoreStyle::Get().GetBrush("WhiteBrush"));
			X -= 4.f;
		}
		float Left = X;
		X = InfoC + (MaxFrags * 11.f - 2.f) * 0.5f;
		for (int32 i = MaxFrags - 1; i >= 0; --i)
		{
			X -= 9.f;
			const bool bHave = i < Frags;
			Box(AllottedGeometry, LFill, FVector2f(X, FragY + 2.f), FVector2f(9.f, 11.f), bHave ? Frag : Empty, &PillBrush);
			if (bHave)
			{
				Box(AllottedGeometry, LText, FVector2f(X + 2.f, FragY), FVector2f(5.f, 3.f), FragDark, &RoundBrush);
				Box(AllottedGeometry, LText, FVector2f(X + 6.f, FragY + 1.f), FVector2f(2.f, 6.f), FragDark, &RoundBrush);
			}
			X -= 2.f;
		}
		return FMath::Min(Left, X);
	};
	// Rounded, with a soft feathered edge: a solid core plus a few wider, fainter rounded layers around it
	auto Backdrop = [&](float FromX, float FromY)
	{
		const FVector2f CorePos(FromX, FromY);
		const FVector2f CoreSize(S.X - M + 10.f - CorePos.X, S.Y - M + 12.f - CorePos.Y);
		const float CoreRadius = 16.f;
		const int32 Layers = 6;
		const float Step = 3.f;
		for (int32 i = Layers; i >= 1; --i)
		{
			const float Grow = i * Step;
			FSlateRoundedBoxBrush Soft(FLinearColor::White, CoreRadius + Grow);
			const float T = 1.f - float(i) / (Layers + 1);
			Box(AllottedGeometry, Base, CorePos - FVector2f(Grow, Grow), CoreSize + FVector2f(Grow, Grow) * 2.f,
				FLinearColor(Glass.R, Glass.G, Glass.B, Glass.A * 0.16f * T), &Soft);
		}
		FSlateRoundedBoxBrush Core(FLinearColor::White, CoreRadius);
		Box(AllottedGeometry, Base, CorePos, CoreSize, FLinearColor(Glass.R, Glass.G, Glass.B, Glass.A * 0.85f), &Core);
	};

	// The third row, on top: what is carried and not at hand. The own knife while a gun is up, the other gun while the knife is
	constexpr float ThirdH = 17.f, ThirdGap = 6.f, ThirdRise = 20.f;
	auto Third = [&](UTexture2D* Tex, const FVector2f& BackBR, float Wide, float Seen)
	{
		const float Line = BackBR.Y - BackMaxH - ThirdGap;
		Box(AllottedGeometry, LFill, FVector2f(BackBR.X - BlockWide, Line), FVector2f(BlockWide, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.08f), FCoreStyle::Get().GetBrush("WhiteBrush"));
		if (Tex == nullptr) return;
		const FVector2f Own((float)Tex->GetSizeX(), (float)Tex->GetSizeY()), Size = Own * FMath::Min(Wide / Own.X, ThirdH / Own.Y);
		Paint(Tex, FVector2f(BackBR.X, Line - ThirdGap - (ThirdH - Size.Y) * 0.5f), Size, FLinearColor(1.f, 1.f, 1.f, 0.45f * Seen));
	};
	auto OwnBlade = [&]() -> UTexture2D*
	{
		const TObjectPtr<UTexture2D>* Blade = Pawn->GetKnife() ? KnifeIcons.Find(Pawn->GetKnife()->GetKnife()) : nullptr;
		return Blade ? Blade->Get() : nullptr;
	};

	// The knife needs no numbers: its silhouette where the gun in hand stands, the gun waits above it
	if (Combat && Combat->KnifeOut() && !Combat->IsHoldingFlagForHud() && !Pawn->IsElimed())
	{
		LastMag = -1;
		if (!bKnifeShown) { bKnifeShown = true; KnifeTime = Now; }
		const float T = 1.f - FMath::Pow(1.f - FMath::Clamp((float)(Now - KnifeTime) / 0.28f, 0.f, 1.f), 3.f);
		const float Bottom = S.Y - M, High = Bottom - 104.f, InfoC = S.X - M - 24.f;
		const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
		const float DividerX = FMath::Min(InfoC - 26.f, Grenades(InfoC, High + 54.f)) - 14.f, BlockR = DividerX - 14.f;
		Box(AllottedGeometry, LFill, FVector2f(DividerX, High + 4.f - ThirdRise), FVector2f(1.f, Bottom - High - 6.f + ThirdRise), FLinearColor(1.f, 1.f, 1.f, 0.10f), Solid);
		const FSlateFontInfo NameFont = NameLetters(11);
		const FString Name = Pawn->GetKnife()->GetTitle();
		const FVector2f NS = Measure(Name, NameFont);
		const float NameY = Bottom - Measure(TEXT("A"), NameFont).Y + 3.f;
		const FVector2f ActiveBR(BlockR, NameY - 4.f), BackBR(BlockR, ActiveBR.Y - ActiveMaxH - 14.f);
		Box(AllottedGeometry, LFill, FVector2f(BlockR - BlockWide, BackBR.Y + 7.f), FVector2f(BlockWide, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.08f), Solid);
		const FLinearColor BackC(1.f, 1.f, 1.f, 0.45f);
		if (Weapon) Paint(IconFor(Weapon), FMath::Lerp(ActiveBR, BackBR, T), FMath::Lerp(FitSize(Weapon, true), FitSize(Weapon, false), T), FMath::Lerp(Amber, BackC, T));
		AWeapon* const Other = Combat->GetHudSecondaryWeapon();
		Third(Other ? IconFor(Other) : nullptr, BackBR, Other ? DisplayWidth(Other->GetWeaponTypeConst()) * BackScale : 0.f, T);
		if (UTexture2D* Blade = OwnBlade())
		{
			const FVector2f Size = Fit(Blade, 118.f, true);
			Paint(Blade, ActiveBR + FVector2f(10.f * (1.f - T), 0.f), Size, Amber * FLinearColor(1.f, 1.f, 1.f, T));
		}
		Text(LText, FVector2f(BlockR - NS.X, NameY), Name, NameFont, White * FLinearColor(1.f, 1.f, 1.f, 0.85f * (0.25f + 0.75f * T)));
		Backdrop(BlockR - FMath::Max(BlockWide, NS.X) - 18.f, High - 14.f - ThirdRise);
		return LText + 1;
	}
	if (Combat == nullptr || Weapon == nullptr || Combat->IsHoldingFlagForHud())
	{
		LastMag = -1;
		return LText + 1;
	}

	const int32 Mag = FMath::Max(Weapon->GetAmmo(), 0);
	const int32 Cap = FMath::Max(Weapon->GetMagCapacity(), 1);
	const int32 Reserve = FMath::Max(Combat->GetHudCarriedAmmo(), 0);
	if (LastWeapon != Weapon) { LastWeapon = Weapon; LastMag = Mag; }
	if (LastMag >= 0 && Mag < LastMag) { FiredFlashTime = Now; FiredSlot = Mag; }
	if (LastMag >= 0 && Mag > LastMag + 1) { ReloadTime = Now; ReloadFrom = LastMag; }
	LastMag = Mag;
	// Single-shot weapons (rocket launcher) are only "low" when empty
	const bool bLow = Cap <= 2 ? Mag == 0 : Mag <= FMath::Max(1, FMath::FloorToInt(Cap * 0.25f));
	const FLinearColor RoundColor = bLow ? Red : Amber;

	// Magazine (slanted); its look depends on the weapon
	const EWeaponType WType = Weapon->GetWeaponType();
	// Sniper: a short clip of upright rounds, as wide as it needs to be
	const bool bClip = WType == EWeaponType::EWT_SniperRifle;
	// Rifles: the curve of their own magazine, from the top down its middle
	const bool bCurved = WType == EWeaponType::EWT_AssualtRifle || WType == EWeaponType::EWT_Marksman;
	// Machine gun: its box, with the belt folded in it
	const bool bBelt = WType == EWeaponType::EWT_LMG;
	constexpr int32 Steps = 24;
	TArray<FVector2f> Spine;
	FVector2f CurveMin(0.f), CurveMax(0.f);
	const float MagW = Weapon->HudMagSize.X, MagL = Weapon->HudMagSize.Y;
	auto LeanAt = [&](float T) { return FMath::DegreesToRadians(Weapon->HudMagLean + Weapon->HudMagBend * FMath::Max(0.f, (T - Weapon->HudMagStraight) / (1.f - Weapon->HudMagStraight))); };
	if (bCurved)
	{
		Spine.Add(FVector2f(0.f));
		for (int32 i = 0; i < Steps; ++i)
		{
			const float Lean = LeanAt((i + 0.5f) / Steps);
			Spine.Add(Spine.Last() + FVector2f(FMath::Sin(Lean), FMath::Cos(Lean)) * (MagL / Steps));
		}
		for (int32 i = 0; i <= Steps; ++i)
		{
			const FVector2f Half = FVector2f(FMath::Cos(LeanAt(float(i) / Steps)), FMath::Sin(LeanAt(float(i) / Steps))).GetAbs() * (MagW * 0.5f);
			CurveMin = FVector2f::Min(CurveMin, Spine[i] - Half);
			CurveMax = FVector2f::Max(CurveMax, Spine[i] + Half);
		}
	}
	const FVector2f MagSize = bClip ? FVector2f(Cap * 9.f + (Cap - 1) * 3.f + 8.f, 62.f) : bCurved ? CurveMax - CurveMin : bBelt ? FVector2f(96.f, 100.f) : FVector2f(24.f, 100.f);
	const FVector2f MagPos(S.X - M - MagSize.X, S.Y - M - MagSize.Y);
	const FGeometry MagGeo = Slanted(MagPos, MagSize);
	const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
	float Shown = (float)Mag;
	const float ReloadAge = (float)(Now - ReloadTime);
	if (ReloadAge < 0.3f) Shown = FMath::Lerp((float)ReloadFrom, (float)Mag, ReloadAge / 0.3f);
	auto FlashOf = [&](int32 i, FLinearColor C)
	{
		if (i == FiredSlot)
		{
			const float Flash = 1.f - (float)(Now - FiredFlashTime) / 0.18f;
			if (Flash > 0.f) C = FMath::Lerp(C, FLinearColor::White, Flash);
		}
		return C;
	};
	const FLinearColor Brass(0.86f, 0.66f, 0.30f, 1.f);
	const FLinearColor BrassDark(0.55f, 0.40f, 0.16f, 1.f);
	const FLinearColor Copper(0.80f, 0.45f, 0.25f, 1.f);
	const FLinearColor Olive(0.42f, 0.47f, 0.28f, 1.f);
	const FLinearColor OliveDark(0.26f, 0.30f, 0.16f, 1.f);
	const FLinearColor ShellRed(0.78f, 0.20f, 0.17f, 1.f);

	if (WType == EWeaponType::EWT_RocketLuncher)
	{
		// One big rocket, upright: nose cone, olive body with a band, fins. Hollow outline when unloaded.
		const float W = MagSize.X, H = MagSize.Y;
		Box(MagGeo, LBack, FVector2f(-4.f, -4.f), FVector2f(W + 8.f, H + 8.f), Glass, &RoundBrush);
		const bool bLoaded = Shown >= 0.5f;
		const float Fill = FMath::Clamp(Shown, 0.f, 1.f);
		const FLinearColor Body = FlashOf(0, bLoaded ? Olive : Empty);
		const FLinearColor Dark = bLoaded ? OliveDark : Empty;
		const FLinearColor Tip = bLoaded ? (bLow ? Red : Amber) : Empty;
		const float BodyX = 6.f, BodyW = W - 12.f;
		Box(MagGeo, LFill, FVector2f(BodyX + 1.f, 2.f), FVector2f(BodyW - 2.f, 22.f), FlashOf(0, Tip), &PillBrush);   // nose
		Box(MagGeo, LFill, FVector2f(BodyX, 14.f), FVector2f(BodyW, H - 32.f), Body, Solid);                           // body
		Box(MagGeo, LText, FVector2f(BodyX, 30.f), FVector2f(BodyW, 4.f), Dark, Solid);                                // band
		Box(MagGeo, LFill, FVector2f(0.f, H - 26.f), FVector2f(5.f, 18.f), Dark, Solid);                               // fins
		Box(MagGeo, LFill, FVector2f(W - 5.f, H - 26.f), FVector2f(5.f, 18.f), Dark, Solid);
		Box(MagGeo, LFill, FVector2f(BodyX + 2.f, H - 18.f), FVector2f(BodyW - 4.f, 14.f), Dark, Solid);              // motor
		if (ReloadAge < 0.3f && Fill < 1.f)   // loading: body slides in from the bottom
		{
			Box(MagGeo, LText, FVector2f(BodyX, 2.f), FVector2f(BodyW, (H - 6.f) * (1.f - Fill)), Glass, Solid);
		}
	}
	else if (bCurved)
	{
		const FVector2f Shift = MagPos - CurveMin;
		// Along the magazine (0 top, 1 bottom) and across it (minus = front edge)
		auto At = [&](float T, float Side)
		{
			const float F = T * Steps;
			const int32 i = FMath::Clamp(FMath::FloorToInt(F), 0, Steps - 1);
			const float Lean = LeanAt(FMath::Clamp(T, 0.f, 1.f));
			return Shift + Spine[i] + (Spine[i + 1] - Spine[i]) * (F - i) + FVector2f(FMath::Cos(Lean), -FMath::Sin(Lean)) * Side;
		};
		auto Across = [&](int32 Layer, float T, float From, float To, float Thick, const FLinearColor& C)
		{
			FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), TArray<FVector2f>{ At(T, From), At(T, To) }, ESlateDrawEffect::None, C, true, Thick);
		};
		// A cartridge: brass case, copper tip towards the front
		auto Cartridge = [&](int32 Layer, float T, float Half, float Thick, const FLinearColor& Case, const FLinearColor& Tip)
		{
			Across(Layer, T, -Half * 0.1f, Half, Thick, Case);
			Across(Layer, T, -Half * 0.62f, -Half * 0.1f, Thick * 0.72f, Tip);
			Across(Layer, T, -Half * 0.95f, -Half * 0.62f, Thick * 0.4f, Tip);
			Across(Layer, T, Half - 2.f, Half, Thick, Case * FLinearColor(0.55f, 0.55f, 0.55f, 1.f));   // rim
		};
		const FLinearColor Case = bLow ? Red : FLinearColor(1.f, 0.66f, 0.2f, 1.f);
		const FLinearColor Tip = bLow ? Red * FLinearColor(0.6f, 0.6f, 0.6f, 1.f) : Copper;
		const int32 Have = FMath::FloorToInt(Shown + 0.001f);
		if (Have > 0) Cartridge(LBack, -4.6f / MagL, MagW * 0.5f - 4.f, 5.f, Case, Tip);   // the next one, between the lips
		if (UTexture2D* Picture = Weapon->HudMagPicture)
		{
			constexpr float Pad = 16.f;   // around the magazine in the picture
			FSlateBrush Brush;
			Brush.SetResourceObject(Picture);
			Brush.DrawAs = ESlateBrushDrawType::Image;
			FSlateDrawElement::MakeBox(OutDrawElements, LBack, AllottedGeometry.ToPaintGeometry(MagSize + FVector2f(Pad * 2.f), FSlateLayoutTransform(MagPos - FVector2f(Pad))), &Brush, ESlateDrawEffect::None, FLinearColor::White);
		}
		// Two to a row, as they lie in there; the rows empty from the top
		const int32 Rows = FMath::DivideAndRoundUp(Cap, 2);
		const float First = 8.5f / MagL, Pitch = (1.f - 7.f / MagL - First) / Rows;
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const int32 In = FMath::Clamp(Have - Row * 2, 0, 2);
			const float T = First + (Rows - Row - 0.5f) * Pitch, Thick = Pitch * MagL - 1.1f, Half = (MagW - 11.f) * 0.5f - 1.5f;
			if (In == 0) { Across(LFill, T, -Half, Half, Thick, FLinearColor(1.f, 1.f, 1.f, 0.05f)); continue; }
			const FLinearColor Dim = In == 2 ? FLinearColor::White : FLinearColor(0.55f, 0.55f, 0.55f, 1.f);
			Cartridge(LFill, T, Half, Thick, FlashOf(FiredSlot == Row * 2 || FiredSlot == Row * 2 + 1 ? FiredSlot : -1, Case * Dim), Tip * Dim);
		}
	}
	else if (bClip)
	{
		// Upright cartridges side by side: dark rim, brass case, copper bullet. Spent rounds leave a faint outline.
		Box(MagGeo, LBack, FVector2f(0.f, 0.f), MagSize, Glass, &RoundBrush);
		Box(MagGeo, LBack, FVector2f(-3.f, MagSize.Y - 5.f), FVector2f(MagSize.X + 6.f, 7.f), Glass, &RoundBrush);   // clip base
		const float RW = 9.f, Gap = 3.f, PadR = 4.f;
		const float RH = MagSize.Y - PadR * 2.f;
		for (int32 i = 0; i < Cap; ++i)
		{
			// rounds are used from the left, so the right-most stays loaded longest
			const int32 RoundSlot = Cap - 1 - i;
			const float X = PadR + RoundSlot * (RW + Gap);
			const bool bHave = i < FMath::FloorToInt(Shown + 0.001f);
			if (!bHave)
			{
				Box(MagGeo, LFill, FVector2f(X, PadR), FVector2f(RW, RH), Empty, &RoundBrush);
				continue;
			}
			const float BulletH = RH * 0.36f;
			FSlateRoundedBoxBrush Tip(FLinearColor::White, FVector4(RW * 0.5f, RW * 0.5f, 1.f, 1.f));
			Box(MagGeo, LFill, FVector2f(X + 1.f, PadR), FVector2f(RW - 2.f, BulletH + 2.f), FlashOf(i, Copper), &Tip);           // bullet
			Box(MagGeo, LFill, FVector2f(X, PadR + BulletH), FVector2f(RW, RH - BulletH - 3.f), FlashOf(i, bLow ? Red : Brass), Solid); // case
			Box(MagGeo, LText, FVector2f(X, PadR + BulletH), FVector2f(RW, 2.f), BrassDark, Solid);                              // neck line
			Box(MagGeo, LFill, FVector2f(X - 0.5f, PadR + RH - 3.f), FVector2f(RW + 1.f, 3.f), BrassDark, Solid);                  // rim
		}
	}
	else if (bBelt)
	{
		PaintBeltBox(AllottedGeometry, OutDrawElements, LBack, MagPos, Weapon, FMath::RoundToInt(Shown), Cap, bLow, (float)(Now - FiredFlashTime));
	}
	else if (WType == EWeaponType::EWT_ShotGun)
	{
		// Individual rounds lying in a narrow box: brass cartridges with copper tips (sniper) or red shells (shotgun)
		const bool bShells = WType == EWeaponType::EWT_ShotGun;
		Box(MagGeo, LBack, FVector2f(0.f, 0.f), MagSize, Glass, &RoundBrush);
		const float PadR = 3.f, Gap = 2.f;
		const float RowH = FMath::Min(16.f, (MagSize.Y - PadR * 2.f - Gap * (Cap - 1)) / Cap);
		const float RW = MagSize.X - PadR * 2.f;
		for (int32 i = 0; i < Cap; ++i)
		{
			const float Y = MagSize.Y - PadR - (i + 1) * RowH - i * Gap;
			const bool bHave = i < FMath::FloorToInt(Shown + 0.001f);
			if (!bHave)
			{
				Box(MagGeo, LFill, FVector2f(PadR, Y), FVector2f(RW, RowH), Empty, &RoundBrush);
				continue;
			}
			if (bShells)
			{
				const float BaseW = RW * 0.32f;
				Box(MagGeo, LFill, FVector2f(PadR + BaseW - 1.f, Y), FVector2f(RW - BaseW + 1.f, RowH), FlashOf(i, bLow ? Red : ShellRed), &RoundBrush);
				Box(MagGeo, LText, FVector2f(PadR, Y), FVector2f(BaseW, RowH), FlashOf(i, Brass), Solid);
				Box(MagGeo, LText, FVector2f(PadR, Y), FVector2f(2.f, RowH), BrassDark, Solid);
			}
			else
			{
				const float CaseW = RW * 0.62f;
				Box(MagGeo, LFill, FVector2f(PadR, Y + 1.f), FVector2f(CaseW, RowH - 2.f), FlashOf(i, bLow ? Red : Brass), Solid);        // case
				Box(MagGeo, LFill, FVector2f(PadR + CaseW - 1.f, Y + RowH * 0.18f), FVector2f(RW - CaseW + 1.f, RowH * 0.64f), FlashOf(i, Copper), &PillBrush); // bullet
				Box(MagGeo, LText, FVector2f(PadR, Y), FVector2f(2.5f, RowH), BrassDark, Solid);                                         // rim
			}
		}
	}
	else
	{
	Box(MagGeo, LBack, FVector2f(5.f, -6.f), FVector2f(MagSize.X - 10.f, 8.f), Glass, &RoundBrush);            // feed lips
	Box(MagGeo, LBack, FVector2f(0.f, 0.f), MagSize, Glass, &RoundBrush);                                     // body
	Box(MagGeo, LBack, FVector2f(-3.f, MagSize.Y - 4.f), FVector2f(MagSize.X + 6.f, 8.f), Glass, &RoundBrush); // base plate
	const float Pad = 4.f;
	const float Inner = MagSize.Y - Pad * 2.f;
	const float SlotGap = Cap <= 12 ? 3.f : (Cap <= 30 ? 2.f : 1.f);
	const float SlotH = (Inner - SlotGap * (Cap - 1)) / Cap;
	if (SlotH >= 1.5f)
	{
		for (int32 i = 0; i < Cap; ++i)
		{
			const float Y = MagSize.Y - Pad - (i + 1) * SlotH - i * SlotGap;
			FLinearColor C = i < FMath::FloorToInt(Shown + 0.001f) ? RoundColor : Empty;
			if (i == FiredSlot)
			{
				const float Flash = 1.f - (float)(Now - FiredFlashTime) / 0.18f;
				if (Flash > 0.f) C = FMath::Lerp(C, FLinearColor::White, Flash);
			}
			Box(MagGeo, LFill, FVector2f(Pad, Y), FVector2f(MagSize.X - Pad * 2.f, SlotH), C, &RoundBrush);
		}
	}
	else
	{
		const float FillH = Inner * FMath::Clamp(Shown / Cap, 0.f, 1.f);
		Box(MagGeo, LFill, FVector2f(Pad, Pad), FVector2f(MagSize.X - Pad * 2.f, Inner), Empty, &RoundBrush);
		Box(MagGeo, LFill, FVector2f(Pad, MagSize.Y - Pad - FillH), FVector2f(MagSize.X - Pad * 2.f, FillH), RoundColor, &RoundBrush);
	}
	}

	// ---- Layout: [weapon icons] [spare mags + grenades] [magazine], all bottom-aligned with the magazine ----
	const FSlateFontInfo SmallFont = Font(9, false);
	const float PanelBottom = MagPos.Y + MagSize.Y;
	const float PanelTop = FMath::Min(MagPos.Y, PanelBottom - 104.f);
	const float RX = MagPos.X - 16.f;          // right edge of the info column
	const float InfoW = 50.f;
	float Left = RX - InfoW;
	const float InfoC = RX - 24.f;             // middle of the column between the divider and the magazine

	// Info column: spare mags on top, grenade rows at the bottom
	{
		const float FragY = PanelBottom - 28.f;
		Left = FMath::Min(Left, Grenades(InfoC, PanelBottom - 12.f));

		const int32 SpareMags = FMath::DivideAndRoundUp(Reserve, Cap);
		const FString MagStr = FString::FromInt(SpareMags);
		const FString MagLabel = Cap <= 1 ? TEXT("SPARE") : (SpareMags == 1 ? TEXT("MAG") : TEXT("MAGS"));
		const FSlateFontInfo CountFont = Font(24);
		const FVector2f CS = Measure(MagStr, CountFont);
		const FVector2f LS = Measure(MagLabel, SmallFont);
		// Number and label as one block, centred in the space above the grenades
		const float CountY = PanelTop + (FragY - PanelTop - (CS.Y + LS.Y - 6.f)) * 0.5f;
		Text(LText, FVector2f(InfoC - CS.X * 0.5f, CountY), MagStr, CountFont, Reserve > 0 ? White : RedSoft);
		Text(LText, FVector2f(InfoC - LS.X * 0.5f, CountY + CS.Y - 6.f), MagLabel, SmallFont, Reserve > 0 ? Grey : RedSoft);
		if (bLow)
		{
			const float Pulse = 0.55f + 0.45f * FMath::Sin((float)Now * 7.f);
			const FString Hint = (Mag == 0 && Reserve == 0) ? TEXT("NO AMMO") : TEXT("RELOAD");
			const FSlateFontInfo HintFont = Font(11);
			const FVector2f HS = Measure(Hint, HintFont);
			Text(LText, FVector2f(S.X - M - HS.X, PanelTop - ThirdRise - HS.Y - (bShop ? 66.f : 14.f)), Hint, HintFont, Red * FLinearColor(1, 1, 1, Pulse));
		}
	}

	// Hairline divider between the weapon block and the info column
	const FSlateBrush* SolidB = FCoreStyle::Get().GetBrush("WhiteBrush");
	const float DividerX = Left - 14.f;
	Box(AllottedGeometry, LFill, FVector2f(DividerX, PanelTop + 4.f - ThirdRise), FVector2f(1.f, PanelBottom - PanelTop - 6.f + ThirdRise), FLinearColor(1.f, 1.f, 1.f, 0.10f), SolidB);

	// Weapon block (fixed width so the panel never resizes): gun on the back small + dim on top, current gun below
	// with its name. Sizes follow each gun's real length. On a swap the two icons glide between the slots.
	{
		const float BlockW = BlockWide;
		const float BlockR = DividerX - 14.f;
		const FSlateFontInfo NameFont = NameLetters(11);

		auto DrawIconAt = [&](const AWeapon* Of, FVector2f BR, FVector2f Size, const FLinearColor& C) { Paint(IconFor(Of), BR, Size, C); };

		// Fixed slot geometry
		const float NameH = Measure(TEXT("A"), NameFont).Y;
		const float NameY = PanelBottom - NameH + 3.f;
		const FVector2f ActiveBR(BlockR, NameY - 4.f);
		const float SepY = ActiveBR.Y - ActiveMaxH - 7.f;
		const FVector2f BackBR(BlockR, SepY - 7.f);
		Box(AllottedGeometry, LFill, FVector2f(BlockR - BlockW, SepY), FVector2f(BlockW, 1.f), FLinearColor(1.f, 1.f, 1.f, 0.08f), SolidB);

		Third(OwnBlade(), BackBR, 74.f, 1.f);
		AWeapon* Back = Combat->GetHudSecondaryWeapon();
		if (LastPrimary != nullptr && Weapon == LastSecondary && Back == LastPrimary && Weapon != LastPrimary)
		{
			SwapTime = Now;
			bSwapFromKnife = false;
		}
		if (bKnifeShown) { bKnifeShown = false; bSwapFromKnife = true; SwapTime = Now; }   // back from the knife: only this gun moves
		LastPrimary = Weapon;
		LastSecondary = Back;
		const float RawT = FMath::Clamp((float)(Now - SwapTime) / 0.28f, 0.f, 1.f);
		const float T = 1.f - FMath::Pow(1.f - RawT, 3.f);   // ease out
		const FLinearColor ActiveC = Amber;
		const FLinearColor BackC(1.f, 1.f, 1.f, 0.45f);

		// current gun: from the back slot (T=0) to the active slot (T=1)
		{
			const FVector2f BR = FMath::Lerp(BackBR, ActiveBR, T);
			const FVector2f Size = FMath::Lerp(FitSize(Weapon, false), FitSize(Weapon, true), T);
			DrawIconAt(Weapon, BR, Size, FMath::Lerp(BackC, ActiveC, T));
		}
		// gun on the back: from the active slot to the back slot
		if (Back)
		{
			const float To = bSwapFromKnife ? 1.f : T;
			const FVector2f BR = FMath::Lerp(ActiveBR, BackBR, To);
			const FVector2f Size = FMath::Lerp(FitSize(Back, true), FitSize(Back, false), To);
			DrawIconAt(Back, BR, Size, FMath::Lerp(ActiveC, BackC, To) * FLinearColor(1.f, 1.f, 1.f, bSwapFromKnife ? T : 1.f));
		}
		else
		{
			const FString EmptyStr = TEXT("EMPTY SLOT");
			const FVector2f ES = Measure(EmptyStr, SmallFont);
			Text(LText, FVector2f(BlockR - ES.X, BackBR.Y - ES.Y), EmptyStr, SmallFont, Grey * FLinearColor(1, 1, 1, 0.45f));
		}

		const FString Name = WeaponName(Weapon);
		const FVector2f NS = Measure(Name, NameFont);
		Text(LText, FVector2f(BlockR - NS.X, NameY), Name, NameFont, White * FLinearColor(1, 1, 1, 0.85f * (0.25f + 0.75f * T)));
		// The laser, across from the name: its key, and the lamp with a ray while it is on
		if (Weapon->bHasLaser || Weapon->bHasLight)
		{
			static const FSlateRoundedBoxBrush Round(FLinearColor::White, 6.f);
			const bool bOn = Combat->IsLaserOn();
			const float Fresh = 1.f - FMath::Clamp((float)(Now - Combat->LaserChanged) / 0.6f, 0.f, 1.f);
			const FLinearColor Lamp = bOn ? (Weapon->bHasLaser ? (Weapon->LaserTone / FMath::Max(Weapon->LaserTone.GetMax(), 0.01f)).CopyWithNewOpacity(0.95f) : FLinearColor(1.f, 0.93f, 0.7f, 0.95f)) : FLinearColor(1.f, 1.f, 1.f, 0.28f);
			const FSlateFontInfo KeyFont = Font(8);
			const FString Key = ShooterBindings::PromptFor(this, TEXT("Laser"));
			const FVector2f KS = Measure(Key, KeyFont);
			// Beside the rounds of the fire mode when the gun has both. A long name takes from the ray first, then from the key
			const float From = BlockR - BlockW + (Weapon->HasFireModes() ? 52.f : 0.f), Room = BlockR - NS.X - 9.f - From;
			const bool bKey = Room >= KS.X + 15.f;
			const int32 Ray = FMath::Clamp(FMath::FloorToInt((Room - (bKey ? KS.X + 15.f : 9.f)) / 7.f), 0, 4);
			const float X = From, Y = NameY + NameH * 0.5f + 1.f, D = 6.f + 3.f * Fresh;
			if (bKey) Text(LText, FVector2f(X, Y - KS.Y * 0.5f), Key, KeyFont, White * FLinearColor(1.f, 1.f, 1.f, 0.55f + 0.45f * Fresh));
			const float L = bKey ? X + KS.X + 9.f : X + 4.f;
			if (bOn) Box(AllottedGeometry, LText, FVector2f(L - 6.f, Y - 6.f), FVector2f(12.f, 12.f), Lamp * FLinearColor(1.f, 1.f, 1.f, 0.22f + 0.3f * Fresh), &Round);
			Box(AllottedGeometry, LText, FVector2f(L - D * 0.5f, Y - D * 0.5f), FVector2f(D, D), Lamp, &Round);
			if (bOn) for (int32 i = 0; i < Ray; ++i) Box(AllottedGeometry, LText, FVector2f(L + 6.f + i * 7.f, Y - 0.75f), FVector2f(7.f, 1.5f), Lamp * FLinearColor(1.f, 1.f, 1.f, 0.75f - 0.2f * i), SolidB);
		}
		// Fire mode, across from the name: as many rounds lit as one pull of the trigger fires
		if (Weapon->HasFireModes())
		{
			const EFireMode Mode = Weapon->FireMode;
			const float Fresh = 1.f - FMath::Clamp((float)(Now - Weapon->FireModeChanged) / 0.9f, 0.f, 1.f);
			const FLinearColor Lit = FMath::Lerp(White * FLinearColor(1, 1, 1, 0.85f), Amber, Fresh);
			// One cartridge, three, or a whole belt
			const int32 Rounds = Mode == EFireMode::Single ? 1 : Mode == EFireMode::Burst ? 3 : 6;
			static const FSlateRoundedBoxBrush Tip(FLinearColor::White, FVector4(2.5f, 2.5f, 0.f, 0.f));
			static const FSlateRoundedBoxBrush Case(FLinearColor::White, 1.f);
			const float W = 5.f, H = 15.f + 2.f * Fresh, Gap = Mode == EFireMode::Auto ? 2.5f : 4.f;
			float X = BlockR - BlockW;
			const float Foot = NameY + NameH + 2.f;
			for (int32 i = 0; i < Rounds; ++i, X += W + Gap)
			{
				Box(AllottedGeometry, LText, FVector2f(X + 0.5f, Foot - H), FVector2f(W - 1.f, H * 0.36f), Lit, &Tip);
				Box(AllottedGeometry, LText, FVector2f(X, Foot - H * 0.58f), FVector2f(W, H * 0.58f), Lit * FLinearColor(1.f, 1.f, 1.f, 0.82f), &Case);
			}
		}
		Left = FMath::Min(Left, BlockR - BlockW);
	}
	float Top = PanelTop - 4.f - ThirdRise;
	// Just chosen: say which
	if (const float Fresh = 1.f - FMath::Clamp((float)(Now - Combat->TacticalChanged - 0.9) / 0.5f, 0.f, 1.f); Fresh > 0.f && Now - Combat->TacticalChanged < 1.4 && !bShop)
	{
		const FString Word = Combat->HasFlash() ? TEXT("FLASHBANG") : TEXT("SMOKE");
		const FSlateFontInfo F = Font(13);
		const FVector2f WS = Measure(Word, F);
		Text(LText, FVector2f(S.X - M - WS.X, Top - 34.f), Word, F, (Combat->HasFlash() ? Amber : White) * FLinearColor(1, 1, 1, Fresh));
	}

	Backdrop(Left - 18.f, Top - 10.f);
	return LText + 1;
}

void UMatchHudWidget::PaintPickup(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, double Now) const
{
	using namespace MatchHud;
	APlayerController* PC = GetOwningPlayer();
	const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	UCombatComponent* Combat = Me ? Me->getCombatComponent() : nullptr;
	AWeapon* Near = Combat && !Combat->IsHoldingFlagForHud() ? Me->GetOverlappingWeapon() : nullptr;

	// Out of ten, as the gun shoots with what is on it, or will be once it is taken
	auto StatsOf = [](AWeapon* Gun)
	{
		const FGunStats Stats = FGunStats::Of(Gun, UPlayerGuns::ForMe(Gun));
		return FVector4f(Stats.Bar[FGunStats::Damage], Stats.Bar[FGunStats::Rate], Stats.Bar[FGunStats::Range], FMath::Clamp(FMath::Sqrt(Stats.Rounds / 32.f), 0.1f, 1.f)) * 10.f;
	};

	const float Dt = FMath::Clamp((float)(Now - PickTime), 0.f, 0.1f);
	PickTime = Now;
	if (Near && Near != PickGun.Get())
	{
		PickGun = Near;
		PickAlpha = 0.f;
		PickTakenTime = -10.0;
	}
	if (!Near && PickGun.IsValid() && PickTakenTime < 0.0 && PickAlpha > 0.f && PickGun->GetOwner() == Me && Me) PickTakenTime = Now;
	const float TakenAge = (float)(Now - PickTakenTime);
	const bool bTaken = PickTakenTime > 0.0 && TakenAge < 0.45f;
	PickAlpha = FMath::FInterpConstantTo(PickAlpha, Near || (bTaken && TakenAge < 0.28f) ? 1.f : 0.f, Dt, 6.f);
	AWeapon* Gun = PickGun.Get();
	if (Gun == nullptr || PickAlpha <= 0.f)
	{
		if (!Near) PickGun = nullptr;
		return;
	}
	if (Near)
	{
		AWeapon* Held = Combat->GetHudEquippedWeapon();
		PickHeldType = Held ? (uint8)Held->GetWeaponType() : 255;
		bPickReplaces = Held && Combat->GetHudSecondaryWeapon();
		PickHeldName = Held ? WeaponName(Held) : FString();
		if (Held) PickHeldStats = StatsOf(Held);
	}

	const FVector2f S = FVector2f(Geometry.GetLocalSize());
	const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
	const float Ease = 1.f - FMath::Square(1.f - PickAlpha);
	auto Fade = [&](FLinearColor C) { C.A *= Ease; return C; };
	auto Box = [&](int32 L, FVector2f Pos, FVector2f Size, const FLinearColor& C, const FSlateBrush* Brush)
	{
		FSlateDrawElement::MakeBox(Out, L, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Brush, ESlateDrawEffect::None, Fade(C));
	};
	auto Text = [&](FVector2f Pos, const FString& Str, const FSlateFontInfo& F, const FLinearColor& C)
	{
		FSlateDrawElement::MakeText(Out, Layer + 3, Geometry.ToPaintGeometry(Measure(Str, F), FSlateLayoutTransform(Pos)), Str, F, ESlateDrawEffect::None, Fade(C));
	};

	const EWeaponType Type = Gun->GetWeaponType();
	const bool bFlag = Type == EWeaponType::EWT_Flag;
	const FVector2f Card(bFlag ? 214.f : 446.f, bFlag ? 92.f : 112.f);
	const FVector2f P((S.X - Card.X) * 0.5f, S.Y * 0.72f + (1.f - Ease) * 16.f);

	// A line from the card to the gun itself, with a small bracket round it
	FVector2D Spot;
	if (Near && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Gun->GetWeaponMesh() && !bFlag ? Gun->GetWeaponMesh()->Bounds.Origin : Gun->GetActorLocation(), Spot, false))
	{
		const FVector2D Screen = UWidgetLayoutLibrary::GetViewportSize(PC) / FMath::Max(UWidgetLayoutLibrary::GetViewportScale(PC), 0.01f);
		const FVector2f At((float)(Spot.X - (Screen.X - S.X) * 0.5), (float)Spot.Y);
		const float R = 13.f + FMath::Sin((float)Now * 4.f) * 2.f;
		if (At.X > 40.f && At.X < S.X - 40.f && At.Y > 40.f && At.Y < P.Y - R - 14.f)
		{
			const FVector2f From(FMath::Clamp(At.X, P.X + 16.f, P.X + Card.X - 16.f), P.Y);
			const FVector2f Way = (At - From).GetSafeNormal();
			FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), TArray<FVector2f>{ From, FMath::Lerp(From, At - Way * (R + 4.f), Ease) }, ESlateDrawEffect::None, Fade(AmberDim), true, 1.5f);
			for (const FVector2f D : { FVector2f(-1.f, -1.f), FVector2f(1.f, -1.f), FVector2f(1.f, 1.f), FVector2f(-1.f, 1.f) })
			{
				const FVector2f K = At + D * R;
				FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), TArray<FVector2f>{ K - FVector2f(D.X * 6.f, 0.f), K, K - FVector2f(0.f, D.Y * 6.f) }, ESlateDrawEffect::None, Fade(Amber), true, 2.f);
			}
		}
	}

	static const FSlateRoundedBoxBrush CardBrush(FLinearColor::White, 5.f);
	Box(Layer, P, Card, FLinearColor(Glass.R, Glass.G, Glass.B, 0.74f), &CardBrush);
	Box(Layer + 1, P, FVector2f(3.f, Card.Y), Amber, Solid);

	// The key as a real key cap: dark skirt, amber top that dips now and then, like something to press
	const FString Key = ShooterBindings::PromptFor(this, TEXT("Equip"));
	const bool bReady = Me->GetCombatState() == ECombatState::ECS_Unoccupied || Me->GetCombatState() == ECombatState::ECS_Reloading || bTaken;
	const float Cycle = FMath::Fmod((float)Now, 1.5f);
	const float Press = bTaken ? 1.f : FMath::Clamp(1.f - FMath::Abs(Cycle - 0.12f) / 0.12f, 0.f, 1.f);
	const FSlateFontInfo KeyFont = Font(Key.Len() > 2 ? 11 : 19, false);
	const FVector2f KeySize(44.f, 42.f), KeyPos = P + FVector2f(17.f, (Card.Y - KeySize.Y) * 0.5f - 2.f);
	static const FSlateRoundedBoxBrush KeyBrush(FLinearColor::White, 7.f);
	const FLinearColor KeyColor = bReady ? Amber : Grey * FLinearColor(0.6f, 0.6f, 0.6f, 1.f);
	if (bReady && !bTaken && Cycle > 0.12f && Cycle < 0.8f)
	{
		// Each dip sends out a ring
		const float Wave = (Cycle - 0.12f) / 0.68f;
		const FSlateRoundedBoxBrush Ring(FLinearColor::Transparent, 7.f + Wave * 8.f, Fade(Amber * FLinearColor(1.f, 1.f, 1.f, 0.55f * (1.f - Wave))), 1.5f);
		const FVector2f Grow(Wave * 10.f);
		FSlateDrawElement::MakeBox(Out, Layer + 1, Geometry.ToPaintGeometry(KeySize + Grow * 2.f, FSlateLayoutTransform(KeyPos - Grow)), &Ring, ESlateDrawEffect::None, FLinearColor::White);
	}
	Box(Layer + 1, KeyPos + FVector2f(0.f, 5.f), KeySize, KeyColor * FLinearColor(0.35f, 0.33f, 0.3f, 1.f), &KeyBrush);
	const FVector2f TopPos = KeyPos + FVector2f(0.f, Press * 4.f);
	Box(Layer + 2, TopPos, KeySize, KeyColor, &KeyBrush);
	const FVector2f KS = Measure(Key, KeyFont);
	Text(TopPos + (KeySize - KS) * 0.5f, Key, KeyFont, FLinearColor(0.05f, 0.04f, 0.03f, 1.f));

	const FSlateFontInfo NameFont = NameLetters(14), SmallFont = Font(8, false);
	const float NameX = P.X + 78.f;
	// On a controller a tap of the same button reloads
	if (ShooterBindings::PromptIsHeld(this, TEXT("Equip"))) Text(FVector2f(KeyPos.X + (KeySize.X - Measure(TEXT("HOLD"), SmallFont).X) * 0.5f, P.Y + 6.f), TEXT("HOLD"), SmallFont, Grey);
	if (bFlag)
	{
		Text(FVector2f(NameX, P.Y + 24.f), TEXT("FLAG"), Font(17, false), White);
		Text(FVector2f(NameX, P.Y + 52.f), TEXT("PICK UP"), SmallFont, Amber);
	}
	else
	{
		// The gun as it will be in the hands: white, with everything that is put on it in amber. From a rack it is the player's own
		if (Near)
		{
			const FThings Things = UPlayerGuns::ForMe(Gun);
			UGunSetups* Setups = UGunSetups::Get(this);
			const FSlateBrush* Side = Setups ? Setups->Picture(GetWorld(), Gun->GetClass(), Things) : nullptr;
			if (Side) PickPicture = *Side;
		}
		if (PickPicture.GetResourceObject())
		{
			const FVector2f TexSize(PickPicture.ImageSize);
			const FVector2f Size = TexSize * FMath::Min(192.f / TexSize.X, 52.f / TexSize.Y);
			FSlateDrawElement::MakeBox(Out, Layer + 2, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2f(NameX - (1.f - Ease) * 24.f, P.Y + 10.f + (52.f - Size.Y) * 0.5f))), &PickPicture, ESlateDrawEffect::None, Fade(FLinearColor::White));
		}
		Text(FVector2f(NameX, P.Y + 66.f), WeaponName(Gun), NameFont, White);
		const bool bEmpty = Gun->GetAmmo() <= 0;
		const FString Deal = bTaken ? TEXT("TAKEN") : bPickReplaces ? TEXT("DROPS ") + PickHeldName : TEXT("GOES IN FREE SLOT");
		Text(FVector2f(NameX, P.Y + 89.f), bEmpty && !bTaken ? TEXT("EMPTY, ") + Deal : Deal, NameLetters(9), bTaken ? Amber : bEmpty ? RedSoft : Grey);

		// Ten rounds a row, like the magazine: amber is what you already have, green is more, red is less
		const FLinearColor Better(0.47f, 0.80f, 0.30f, 1.f);
		const FVector4f New = StatsOf(Gun);
		const TCHAR* Labels[4] = { TEXT("DAMAGE"), TEXT("FIRE RATE"), TEXT("RANGE"), TEXT("MAGAZINE") };
		const float StatX = P.X + 294.f, BarX = StatX + 62.f;
		Box(Layer + 1, FVector2f(StatX - 14.f, P.Y + 14.f), FVector2f(1.f, Card.Y - 28.f), FLinearColor(1.f, 1.f, 1.f, 0.10f), Solid);
		for (int32 Row = 0; Row < 4; ++Row)
		{
			const float Y = P.Y + 17.f + Row * 22.f;
			const float Mine = PickHeldType == 255 ? New[Row] : PickHeldStats[Row];
			const FVector2f LS = Measure(Labels[Row], SmallFont);
			Text(FVector2f(StatX, Y + (12.f - LS.Y) * 0.5f), Labels[Row], SmallFont, Grey);
			const float Grown = FMath::Clamp(Ease * 14.f - Row, 0.f, 10.f);
			const FGeometry Bar = Geometry.MakeChild(FVector2f(76.f, 12.f), FSlateLayoutTransform(FVector2f(BarX, Y)), FSlateRenderTransform(FShear2D(-0.2f, 0.f)), FVector2f(0.5f, 0.5f));
			for (int32 i = 0; i < 10; ++i)
			{
				// Each round can be part full, so close numbers still differ
				auto Part = [&](float From, float To, const FLinearColor& C)
				{
					From = FMath::Clamp(FMath::Min(From, Grown) - i, 0.f, 1.f);
					To = FMath::Clamp(FMath::Min(To, Grown) - i, 0.f, 1.f);
					if (To > From) FSlateDrawElement::MakeBox(Out, Layer + 2, Bar.ToPaintGeometry(FVector2f(5.4f * (To - From), 11.f), FSlateLayoutTransform(FVector2f(i * 7.6f + 5.4f * From, 0.f))), Solid, ESlateDrawEffect::None, Fade(C));
				};
				FSlateDrawElement::MakeBox(Out, Layer + 1, Bar.ToPaintGeometry(FVector2f(5.4f, 11.f), FSlateLayoutTransform(FVector2f(i * 7.6f, 0.f))), Solid, ESlateDrawEffect::None, Fade(Empty));
				Part(0.f, FMath::Min(New[Row], Mine), Amber);
				Part(Mine, New[Row], Better);
				Part(New[Row], Mine, Red * FLinearColor(1.f, 1.f, 1.f, 0.75f));
			}
		}
	}
	// Taken: an amber sweep across the card
	if (bTaken)
	{
		const float Sweep = FMath::Clamp(TakenAge / 0.28f, 0.f, 1.f);
		Box(Layer + 3, P, FVector2f(Card.X * Sweep, Card.Y), Amber * FLinearColor(1.f, 1.f, 1.f, 0.45f * (1.f - Sweep)), &CardBrush);
	}
}
