// What is seen through a tube sight (the machine gun's 2x): the tube itself is the real one on the gun, this is its glass.
// The glass, its rim and the shine move, grow and roll with the tube. The reticle rolls with it too, but stays on the point the shot goes to.

#include "MatchHudWidget.h"
#include "HudPaint.h"
#include "SightReticle.h"

void UMatchHudWidget::PaintOptic(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Base, FVector2f Glass, float R, float Roll, float Alpha, const FString& Label, FName Style, const FLinearColor& Tone) const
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
	// Etched in the glass: fine lines in from the rim
	FHudPaint Light(Geometry, Out, BaseFont, bHasFont);
	Light.Alpha = Alpha;
	FSightReticle::PaintPosts(Light, LFill, C, R, Thin, Style, Roll);
	const FLinearColor Lit(Tone.R, Tone.G, Tone.B, Alpha);
	// The design of this glass. Behind a magnifier: that of the sight in front of it, bigger
	FSightReticle::Paint(Light, LText, C, R / 150.f, Style.IsNone() ? FName(TEXT("ScopeHorseshoe")) : Style, Tone, Roll);
	if (!Label.IsEmpty()) P.Text(LRim + 1, Glass + Rolled(FVector2f(0.60f, 0.60f) * R * 0.92f), Label, FHudPaint::Plain(FMath::Clamp(FMath::RoundToInt(R / 26.f), 8, 16)), Lit * FLinearColor(1.f, 1.f, 1.f, 0.75f), 0.5f, 0.5f);
}
