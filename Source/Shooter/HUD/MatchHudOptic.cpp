// What is seen through a tube sight (the machine gun's 2x): the tube itself is the real one on the gun, this is its glass.
// The glass, its rim and the shine move, grow and roll with the tube. The reticle rolls with it too, but stays on the point the shot goes to.

#include "MatchHudWidget.h"
#include "HudPaint.h"

void UMatchHudWidget::PaintOptic(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Base, FVector2f Glass, float R, float Roll, float Alpha, const FString& Label) const
{
	const FHudPaint P(Geometry, Out, BaseFont, bHasFont);
	const FVector2f S = FVector2f(Geometry.GetLocalSize()), C = S * 0.5f;   // C: where the shot goes
	const int32 LBack = Base + 1, LFill = Base + 2, LText = Base + 3, LRim = Base + 4;
	const float Sn = FMath::Sin(Roll), Cs = FMath::Cos(Roll);
	auto Rolled = [&](const FVector2f& D) { return FVector2f(D.X * Cs - D.Y * Sn, D.X * Sn + D.Y * Cs); };

	// Rings from the middle outwards: how far, colour, how dense. Clear glass that darkens and turns blue towards the rim, then the tube, then the world out of focus
	struct FRing { float At; FLinearColor Tone; };
	const FRing Rings[] = { { 0.f, FLinearColor(0.f, 0.f, 0.f, 0.f) }, { 0.62f * R, FLinearColor(0.f, 0.004f, 0.01f, 0.f) }, { 0.8f * R, FLinearColor(0.f, 0.006f, 0.014f, 0.10f) }, { 0.92f * R, FLinearColor(0.f, 0.005f, 0.012f, 0.42f) },
		{ 0.98f * R, FLinearColor(0.f, 0.f, 0.f, 1.f) }, { 1.10f * R, FLinearColor(0.f, 0.f, 0.f, 0.96f) }, { 1.16f * R, FLinearColor(0.f, 0.f, 0.f, 0.30f) }, { 1.5f * R, FLinearColor(0.f, 0.f, 0.f, 0.20f) }, { 1.9f * R, FLinearColor(0.f, 0.f, 0.f, 0.34f) }, { (float)S.Size() * 1.2f, FLinearColor(0.f, 0.f, 0.f, 0.64f) } };
	constexpr int32 Sides = 120, Count = UE_ARRAY_COUNT(Rings);
	const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(FHudPaint::Blank());
	if (const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy())
	{
		const FSlateRenderTransform ToScreen = Geometry.ToPaintGeometry().GetAccumulatedRenderTransform();
		TArray<FSlateVertex> Points;
		TArray<SlateIndex> Corners;
		for (int32 k = 0; k < Count; ++k) for (int32 i = 0; i <= Sides; ++i)
		{
			const float Turn = UE_TWO_PI * i / Sides;
			const FLinearColor& T = Rings[k].Tone;
			const FColor Tone((uint8)FMath::RoundToInt(FMath::Sqrt(T.R) * 255.f), (uint8)FMath::RoundToInt(FMath::Sqrt(T.G) * 255.f), (uint8)FMath::RoundToInt(FMath::Sqrt(T.B) * 255.f), (uint8)FMath::RoundToInt(T.A * Alpha * 255.f));
			Points.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(ToScreen, Glass + FVector2f(FMath::Cos(Turn), FMath::Sin(Turn)) * Rings[k].At, Proxy->StartUV + Proxy->SizeUV * 0.5f, Tone));
		}
		for (int32 k = 0; k + 1 < Count; ++k) for (int32 i = 0; i < Sides; ++i)
		{
			const SlateIndex A = k * (Sides + 1) + i, B = A + Sides + 1;
			Corners.Append({ A, B, (SlateIndex)(A + 1), (SlateIndex)(A + 1), B, (SlateIndex)(B + 1) });
		}
		FSlateDrawElement::MakeCustomVerts(Out, LRim, Handle, Points, Corners, nullptr, 0, 0);
	}

	// From, To in turns, 0 up, clockwise
	auto Arc = [&](int32 L, const FVector2f& Mid, float Radius, float From, float To, const FLinearColor& Tone, float Width)
	{
		TArray<FVector2f> Line;
		const int32 Steps = FMath::Max(6, FMath::CeilToInt((To - From) * 72.f));
		for (int32 i = 0; i <= Steps; ++i)
		{
			const float Turn = UE_TWO_PI * FMath::Lerp(From, To, float(i) / Steps);
			Line.Add(Mid + Rolled(FVector2f(FMath::Sin(Turn), -FMath::Cos(Turn)) * Radius));
		}
		P.Line(L, Line, Tone, Width);
	};
	// The coating catches the light: cold on one side, warm on the other, strongest in the middle of each streak
	// (streaks laid over each other, each one shorter, so they fade out without steps)
	for (int32 i = 0; i < 10; ++i)
	{
		const float Half = 0.085f * (1.f - i / 10.f);
		Arc(LRim + 1, Glass, 0.925f * R, 0.875f - Half, 0.875f + Half, FLinearColor(0.20f, 0.75f, 1.f, 0.022f * Alpha), 0.026f * R);
		Arc(LRim + 1, Glass, 0.94f * R, 0.39f - Half, 0.39f + Half, FLinearColor(1.f, 0.42f, 0.12f, 0.020f * Alpha), 0.020f * R);
	}

	const float Pixel = 1.f / FMath::Max(Geometry.Scale, 0.01f);
	auto Whole = [Pixel](float Length) { return FMath::Max(1.f, FMath::RoundToFloat(Length / Pixel)) * Pixel; };
	const float Thin = Whole(R / 210.f);
	// Bar: along D from From to To (shares of the opening), so wide across
	auto Bar = [&](int32 L, FVector2f D, float From, float To, float Wide, const FLinearColor& Tone, FVector2f Aside = FVector2f::ZeroVector)
	{
		const FVector2f A = D * From * R + Aside, B = D * To * R + Aside;
		P.Spun(L, C + Rolled((A + B) * 0.5f), FVector2f((B - A).Size(), Wide), Roll + FMath::Atan2(D.Y, D.X), Tone);
	};
	// Etched in the glass: fine lines in from the rim, heavier at their outer end
	const FLinearColor Ink(0.006f, 0.006f, 0.008f, 0.8f * Alpha);
	const FVector2f Right(1.f, 0.f), Down(0.f, 1.f);
	for (const FVector2f& D : { Right, -Right, Down })
	{
		Bar(LFill, D, 0.30f, 0.60f, Thin, Ink);
		Bar(LFill, D, 0.60f, 0.93f, Thin * 3.f, Ink);
	}
	// Lit: each stroke with a soft glow under it
	const FLinearColor Lit(1.f, 0.07f, 0.03f, Alpha), Glow(1.f, 0.05f, 0.02f, 0.20f * Alpha);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		// A horseshoe, open at the bottom, in two halves
		const float From = Side == 0 ? 0.02f : 0.60f, To = Side == 0 ? 0.40f : 0.98f;
		Arc(LFill, C, 0.150f * R, From, To, Glow, Thin * 7.f);
		Arc(LText, C, 0.150f * R, From, To, Lit, Thin * 2.2f);
	}
	const float Dot = Whole(R / 85.f);
	P.Box(LFill, C - FVector2f(Dot * 2.6f), FVector2f(Dot * 5.2f), Glow, FHudPaint::Disc());
	P.Box(LText, C - FVector2f(Dot), FVector2f(Dot * 2.f), Lit, FHudPaint::Disc());
	// Steps below for far targets, shorter each time, and two marks to the sides for leading
	for (int32 i = 0; i < 3; ++i)
	{
		const float At = 0.235f + 0.085f * i, Half = 0.055f - 0.014f * i;
		Bar(LFill, Right, -Half, Half, Thin * 4.f, Glow, Down * At * R);
		Bar(LText, Right, -Half, Half, Thin * 1.6f, Lit, Down * At * R);
	}
	for (const float Way : { -1.f, 1.f })
	{
		Bar(LText, Right * Way, 0.185f, 0.235f, Thin * 1.6f, Lit);
	}
	if (!Label.IsEmpty()) P.Text(LRim + 1, Glass + Rolled(FVector2f(0.60f, 0.60f) * R * 0.92f), Label, FHudPaint::Plain(FMath::Clamp(FMath::RoundToInt(R / 26.f), 8, 16)), FLinearColor(1.f, 0.16f, 0.08f, 0.75f * Alpha), 0.5f, 0.5f);
}
