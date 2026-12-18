#include "MatchHudWidget.h"

#include "ShooterUITheme.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"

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
		case EWeaponType::EWT_AssualtRifle:   return TEXT("ASSAULT RIFLE");
		case EWeaponType::EWT_RocketLuncher:  return TEXT("ROCKET LAUNCHER");
		case EWeaponType::EWT_Pistol:         return TEXT("PISTOL");
		case EWeaponType::EWT_SMG:            return TEXT("SMG");
		case EWeaponType::EWT_ShotGun:        return TEXT("SHOTGUN");
		case EWeaponType::EWT_SniperRifle:    return TEXT("SNIPER RIFLE");
		case EWeaponType::EWT_GranadeLuncher: return TEXT("GRENADE LAUNCHER");
		case EWeaponType::EWT_Flag:           return TEXT("FLAG");
		default:                              return TEXT("");
		}
	}
}

void UMatchHudWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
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

	// ---------------- kills / deaths (top right) ----------------
	if (const AShooterPlayerState* PS = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr)
	{
		const int32 Kills = FMath::RoundToInt(PS->GetScore());
		const int32 Deaths = PS->GetDeaths();
		if (LastKills >= 0 && Kills > LastKills) KillPopTime = Now;
		LastKills = Kills;

		const FVector2f Card(116.f, 50.f);
		const float Gap = 8.f;
		const FVector2f DeathPos(S.X - M - Card.X, M);
		const FVector2f KillPos(DeathPos.X - Gap - Card.X, M);
		const FSlateFontInfo LabelFont = Font(9, false);
		const FSlateFontInfo NumFont = Font(17);

		auto DrawCard = [&](FVector2f P, const FLinearColor& Edge, const TCHAR* Label, int32 Value, bool bKills)
		{
			Rect(P, Card, Glass);
			Box(AllottedGeometry, LFill, P, FVector2f(3.f, Card.Y), Edge, FCoreStyle::Get().GetBrush("WhiteBrush"));
			const FVector2f C = P + FVector2f(24.f, Card.Y * 0.5f);
			if (bKills)
			{
				// crosshair: ring, four ticks, centre dot
				TArray<FVector2f> Ring;
				for (int32 i = 0; i <= 24; ++i)
				{
					const float A = 2.f * PI * i / 24.f;
					Ring.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 8.5f);
				}
				FSlateDrawElement::MakeLines(OutDrawElements, LFill, AllottedGeometry.ToPaintGeometry(), Ring, ESlateDrawEffect::None, Amber, true, 2.f);
				for (const FVector2f D : { FVector2f(1, 0), FVector2f(-1, 0), FVector2f(0, 1), FVector2f(0, -1) })
				{
					FSlateDrawElement::MakeLines(OutDrawElements, LFill, AllottedGeometry.ToPaintGeometry(),
						TArray<FVector2f>{ C + D * 5.f, C + D * 12.f }, ESlateDrawEffect::None, Amber, true, 2.f);
				}
				Box(AllottedGeometry, LFill, C - FVector2f(1.5f, 1.5f), FVector2f(3.f, 3.f), Amber, &RoundBrush);
			}
			else
			{
				// skull: head, jaw, eye sockets
				Box(AllottedGeometry, LFill, C + FVector2f(-8.f, -10.f), FVector2f(16.f, 14.f), RedSoft, &PillBrush);
				Box(AllottedGeometry, LFill, C + FVector2f(-5.f, 3.f), FVector2f(10.f, 6.f), RedSoft, &RoundBrush);
				Box(AllottedGeometry, LText, C + FVector2f(-5.5f, -5.f), FVector2f(4.f, 4.f), Glass * FLinearColor(1, 1, 1, 1.6f), &RoundBrush);
				Box(AllottedGeometry, LText, C + FVector2f(1.5f, -5.f), FVector2f(4.f, 4.f), Glass * FLinearColor(1, 1, 1, 1.6f), &RoundBrush);
			}
			const FString ValueStr = FString::FromInt(Value);
			const FVector2f LS = Measure(Label, LabelFont);
			const FVector2f NS = Measure(ValueStr, NumFont);
			const float BlockTop = P.Y + (Card.Y - (LS.Y + NS.Y - 4.f)) * 0.5f;
			Text(LText, FVector2f(P.X + 46.f, BlockTop), Label, LabelFont, Grey);
			Text(LText, FVector2f(P.X + 46.f, BlockTop + LS.Y - 4.f), ValueStr, NumFont, White);
		};
		DrawCard(KillPos, Amber, TEXT("KILLS"), Kills, true);
		DrawCard(DeathPos, Red, TEXT("DEATHS"), Deaths, false);

		const float PopAge = (float)(Now - KillPopTime);
		if (PopAge < 1.4f)
		{
			const float Alpha = FMath::Clamp(PopAge < 0.15f ? PopAge / 0.15f : 1.f - (PopAge - 0.9f) / 0.5f, 0.f, 1.f);
			const FSlateFontInfo PopFont = Font(13);
			const FString Pop = TEXT("+1 ELIMINATION");
			const FVector2f PS2 = Measure(Pop, PopFont);
			Text(LText, FVector2f(S.X - M - PS2.X, M + Card.Y + 8.f - PopAge * 6.f), Pop, PopFont, Amber * FLinearColor(1, 1, 1, Alpha));
		}
	}

	// ---------------- weapon panel (bottom right) ----------------
	AShooterCharacter* Pawn = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	UCombatComponent* Combat = Pawn ? Pawn->getCombatComponent() : nullptr;
	AWeapon* Weapon = Combat ? Combat->GetHudEquippedWeapon() : nullptr;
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
	const FVector2f MagSize = bClip ? FVector2f(Cap * 9.f + (Cap - 1) * 3.f + 8.f, 62.f) : FVector2f(24.f, 100.f);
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

	// Text column, right-aligned left of the magazine
	const float RX = MagPos.X - 14.f;
	const FSlateFontInfo BigFont = Font(30);
	const FSlateFontInfo ResFont = Font(15);
	const FSlateFontInfo NameFont = Font(15);
	const FSlateFontInfo SmallFont = Font(9, false);

	// Grenade pips (bottom row)
	const float PipY = S.Y - M - 15.f;
	const int32 Frags = Combat->GetGernades(), MaxFrags = FMath::Max(Combat->GetMaxGernades(), Frags);
	const int32 Smokes = Combat->GetSmokeGernades(), MaxSmokes = FMath::Max(Combat->GetMaxSmokeGernades(), Smokes);
	float X = RX;
	for (int32 i = MaxSmokes - 1; i >= 0; --i)
	{
		X -= 10.f;
		const bool bHave = i < Smokes;
		Box(AllottedGeometry, LFill, FVector2f(X, PipY + 2.f), FVector2f(9.f, 16.f), bHave ? Smoke : Empty, &RoundBrush);
		if (bHave) Box(AllottedGeometry, LText, FVector2f(X, PipY + 8.f), FVector2f(9.f, 3.f), SmokeBand, FCoreStyle::Get().GetBrush("WhiteBrush"));
		X -= 4.f;
	}
	const FString SmokeLabel = TEXT("SMOKE");
	X -= Measure(SmokeLabel, SmallFont).X + 4.f;
	Text(LText, FVector2f(X, PipY + 3.f), SmokeLabel, SmallFont, Grey);
	X -= 16.f;
	for (int32 i = MaxFrags - 1; i >= 0; --i)
	{
		X -= 12.f;
		const bool bHave = i < Frags;
		Box(AllottedGeometry, LFill, FVector2f(X, PipY + 3.f), FVector2f(12.f, 15.f), bHave ? Frag : Empty, &PillBrush);
		if (bHave)
		{
			Box(AllottedGeometry, LText, FVector2f(X + 3.f, PipY), FVector2f(6.f, 4.f), FragDark, &RoundBrush);            // fuse cap
			Box(AllottedGeometry, LText, FVector2f(X + 8.f, PipY + 1.f), FVector2f(3.f, 8.f), FragDark, &RoundBrush);      // lever
		}
		X -= 4.f;
	}
	const FString FragLabel = TEXT("FRAG");
	X -= Measure(FragLabel, SmallFont).X + 4.f;
	Text(LText, FVector2f(X, PipY + 3.f), FragLabel, SmallFont, Grey);
	float Left = X;

	// Ammo numbers
	const FString ResStr = FString::Printf(TEXT(" / %d"), Reserve);
	const FString MagStr = FString::FromInt(Mag);
	const FVector2f ResSize = Measure(ResStr, ResFont);
	const FVector2f MagTextSize = Measure(MagStr, BigFont);
	const float AmmoBottom = PipY - 8.f;
	Text(LText, FVector2f(RX - ResSize.X, AmmoBottom - ResSize.Y - 1.f), ResStr, ResFont, Reserve > 0 ? Grey : RedSoft);
	const float MagX = RX - ResSize.X - MagTextSize.X;
	Text(LText, FVector2f(MagX, AmmoBottom - MagTextSize.Y + 5.f), MagStr, BigFont, bLow ? RedSoft : White);
	if (bLow)
	{
		const float Pulse = 0.55f + 0.45f * FMath::Sin((float)Now * 7.f);
		const FString Hint = (Mag == 0 && Reserve == 0) ? TEXT("NO AMMO") : TEXT("RELOAD");
		const FSlateFontInfo HintFont = Font(12);
		const FVector2f HS = Measure(Hint, HintFont);
		Text(LText, FVector2f(MagX - HS.X - 12.f, AmmoBottom - HS.Y - 8.f), Hint, HintFont, Red * FLinearColor(1, 1, 1, Pulse));
		Left = FMath::Min(Left, MagX - HS.X - 12.f);
	}
	Left = FMath::Min(Left, MagX);

	// Weapon name with an amber slot marker
	const FString Name = WeaponName(Weapon->GetWeaponType());
	const FVector2f NameSize = Measure(Name, NameFont);
	const float NameY = AmmoBottom - MagTextSize.Y - NameSize.Y + 4.f;
	Text(LText, FVector2f(RX - NameSize.X, NameY), Name, NameFont, White);
	{
		const FGeometry Tab = Slanted(FVector2f(RX - NameSize.X - 14.f, NameY + 3.f), FVector2f(5.f, NameSize.Y - 6.f));
		Box(Tab, LFill, FVector2f::ZeroVector, FVector2f(5.f, NameSize.Y - 6.f), Amber, FCoreStyle::Get().GetBrush("WhiteBrush"));
	}
	Left = FMath::Min(Left, RX - NameSize.X - 14.f);

	// Slot bars + the gun on the back
	float Top = NameY;
	{
		AWeapon* Back = Combat->GetHudSecondaryWeapon();
		const FString BackStr = Back ? FString::Printf(TEXT("NEXT  %s"), *WeaponName(Back->GetWeaponType())) : TEXT("NO SECOND WEAPON");
		const FVector2f BackSize = Measure(BackStr, SmallFont);
		const float BY = NameY - BackSize.Y - 2.f;
		Text(LText, FVector2f(RX - BackSize.X, BY), BackStr, SmallFont, Back ? Grey : Grey * FLinearColor(1, 1, 1, 0.5f));
		const float BarX = RX - BackSize.X - 40.f;
		for (int32 i = 0; i < 2; ++i)
		{
			const FGeometry Bar = Slanted(FVector2f(BarX + i * 14.f, BY + 3.f), FVector2f(10.f, BackSize.Y - 5.f));
			const FLinearColor C = i == 0 ? Amber : (Back ? AmberDim : Empty);
			Box(Bar, LFill, FVector2f::ZeroVector, FVector2f(10.f, BackSize.Y - 5.f), C, FCoreStyle::Get().GetBrush("WhiteBrush"));
		}
		Left = FMath::Min(Left, BarX);
		Top = BY;
	}

	// Backdrop behind the whole panel
	// Rounded, with a soft feathered edge: a solid core plus a few wider, fainter rounded layers around it
	{
		const FVector2f CorePos(Left - 18.f, Top - 10.f);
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
	}
	return LText + 1;
}
