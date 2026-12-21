// The machine gun's magazine on the HUD: a steel box with the count and its level, and the belt running out of it into the gun.

#include "MatchHudWidget.h"
#include "HudPaint.h"
#include "Shooter/Weapon.h"

namespace BeltHud
{
	constexpr float Pitch = 7.4f;   // from one cartridge to the next
	constexpr int32 OnShow = 10;

	/** The way of the belt: up out of the lid, round a quarter turn, off to the left, sagging a little. Along: how far from the lid */
	static FVector2f Way(float Along, float& Turn)
	{
		const FVector2f Mouth(70.f, 30.f);
		constexpr float Up = 6.f, Radius = 15.f, Bend = Radius * UE_HALF_PI;
		Turn = 0.f;
		if (Along < Up) return Mouth - FVector2f(0.f, Along);
		if (Along < Up + Bend)
		{
			const float A = (Along - Up) / Radius;
			Turn = -A;
			return Mouth + FVector2f(Radius * (FMath::Cos(A) - 1.f), -Up - Radius * FMath::Sin(A));
		}
		const float Off = Along - Up - Bend;
		Turn = -UE_HALF_PI - FMath::Atan(0.007f * Off);
		return Mouth + FVector2f(-Radius - Off, -Up - Radius + 0.0035f * Off * Off);
	}
}

void UMatchHudWidget::PaintBeltBox(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, FVector2f Pos, const AWeapon* Weapon, int32 Rounds, int32 Cap, bool bLow, float SinceShot) const
{
	const FHudPaint P(Geometry, Out, BaseFont, bHasFont);
	const int32 LFill = Layer + 1, LTop = Layer + 2;
	static const FSlateRoundedBoxBrush Body(FLinearColor::White, 4.5f), Lid(FLinearColor::White, 2.5f), Small(FLinearColor::White, 1.f), Tip(FLinearColor::White, 1.9f);

	// While it is being loaded the old box and its belt go, the new ones come in: same times as on the gun
	const float Load = Weapon ? Weapon->ReloadShown : -1.f;
	const float NoBox = Load < 0.f ? 0.f : FMath::SmoothStep(0.27f, 0.36f, Load) * (1.f - FMath::SmoothStep(0.50f, 0.595f, Load));
	const float NoBelt = Load < 0.f ? 0.f : FMath::SmoothStep(0.25f, 0.30f, Load) * (1.f - FMath::SmoothStep(0.69f, 0.77f, Load));
	const FVector2f At = Pos + FVector2f(0.f, 10.f * NoBox);
	const float Seen = 1.f - 0.75f * NoBox;
	auto Tone = [](float R, float G, float B, float A) { return FLinearColor::FromSRGBColor(FColor((uint8)R, (uint8)G, (uint8)B)) * FLinearColor(1.f, 1.f, 1.f, A); };

	// The box: light edge, dark steel, pressed grooves, a lid with its latch
	P.Box(Layer, At + FVector2f(7.f, 32.f), FVector2f(82.f, 69.f), FLinearColor(0.f, 0.f, 0.f, 0.35f * Seen), &Body);
	P.Box(Layer, At + FVector2f(8.f, 32.f), FVector2f(80.f, 67.5f), Tone(140, 138, 132, 0.8f * Seen), &Body);
	P.Box(Layer, At + FVector2f(8.9f, 32.f), FVector2f(78.2f, 66.6f), Tone(28, 29, 33, 0.98f * Seen), &Body);
	P.Fade(Layer, At + FVector2f(10.f, 37.f), FVector2f(76.f, 58.f), Tone(62, 65, 71, 0.55f * Seen), { 1.f, 0.5f, 0.f });
	for (const float X : { 13.2f, 81.2f }) P.Box(LFill, At + FVector2f(X, 42.f), FVector2f(1.6f, 50.f), FLinearColor(0.f, 0.f, 0.f, 0.5f * Seen), &Small);
	P.Box(LFill, At + FVector2f(4.5f, 28.f), FVector2f(87.f, 8.5f), Tone(165, 162, 155, 0.85f * Seen), &Lid);
	P.Box(LFill, At + FVector2f(5.4f, 28.9f), FVector2f(85.2f, 6.7f), Tone(40, 42, 47, Seen), &Lid);
	P.Box(LFill, At + FVector2f(10.f, 30.6f), FVector2f(9.f, 3.2f), Tone(96, 96, 94, Seen), &Small);
	P.Box(LFill, At + FVector2f(60.f, 26.8f), FVector2f(20.f, 5.f), Tone(10, 10, 12, Seen), &Small);

	// The belt. Every shot pulls it on by one, quickly; when the box is empty its end runs out towards the gun
	const float Behind = SinceShot < 0.08f ? FMath::Square(1.f - FMath::Max(SinceShot, 0.f) / 0.08f) : 0.f;
	for (int32 i = BeltHud::OnShow - 1; i >= FMath::Max(0, BeltHud::OnShow - Rounds); --i)
	{
		const float Along = 2.5f + BeltHud::Pitch * (i - Behind) - 26.f * NoBelt;
		const float Alpha = (1.f - NoBelt) * FMath::Clamp((Along + 5.f) / 5.f, 0.f, 1.f) * FMath::Clamp((BeltHud::OnShow + 0.6f - (i - Behind)) / 2.4f, 0.f, 1.f);
		if (Alpha <= 0.f) continue;
		float Turn;
		const FVector2f Mid = At + BeltHud::Way(FMath::Max(Along, -5.f), Turn);
		const float Sn = FMath::Sin(Turn), Cs = FMath::Cos(Turn);
		// A piece of the cartridge, which lies across the belt with its point outwards
		auto Piece = [&](FVector2f From, FVector2f Size, const FLinearColor& C, const FSlateBrush* Brush)
		{
			const FVector2f D = From + Size * 0.5f;
			P.Spun(LTop, Mid + FVector2f(D.X * Cs - D.Y * Sn, D.X * Sn + D.Y * Cs), Size, Turn, C, Brush);
		};
		Piece(FVector2f(-4.f, -4.1f), FVector2f(8.f, 8.2f), Tone(28, 28, 31, 0.9f * Alpha), &Small);                                              // link
		Piece(FVector2f(3.2f, -1.9f), FVector2f(7.6f, 3.8f), bLow ? Tone(158, 60, 48, Alpha) : Tone(200, 108, 58, Alpha), &Tip);                   // bullet
		Piece(FVector2f(-9.5f, -2.9f), FVector2f(13.2f, 5.8f), bLow ? Tone(218, 74, 58, Alpha) : Tone(236, 168, 66, Alpha), &Small);               // case
		Piece(FVector2f(-9.f, -2.1f), FVector2f(12.2f, 1.1f), Tone(255, 238, 185, 0.45f * Alpha), nullptr);                                        // shine
		Piece(FVector2f(-10.4f, -3.f), FVector2f(1.6f, 6.f), bLow ? Tone(120, 34, 28, Alpha) : Tone(140, 92, 30, Alpha), nullptr);                 // rim
		Piece(FVector2f(2.6f, -2.6f), FVector2f(0.9f, 5.2f), bLow ? Tone(120, 34, 28, Alpha) : Tone(140, 92, 30, Alpha), nullptr);                 // neck
	}

	// The count on the box, bumped by each shot, and its level in ten steps
	const FLinearColor Mark = bLow ? Tone(244, 70, 58, Seen) : Tone(255, 178, 62, Seen);
	const float Bump = SinceShot < 0.1f ? 1.f - SinceShot / 0.1f : 0.f;
	const FSlateFontInfo Big = P.Font(20, false);
	const FString Count = FString::FromInt(Rounds);
	P.Text(LFill, At + FVector2f(49.f, 62.5f - Bump), Count, Big, FLinearColor(0.f, 0.f, 0.f, 0.6f * Seen), 0.5f, 0.5f);
	P.Text(LTop, At + FVector2f(48.f, 61.5f - Bump), Count, Big, FMath::Lerp(Mark, FLinearColor(1.f, 1.f, 1.f, Seen), 0.5f * Bump), 0.5f, 0.5f);
	for (int32 i = 0; i < 10; ++i)
	{
		const FVector2f Step = At + FVector2f(18.4f + i * 6.f, 84.f);
		const float Full = FMath::Clamp(Rounds * 10.f / FMath::Max(Cap, 1) - i, 0.f, 1.f);
		P.Box(LFill, Step, FVector2f(5.f, 6.5f), FLinearColor(1.f, 1.f, 1.f, 0.09f * Seen), &Small);
		if (Full > 0.05f) P.Box(LTop, Step, FVector2f(5.f * Full, 6.5f), Mark);
	}
}
