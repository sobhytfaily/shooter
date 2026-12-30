#include "SightReticle.h"
#include "HudPaint.h"

namespace SightReticle
{
	/** Clean shapes in one draw: exact edges that end in a feather of less than a pixel, a brighter heart, and a breath of light round them */
	struct FInk
	{
		const FHudPaint& P;
		FVector2f Mid;
		float Unit, Sn, Cs, Feather;
		FLinearColor Tone;
		FSlateRenderTransform ToScreen;
		FVector2f UV;
		TArray<FSlateVertex> Points;
		TArray<SlateIndex> Corners;

		FColor Pack(const FLinearColor& C, float Alpha) const
		{
			auto Part = [](float V) { return (uint8)FMath::RoundToInt(FMath::Sqrt(FMath::Clamp(V, 0.f, 1.f)) * 255.f); };
			return FColor(Part(C.R), Part(C.G), Part(C.B), (uint8)FMath::RoundToInt(FMath::Clamp(Alpha * C.A * P.Alpha, 0.f, 1.f) * 255.f));
		}
		SlateIndex Add(const FVector2f& At, float Alpha, float Heart = 0.f)
		{
			const FVector2f D = At * Unit;
			const FLinearColor C = FMath::Lerp(Tone, FLinearColor(1.f, 1.f, 1.f, Tone.A), Heart);
			return (SlateIndex)Points.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(ToScreen, Mid + FVector2f(D.X * Cs - D.Y * Sn, D.X * Sn + D.Y * Cs), UV, Pack(C, Alpha)));
		}
		/** Rings round a point: how far, how dense */
		void Rings(const FVector2f& C, std::initializer_list<FVector2f> Steps, float From, float To, float Heart = 0.f)
		{
			const int32 Sides = FMath::Clamp(FMath::CeilToInt((To - From) * 120.f), 10, 120), First = Points.Num();
			int32 k = 0;
			for (const FVector2f& Each : Steps)
			{
				for (int32 i = 0; i <= Sides; ++i)
				{
					const float Turn = UE_TWO_PI * FMath::Lerp(From, To, float(i) / Sides);
					Add(C + FVector2f(FMath::Sin(Turn), -FMath::Cos(Turn)) * Each.X, Each.Y, k == 0 ? Heart : 0.f);
				}
				if (k++ == 0) continue;
				for (int32 i = 0; i < Sides; ++i)
				{
					const SlateIndex A = First + (k - 2) * (Sides + 1) + i, B = A + Sides + 1;
					Corners.Append({ A, B, (SlateIndex)(A + 1), (SlateIndex)(A + 1), B, (SlateIndex)(B + 1) });
				}
			}
		}
		void Dot(float X, float Y, float R, float Alpha = 1.f)
		{
			Rings(FVector2f(X, Y), { FVector2f(0.f, Alpha), FVector2f(FMath::Max(R - Feather * 0.5f, 0.05f), Alpha), FVector2f(R + Feather * 0.5f, 0.10f * Alpha), FVector2f(R * 2.f + 1.2f, 0.f) }, 0.f, 1.f, 0.45f);
		}
		/** From, To in turns, 0 up, clockwise */
		void Arc(float R, float Wide, float From = 0.f, float To = 1.f, float Alpha = 1.f)
		{
			const float H = Wide * 0.5f, F = Feather * 0.5f;
			Rings(FVector2f::ZeroVector, { FVector2f(R - H - F - 1.4f, 0.f), FVector2f(R - H - F, 0.05f * Alpha), FVector2f(R - H + F * 0.5f, Alpha), FVector2f(R + H - F * 0.5f, Alpha), FVector2f(R + H + F, 0.05f * Alpha), FVector2f(R + H + F + 1.4f, 0.f) }, From, To);
		}
		/** Any shape without dents, corners clockwise as seen on the screen */
		void Shape(std::initializer_list<FVector2f> Edge, float Alpha = 1.f)
		{
			const TArray<FVector2f> E(Edge);
			const int32 N = E.Num(), First = Points.Num();
			for (int32 i = 0; i < N; ++i)
			{
				const FVector2f In = (E[i] - E[(i + N - 1) % N]).GetSafeNormal(), Out = (E[(i + 1) % N] - E[i]).GetSafeNormal();
				const FVector2f A(In.Y, -In.X), B(Out.Y, -Out.X);   // outwards
				const FVector2f Way = (A + B) / FMath::Max(1.f + (A | B), 0.35f);
				Add(E[i], Alpha);
				Add(E[i] + Way.GetClampedToMaxSize(2.2f) * Feather, 0.f);
			}
			for (int32 i = 1; i + 1 < N; ++i) Corners.Append({ (SlateIndex)First, (SlateIndex)(First + i * 2), (SlateIndex)(First + i * 2 + 2) });
			for (int32 i = 0; i < N; ++i)
			{
				const SlateIndex A = First + i * 2, B = First + ((i + 1) % N) * 2;
				Corners.Append({ A, (SlateIndex)(A + 1), B, B, (SlateIndex)(A + 1), (SlateIndex)(B + 1) });
			}
		}
		/** A straight stroke that may get thinner on its way: from here to there, so wide at each end */
		void Needle(const FVector2f& A, const FVector2f& B, float WideA, float WideB, float Alpha = 1.f)
		{
			const FVector2f D = (B - A).GetSafeNormal(), Side(-D.Y, D.X);
			Shape({ A - Side * WideA * 0.5f, B - Side * WideB * 0.5f, B + Side * WideB * 0.5f, A + Side * WideA * 0.5f }, Alpha);
		}
		void Both(float X0, float X1, float Wide0, float Wide1, float Y = 0.f, float Alpha = 1.f)   // to the left and to the right
		{
			for (const float Way : { -1.f, 1.f }) Needle(FVector2f(X0 * Way, Y), FVector2f(X1 * Way, Y), Wide0, Wide1, Alpha);
		}
		void Down(float Y0, float Y1, float Wide0, float Wide1, float Alpha = 1.f) { Needle(FVector2f(0.f, Y0), FVector2f(0.f, Y1), Wide0, Wide1, Alpha); }
		void Tick(float Y, float Half, float Wide, float Alpha = 1.f) { Needle(FVector2f(-Half, Y), FVector2f(Half, Y), Wide, Wide, Alpha); }
		/** Solid arrowhead, its tip at Y: half as wide as Half, so high, its legs so thick measured downwards */
		void Head(float Y, float Half, float High, float Thick)
		{
			Shape({ FVector2f(0.f, Y), FVector2f(Half, Y + High), FVector2f(Half * 0.86f, Y + High + Thick * 0.45f), FVector2f(0.f, Y + Thick) });
			Shape({ FVector2f(0.f, Y), FVector2f(0.f, Y + Thick), FVector2f(-Half * 0.86f, Y + High + Thick * 0.45f), FVector2f(-Half, Y + High) });
		}
	};
	using FDraw = void(*)(FInk&);

	// One idea for each, thin lines, much room round the middle. The well known ones are drawn after real sights
	const TMap<FName, FDraw>& Designs()
	{
		static const TMap<FName, FDraw> All = {
			{ TEXT("Fine"), [](FInk& I) { I.Dot(0.f, 0.f, 1.7f); } },
			{ TEXT("Bold"), [](FInk& I) { I.Dot(0.f, 0.f, 3.4f); } },
			{ TEXT("Halo"), [](FInk& I) { I.Dot(0.f, 0.f, 1.5f); I.Arc(7.f, 0.9f, 0.f, 1.f, 0.8f); } },
			{ TEXT("Holo"), [](FInk& I)   // EOTech
				{
					I.Dot(0.f, 0.f, 1.35f);
					I.Arc(15.5f, 1.25f);
					I.Both(16.f, 19.5f, 1.5f, 1.5f); I.Down(16.f, 19.5f, 1.5f, 1.5f); I.Down(-19.5f, -16.f, 1.5f, 1.5f);
				} },
			{ TEXT("Delta"), [](FInk& I) { I.Shape({ FVector2f(0.f, 0.f), FVector2f(4.6f, 8.4f), FVector2f(-4.6f, 8.4f) }); } },
			{ TEXT("Chevron"), [](FInk& I) { I.Head(0.f, 7.2f, 7.4f, 3.2f); } },
			{ TEXT("Cross"), [](FInk& I)   // four needles
				{
					I.Dot(0.f, 0.f, 1.1f);
					I.Both(5.f, 14.f, 0.7f, 1.7f); I.Down(5.f, 14.f, 0.7f, 1.7f); I.Down(-14.f, -5.f, 1.7f, 0.7f);
				} },
			{ TEXT("Bars"), [](FInk& I) { I.Dot(0.f, 0.f, 1.6f); I.Both(7.f, 17.f, 0.8f, 2.f); } },
			{ TEXT("Post"), [](FInk& I) { I.Dot(0.f, 0.f, 1.4f); I.Down(5.f, 17.f, 0.8f, 3.f); } },
			{ TEXT("Drops"), [](FInk& I) { I.Dot(0.f, 0.f, 1.8f); I.Dot(0.f, 8.f, 1.2f, 0.9f); I.Dot(0.f, 14.5f, 0.85f, 0.8f); } },
			{ TEXT("Horseshoe"), [](FInk& I) { I.Dot(0.f, 0.f, 1.4f); I.Arc(12.5f, 1.4f, -0.34f, 0.34f); } },
			{ TEXT("Quarters"), [](FInk& I)   // SIG
				{
					I.Dot(0.f, 0.f, 1.4f);
					for (int32 i = 0; i < 4; ++i) I.Arc(14.f, 1.5f, i * 0.25f + 0.055f, i * 0.25f + 0.195f);
				} },
			{ TEXT("Orbit"), [](FInk& I) { I.Head(0.f, 4.6f, 4.8f, 2.5f); I.Arc(21.f, 0.9f, 0.f, 1.f, 0.6f); } },   // Vulcan
			{ TEXT("Diamond"), [](FInk& I)
				{
					I.Dot(0.f, 0.f, 1.2f);
					const FVector2f At[] = { FVector2f(0.f, -8.f), FVector2f(8.f, 0.f), FVector2f(0.f, 8.f), FVector2f(-8.f, 0.f) };
					for (int32 i = 0; i < 4; ++i) { const FVector2f& A = At[i], & B = At[(i + 1) % 4]; I.Needle(FMath::Lerp(A, B, 0.10f), FMath::Lerp(A, B, 0.90f), 1.1f, 1.1f); }
				} },
			{ TEXT("Wings"), [](FInk& I) { I.Dot(0.f, 0.f, 1.6f); I.Arc(12.f, 1.4f, 0.17f, 0.33f); I.Arc(12.f, 1.4f, 0.67f, 0.83f); } },
			{ TEXT("Arrow"), [](FInk& I) { I.Dot(0.f, 0.f, 1.4f); I.Head(5.5f, 5.4f, 5.f, 2.2f); } },   // Kobra
			{ TEXT("Corners"), [](FInk& I)
				{
					I.Dot(0.f, 0.f, 1.4f);
					for (const float X : { -1.f, 1.f }) for (const float Y : { -1.f, 1.f })
					{
						I.Needle(FVector2f(X * 5.5f, Y * 10.f), FVector2f(X * 10.5f, Y * 10.f), 1.1f, 1.1f);
						I.Needle(FVector2f(X * 10.f, Y * 9.5f), FVector2f(X * 10.f, Y * 5.5f), 1.1f, 1.1f);
					}
				} },

			// Long scopes: dark lines out to the rim, one unit is a 150th of the opening
			{ TEXT("LongDuplex"), [](FInk& I)   // hunting: thick posts that hand the eye to a thin cross
				{
					I.Both(0.f, 56.f, 0.55f, 0.55f); I.Down(0.f, 56.f, 0.55f, 0.55f); I.Down(-56.f, 0.f, 0.55f, 0.55f);
					I.Both(54.f, 146.f, 1.4f, 4.6f); I.Down(54.f, 146.f, 1.4f, 4.6f); I.Down(-146.f, -54.f, 4.6f, 1.4f);
				} },
			{ TEXT("LongGerman"), [](FInk& I)   // number 4: three posts, open above
				{
					I.Both(0.f, 34.f, 0.6f, 0.6f); I.Down(0.f, 34.f, 0.6f, 0.6f); I.Down(-146.f, 0.f, 0.6f, 0.6f);
					I.Both(34.f, 146.f, 5.f, 5.f); I.Down(34.f, 146.f, 5.f, 5.f);
				} },
			{ TEXT("LongTree"), [](FInk& I)   // a fir tree for far shots: every row lower is wider
				{
					I.Both(3.5f, 146.f, 0.5f, 0.5f); I.Down(3.5f, 146.f, 0.5f, 0.5f); I.Down(-146.f, -3.5f, 0.5f, 0.5f);
					for (int32 i = 1; i <= 7; ++i)
					{
						const float At = 15.f * i, Half = i % 2 ? 1.6f : 2.8f;
						for (const float Way : { -1.f, 1.f }) I.Needle(FVector2f(At * Way, -Half), FVector2f(At * Way, Half), 0.5f, 0.5f);
						I.Tick(At, i <= 5 ? 2.2f : Half, 0.5f);
						if (i > 5) continue;
						for (int32 k = 1; k <= i; ++k) for (const float Way : { -1.f, 1.f }) I.Dot(7.5f * k * Way, At, 0.55f, 0.9f);
					}
				} },
			{ TEXT("LongFloat"), [](FInk& I)   // tactical: open in the middle, short steps
				{
					I.Both(11.f, 146.f, 0.6f, 0.6f); I.Down(11.f, 146.f, 0.6f, 0.6f); I.Down(-146.f, -11.f, 0.6f, 0.6f);
					I.Both(88.f, 146.f, 2.6f, 2.6f); I.Down(88.f, 146.f, 2.6f, 2.6f);
					for (int32 i = 1; i <= 4; ++i)
					{
						const float At = 11.f + 18.f * (i - 1), Half = i == 1 ? 3.6f : 2.f;
						for (const float Way : { -1.f, 1.f }) I.Needle(FVector2f(At * Way, -Half), FVector2f(At * Way, Half), 0.6f, 0.6f);
						I.Tick(At, Half, 0.6f); I.Tick(-At, Half, 0.6f);
					}
				} },
			{ TEXT("LongRing"), [](FInk& I)   // for the short end of a variable scope: a ring to catch, a cross to place
				{
					I.Arc(17.f, 1.1f);
					I.Both(24.f, 146.f, 0.6f, 0.6f); I.Down(24.f, 146.f, 0.6f, 0.6f);
					I.Both(70.f, 146.f, 2.8f, 2.8f); I.Down(70.f, 146.f, 2.8f, 2.8f);
				} },
			{ TEXT("LongPSO"), [](FInk& I)   // the Dragunov's own: arrows to hold over with, steps to the sides, and the curve that tells how far away a man is
				{
					I.Head(0.f, 6.f, 5.2f, 1.7f);
					for (int32 i = 1; i <= 3; ++i) I.Head(17.f + 15.f * i, 4.2f, 3.8f, 1.2f);
					for (const float Way : { -1.f, 1.f }) for (int32 i = 1; i <= 10; ++i)
					{
						const float At = 6.f + 9.f * i;
						I.Needle(FVector2f(At * Way, 0.f), FVector2f(At * Way, i % 5 ? 4.f : 8.f), 0.7f, 0.7f);
					}
					I.Both(15.f, 96.f, 0.6f, 0.6f);
					constexpr float Base = 66.f;
					I.Needle(FVector2f(-88.f, Base), FVector2f(-26.f, Base), 0.6f, 0.6f);
					auto High = [](float X) { return FVector2f(X, Base - 150.f / (X + 95.f) * 1.15f - 3.f); };
					for (int32 i = 0; i < 12; ++i) I.Needle(High(-88.f + 62.f * i / 12.f), High(-88.f + 62.f * (i + 1) / 12.f), 0.7f, 0.7f);
					for (int32 i = 0; i < 5; ++i) { const float X = -85.f + 13.5f * i; I.Needle(High(X), High(X) - FVector2f(0.f, 3.f), 0.6f, 0.6f); }
				} },
			{ TEXT("LongDigital"), [](FInk& I)   // drawn by a screen: a broken cross in a frame
				{
					I.Both(6.f, 16.f, 0.9f, 0.9f); I.Down(6.f, 16.f, 0.9f, 0.9f); I.Down(-16.f, -6.f, 0.9f, 0.9f);
					I.Both(22.f, 40.f, 0.9f, 0.9f, 0.f, 0.6f); I.Down(22.f, 40.f, 0.9f, 0.9f, 0.6f);
					for (const float X : { -1.f, 1.f }) for (const float Y : { -1.f, 1.f })
					{
						I.Needle(FVector2f(X * 46.f, Y * 34.f), FVector2f(X * 58.f, Y * 34.f), 0.9f, 0.9f, 0.8f);
						I.Needle(FVector2f(X * 58.f, Y * 34.f), FVector2f(X * 58.f, Y * 24.f), 0.9f, 0.9f, 0.8f);
					}
				} },
			{ TEXT("LongDot"), [](FInk& I) { I.Dot(0.f, 0.f, 0.95f); } },

			{ TEXT("ScopeHorseshoe"), [](FInk& I)
				{
					I.Dot(0.f, 0.f, 1.5f);
					I.Arc(22.5f, 1.3f, -0.38f, 0.38f);
					I.Both(27.f, 33.f, 1.f, 1.f, 0.f, 0.85f);
					I.Tick(35.f, 7.5f, 1.f, 0.9f); I.Tick(47.f, 5.5f, 1.f, 0.9f); I.Tick(59.f, 3.5f, 1.f, 0.9f);
				} },
			{ TEXT("ScopeChevron"), [](FInk& I)   // ACOG
				{
					I.Head(0.f, 10.f, 10.5f, 4.f);
					I.Tick(27.f, 7.f, 1.f, 0.9f); I.Tick(39.f, 5.f, 1.f, 0.9f); I.Tick(51.f, 3.5f, 1.f, 0.9f);
				} },
			{ TEXT("ScopeMil"), [](FInk& I)
				{
					I.Dot(0.f, 0.f, 0.9f);
					I.Both(5.f, 44.f, 0.7f, 0.7f); I.Down(5.f, 60.f, 0.7f, 0.7f); I.Down(-26.f, -5.f, 0.7f, 0.7f);
					for (int32 i = 1; i <= 3; ++i)
					{
						const float At = 13.f * i, Half = i == 2 ? 3.2f : 1.9f;
						for (const float Way : { -1.f, 1.f }) I.Needle(FVector2f(At * Way, -Half), FVector2f(At * Way, Half), 0.7f, 0.7f);
						I.Tick(At, Half, 0.7f);
					}
				} },
			{ TEXT("ScopeRing"), [](FInk& I) { I.Dot(0.f, 0.f, 1.7f); I.Arc(24.f, 1.1f, 0.f, 1.f, 0.9f); } },
			{ TEXT("ScopeTee"), [](FInk& I)
				{
					I.Dot(0.f, 0.f, 1.2f);
					I.Both(9.f, 36.f, 0.8f, 3.f); I.Down(9.f, 62.f, 0.8f, 0.8f, 0.9f);
					I.Tick(27.f, 4.5f, 0.9f, 0.9f); I.Tick(42.f, 3.f, 0.9f, 0.9f);
				} },
		};
		return All;
	}
}

void FSightReticle::Paint(const FHudPaint& P, int32 Layer, const FVector2f& Mid, float Unit, FName Style, const FLinearColor& Tone, float Roll)
{
	const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(FHudPaint::Blank());
	const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy();
	if (Proxy == nullptr || Unit <= 0.f || P.Alpha <= 0.f) return;
	const float Pixel = 1.f / FMath::Max(P.G.Scale, 0.01f);
	SightReticle::FInk Ink{ P, Mid, Unit, FMath::Sin(Roll), FMath::Cos(Roll), Pixel / Unit, Tone, P.G.ToPaintGeometry().GetAccumulatedRenderTransform(), Proxy->StartUV + Proxy->SizeUV * 0.5f };
	if (const SightReticle::FDraw* Draw = SightReticle::Designs().Find(Style)) (*Draw)(Ink);
	else Ink.Dot(0.f, 0.f, 2.4f);
	FSlateDrawElement::MakeCustomVerts(P.Out, Layer, Handle, Ink.Points, Ink.Corners, nullptr, 0, 0);
}

void FSightReticle::PaintPosts(const FHudPaint& P, int32 Layer, const FVector2f& Mid, float R, float Thin, FName Style, float Roll, float Zoom)
{
	// Shares of the opening: where the lines to the sides begin, the one below, and from where they are heavy. 1: none
	struct FPosts { float Side, Down, Heavy; };
	static const TMap<FName, FPosts> All = {
		{ TEXT("ScopeHorseshoe"), { 0.30f, 0.30f, 0.60f } },
		{ TEXT("ScopeChevron"), { 1.f, 0.42f, 1.f } },
		{ TEXT("ScopeMil"), { 0.34f, 0.45f, 0.78f } },
		{ TEXT("ScopeRing"), { 0.56f, 1.f, 0.56f } },
		{ TEXT("ScopeTee"), { 1.f, 1.f, 1.f } },
	};
	const FPosts* Found = All.Find(Style.IsNone() ? FName(TEXT("ScopeHorseshoe")) : Style);
	if (Found == nullptr) return;
	const float Sn = FMath::Sin(Roll), Cs = FMath::Cos(Roll), Rim = 0.93f;
	const FLinearColor Ink(0.006f, 0.006f, 0.008f, 0.8f);
	for (const FVector2f& Way : { FVector2f(1.f, 0.f), FVector2f(-1.f, 0.f), FVector2f(0.f, 1.f) })
	{
		const float From = (Way.Y > 0.f ? Found->Down : Found->Side) * Zoom, Heavy = FMath::Clamp(Found->Heavy * Zoom, From, Rim);
		const FVector2f D(Way.X * Cs - Way.Y * Sn, Way.X * Sn + Way.Y * Cs);
		auto Bar = [&](float A, float B, float Wide)
		{
			if (B > A) P.Spun(Layer, Mid + D * ((A + B) * 0.5f * R), FVector2f((B - A) * R, Wide), FMath::Atan2(D.Y, D.X), Ink);
		};
		Bar(From, Heavy, Thin);
		Bar(Heavy, Rim, Thin * 3.f);
	}
}

void FSightReticle::PaintGlass(const FHudPaint& P, int32 Layer, const FVector2f& Mid, float R, EGlass Glass, FName Style, const FLinearColor& Tone)
{
	// Dusk behind what glows; pale sky behind a scope, whose lines are black
	const FLinearColor Sky = Glass == EGlass::Scope && Style != TEXT("LongDigital") ? FLinearColor(0.34f, 0.38f, 0.42f) : FLinearColor(0.040f, 0.050f, 0.064f), Rim(0.004f, 0.005f, 0.007f);
	struct FRing { float At, Dark, Dense; };
	const FRing Rings[] = { { 0.f, 0.f, 0.94f }, { 0.55f, 0.10f, 0.94f }, { 0.82f, 0.42f, 0.95f }, { 0.94f, 0.86f, 0.97f }, { 1.f, 1.f, 0.97f }, { 1.015f, 1.f, 0.f } };
	constexpr int32 Sides = 96, Count = UE_ARRAY_COUNT(Rings);
	TArray<FVector2f> At, Edge;
	TArray<FLinearColor> Tones;
	TArray<uint32> Corners;
	for (int32 k = 0; k < Count; ++k) for (int32 i = 0; i <= Sides; ++i)
	{
		const float Turn = UE_TWO_PI * i / Sides;
		At.Add(Mid + FVector2f(FMath::Cos(Turn), FMath::Sin(Turn)) * Rings[k].At * R);
		Tones.Add(FMath::Lerp(Sky, Rim, Rings[k].Dark).CopyWithNewOpacity(Rings[k].Dense));
		if (k == 0) Edge.Add(Mid + FVector2f(FMath::Cos(Turn), FMath::Sin(Turn)) * R);
		if (k + 1 < Count && i < Sides)
		{
			const uint32 A = k * (Sides + 1) + i, B = A + Sides + 1;
			Corners.Append({ A, B, A + 1, A + 1, B, B + 1 });
		}
	}
	P.Mesh(Layer, At, Tones, Corners);
	P.Line(Layer + 2, Edge, FLinearColor(1.f, 0.97f, 0.92f, 0.22f), R / 60.f);
	if (Glass == EGlass::Window) Paint(P, Layer + 1, Mid, R / 30.f, Style, Tone);
	else if (Glass == EGlass::Tube)
	{
		constexpr float Zoom = 2.2f;
		PaintPosts(P, Layer + 1, Mid, R, R / 90.f, Style, 0.f, Zoom);
		Paint(P, Layer + 1, Mid, R * Zoom / 150.f, Style.IsNone() ? FName(TEXT("ScopeHorseshoe")) : Style, Tone);
	}
	else
	{
		const bool bScreen = Style == TEXT("LongDigital");   // glows by itself, the others are etched into the glass
		Paint(P, Layer + 1, Mid, R / (bScreen ? 90.f : 150.f), Style, bScreen ? Tone : FLinearColor(0.004f, 0.004f, 0.005f, 0.94f));
		Paint(P, Layer + 2, Mid, R / 75.f, TEXT("LongDot"), Tone);
	}
}
