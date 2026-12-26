#include "HitDirection.h"
#include "HudPaint.h"

namespace HitDirection
{
	constexpr int32 Most = 4;
	constexpr float Fades = 0.55f;
	const FLinearColor Ember(0.95f, 0.035f, 0.03f, 1.f), Deep(0.34f, 0.f, 0.012f, 1.f), Hot(1.f, 0.78f, 0.40f, 1.f), Edge(1.f, 0.62f, 0.50f, 1.f), Shade(0.f, 0.f, 0.f, 1.f);

	FLinearColor With(FLinearColor C, float A) { C.A = A; return C; }
	float Out(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
	/** Past the goal and back: the blades spring open */
	float Spring(float T) { T = FMath::Clamp(T, 0.f, 1.f) - 1.f; return 1.f + 2.4f * T * T * T + 1.4f * T * T; }

	/** Everything of one mark in one piece: a few soft-edged bands round the middle */
	struct FShape
	{
		FVector2f Mid;
		TArray<FVector2f> At;
		TArray<FLinearColor> Tone;
		TArray<uint32> Corners;

		static FVector2f Way(float A) { return FVector2f(FMath::Sin(A), -FMath::Cos(A)); }   // 0 is up, clockwise
		int32 Point(const FVector2f& Where, const FLinearColor& C) { Tone.Add(C); return At.Add(Where); }
		void Tri(int32 A, int32 B, int32 C) { Corners.Append({ (uint32)A, (uint32)B, (uint32)C }); }

		/** A band from angle A to B. Edge(U, I) gives radius and colour of its Ith line, U runs 0..1 along it. Lead: a first step so short that its end is soft, not cut */
		template <int32 Lines, typename FEdge> void Band(float A, float B, int32 Steps, FEdge Edge, float Lead = 0.f)
		{
			int32 Before = 0;
			for (int32 i = 0; i <= Steps; ++i)
			{
				const float U = Lead > 0.f ? (i == 0 ? 0.f : FMath::Lerp(Lead, 1.f, (i - 1) / float(Steps - 1))) : i / float(Steps);
				const int32 First = At.Num();
				for (int32 k = 0; k < Lines; ++k)
				{
					float R = 0.f, Turn = 0.f;
					FLinearColor C;
					Edge(U, k, R, Turn, C);
					Point(Mid + Way(FMath::Lerp(A, B, U) + Turn) * R, C);
				}
				if (i > 0) for (int32 k = 0; k + 1 < Lines; ++k) { Tri(Before + k, First + k, Before + k + 1); Tri(First + k, First + k + 1, Before + k + 1); }
				Before = First;
			}
		}
		/** Pointed at both ends, along Way from In behind Heart to Off before it */
		void Needle(const FVector2f& Heart, const FVector2f& Way, float In, float Off, float Wide, const FLinearColor& C)
		{
			const FVector2f Side(-Way.Y * Wide * 0.5f, Way.X * Wide * 0.5f);
			const int32 M = Point(Heart, C), L = Point(Heart - Side, With(C, 0.f)), R = Point(Heart + Side, With(C, 0.f)), T = Point(Heart + Way * Off, With(C, 0.f)), B = Point(Heart - Way * In, With(C, 0.f));
			Tri(M, L, T); Tri(M, T, R); Tri(M, B, L); Tri(M, R, B);
		}
		/** A sliver: wide at From, nothing at To */
		void Sliver(const FVector2f& From, const FVector2f& To, float Wide, const FLinearColor& C, float Tail)
		{
			const FVector2f Along = (To - From).GetSafeNormal(), Side(-Along.Y * Wide * 0.5f, Along.X * Wide * 0.5f);
			const int32 M = Point(From, C), L = Point(From - Side, With(C, 0.f)), R = Point(From + Side, With(C, 0.f)), T = Point(To, With(C, C.A * Tail)), N = Point(From - Along * Wide, With(C, 0.f));
			Tri(M, L, T); Tri(M, T, R); Tri(M, N, L); Tri(M, R, N);
		}
	};
}

void FHitFrom::Add(TArray<FHitFrom>& Marks, const FVector& Me, const FVector& From, float Damage, bool bBlast, float Now)
{
	using namespace HitDirection;
	Marks.RemoveAll([Now](const FHitFrom& M) { return Now - M.Last > M.Lasts() || Now < M.Last; });
	const float Weight = FMath::Clamp((Damage - 8.f) / 52.f, 0.f, 1.f);
	const float Yaw = (From - Me).Rotation().Yaw;
	for (FHitFrom& M : Marks)
	{
		if (M.bBlast != bBlast || FMath::Abs(FMath::FindDeltaAngleDegrees((M.At - Me).Rotation().Yaw, Yaw)) > 16.f) continue;
		// The pellets of one shot are one hit; another shot from there lets it grow
		M.Weight = FMath::Min(1.f, FMath::Max(M.Weight, Weight) + (Now - M.Last < 0.03f ? 0.05f : 0.16f));
		M.At = From;
		M.Last = Now;
		++M.Seed;
		return;
	}
	if (Marks.Num() >= Most) Marks.RemoveAt(0);
	FHitFrom& New = Marks.AddDefaulted_GetRef();
	New.At = From;
	New.Weight = Weight;
	New.Born = New.Last = Now;
	New.bBlast = bBlast;
	New.Seed = FMath::Rand();
}

void FHitFrom::Paint(const FHudPaint& P, int32 Layer, FVector2f Middle, float Height, const TArray<FHitFrom>& Marks, const FVector& Me, float ViewYaw, float Now)
{
	using namespace HitDirection;
	const float F = Height / 1080.f;
	for (const FHitFrom& M : Marks)
	{
		const float Age = Now - M.Last, Open = Now - M.Born;
		if (Age < 0.f || Age > M.Lasts()) continue;
		const float Toward = FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(ViewYaw, (M.At - Me).Rotation().Yaw));
		const float Going = FMath::Clamp((M.Lasts() - Age) / Fades, 0.f, 1.f), Shown = Going * Going * (3.f - 2.f * Going);
		const float Heat = FMath::Exp(-Age / 0.17f);
		// A hit knocks the ring inward, and it swings back
		const float R = (232.f - 9.f * FMath::Exp(-Age * 11.f) * FMath::Cos(Age * 26.f) * FMath::Lerp(0.6f, 1.f, M.Weight)) * F;

		FShape Shape;
		Shape.Mid = Middle;
		FRandomStream Dice(M.Seed);
		if (M.bBlast)
		{
			const float Half = FMath::DegreesToRadians(FMath::Lerp(24.f, 40.f, M.Weight)) * Out(Open / 0.22f) * FMath::Lerp(0.8f, 1.f, Shown);
			const float Thick = FMath::Lerp(20.f, 34.f, M.Weight) * F;
			auto Swell = [](float U) { const float V = FMath::Cos((U - 0.5f) * UE_PI); return V * V; };
			const FLinearColor Core = FMath::Lerp(Ember, Hot, Heat * 0.8f);
			Shape.Band<3>(Toward - Half, Toward + Half, 40, [&](float U, int32 k, float& Rk, float& Turn, FLinearColor& C)
			{
				Rk = R + (k == 0 ? -10.f * F : k == 1 ? Thick * 0.3f : Thick * 1.7f) * (k == 0 ? 1.f : Swell(U));
				C = With(Shade, k == 1 ? 0.55f * Swell(U) * Shown : 0.f);
			});
			Shape.Band<4>(Toward - Half, Toward + Half, 40, [&](float U, int32 k, float& Rk, float& Turn, FLinearColor& C)
			{
				const float W = Swell(U);
				Rk = R + (k == 0 ? -3.f * F : k == 1 ? 0.f : k == 2 ? Thick * 0.42f * W : Thick * W);
				C = k == 0 ? With(Core, 0.f) : k == 1 ? With(FMath::Lerp(Edge, Hot, Heat), 0.95f * W * Shown) : k == 2 ? With(FMath::Lerp(Core, Deep, 0.3f), 0.72f * W * Shown) : With(Deep, 0.f);
			});
			// Two waves run off it
			for (int32 i = 0; i < 2; ++i)
			{
				const float T = (Age - 0.05f - i * 0.10f) / 0.5f;
				if (T <= 0.f || T >= 1.f) continue;
				const float Away = R + Thick + Out(T) * 46.f * F, Strong = (1.f - T) * (0.5f - 0.18f * i), Wide = Half * (0.72f + 0.25f * T);
				Shape.Band<3>(Toward - Wide, Toward + Wide, 32, [&](float U, int32 k, float& Rk, float& Turn, FLinearColor& C)
				{
					Rk = Away + (k - 1) * 2.2f * F;
					C = With(Hot, k == 1 ? Strong * Swell(U) * Shown : 0.f);
				});
			}
		}
		else
		{
			// The blades spring open as the tracer arrives
			const float Sprung = Spring((Open - 0.045f) / 0.20f);
			const float Thick = FMath::Lerp(15.f, 27.f, M.Weight) * F * FMath::Lerp(0.5f, 1.f, Shown) * (1.f + 0.25f * Heat);
			const float Slit = 4.2f * F / R * (1.f + 0.8f * Heat), Reach = Slit + FMath::DegreesToRadians(FMath::Lerp(18.f, 31.f, M.Weight)) * FMath::Max(Sprung, 0.02f) * FMath::Lerp(0.7f, 1.f, Shown);
			const FLinearColor Core = FMath::Lerp(Ember, Hot, Heat);
			// The ring itself: a hair of light that shows for a moment as it is cut, running away from the cut
			const float Hair = Reach + FMath::DegreesToRadians(34.f) * Out((Open - 0.03f) / 0.30f);
			const float Glint = (0.30f + 0.45f * Heat) * Shown * FMath::Clamp((Age - 0.02f) / 0.04f, 0.f, 1.f);
			for (const float Side : { -1.f, 1.f }) Shape.Band<5>(Toward + Side * Slit, Toward + Side * Hair, 30, [&](float U, int32 k, float& Rk, float& Turn, FLinearColor& C)
			{
				static const float Off[] = { -3.4f, -0.9f, 0.f, 0.9f, 3.4f };
				Rk = R + Off[k] * F;
				C = k == 2 ? With(HudColor::White, Glint * FMath::Square(1.f - U)) : With(k == 0 || k == 4 ? Shade : HudColor::White, k == 0 || k == 4 ? 0.f : Glint * 0.45f * FMath::Square(1.f - U));
			});
			for (const float Side : { -1.f, 1.f })
			{
				const float A = Toward + Side * Slit, B = Toward + Side * Reach;
				// Cut straight, so the needle stands in the middle of the slit; the points bend outward a little
				auto Tall = [&](float U) { return Thick * FMath::Pow(1.f - U, 1.12f); };
				// The same gap in pixels from foot to top, not a wedge
				auto Lean = [&](float U, float Up) { return Side * Slit * (R / (R + Up) - 1.f) * (1.f - U); };
				auto Foot = [&](float U) { return R + 5.f * F * U * U; };
				Shape.Band<3>(A, B, 18, [&](float U, int32 k, float& Rk, float& Turn, FLinearColor& C)
				{
					const float Up = k == 0 ? -9.f * F : k == 1 ? Tall(U) * 0.45f : Tall(U) + 14.f * F;
					Rk = Foot(U) + Up; Turn = Lean(U, Up);
					C = With(Shade, k == 1 ? 0.62f * (1.f - U * U) * Shown : 0.f);
				});
				// Warmth over it while it is hot
				if (Heat > 0.02f) Shape.Band<3>(A, B, 18, [&](float U, int32 k, float& Rk, float& Turn, FLinearColor& C)
				{
					const float Up = k == 0 ? -12.f * F : k == 1 ? Tall(U) * 0.4f : Tall(U) + 20.f * F;
					Rk = Foot(U) + Up; Turn = Lean(U, Up);
					C = With(Ember, k == 1 ? 0.32f * Heat * (1.f - U) * Shown : 0.f);
				});
				// The blade: sharp inside, going out like a flame
				Shape.Band<5>(A, B, 18, [&](float U, int32 k, float& Rk, float& Turn, FLinearColor& C)
				{
					const float H = Tall(U), Up = k == 0 ? -1.2f * F : k == 1 ? 0.f : k == 2 ? FMath::Min(2.6f * F, H * 0.5f) : k == 3 ? H * 0.72f : H + 1.f * F;
					Rk = Foot(U) + Up; Turn = Lean(U, Up);
					const FLinearColor Bright = FMath::Lerp(Edge, FLinearColor::White, 0.7f * Heat);
					const float Along = U > 0.f ? 1.f - FMath::Pow(U, 3.f) : 0.f;
					C = k == 0 ? With(Bright, 0.f) : k == 1 ? With(Bright, Along * Shown) : k == 2 ? With(Core, 0.95f * Along * Shown) : k == 3 ? With(FMath::Lerp(Core, Deep, 0.5f), 0.88f * Along * Shown) : With(Deep, 0.f);
				}, FMath::Min(1.5f * F / (R * FMath::Max(Reach - Slit, 0.01f)), 0.4f));
			}
			const FVector2f Way = FShape::Way(Toward);
			// The bullet: in from outside, and a thin needle stays in the slit
			const float Fly = Age / 0.075f;
			if (Fly < 2.2f)
			{
				const float Head = FMath::Lerp(190.f, -4.f, FMath::Min(Fly, 1.f)) * F, Gone = FMath::Clamp(2.2f - Fly, 0.f, 1.f);
				Shape.Sliver(Middle + Way * (R + Head), Middle + Way * (R + Head + 105.f * F * FMath::Min(1.f, Gone + 0.3f)), 5.f * F, With(FLinearColor(1.f, 0.93f, 0.78f), Gone), 0.f);
			}
			const FVector2f Heart = Middle + Way * (R + Thick * 0.45f);
			const FLinearColor Needle = With(FMath::Lerp(HudColor::White, Hot, Heat), 0.95f * Shown * FMath::Clamp((Age - 0.05f) / 0.05f, 0.f, 1.f));
			Shape.Needle(Heart, Way, Thick * 0.45f + 9.f * F, Thick * 0.55f + 15.f * F, 2.8f * F, Needle);
			// A few splinters of the ring
			const float Loose = (Age - 0.05f) / 0.42f;
			if (Loose > 0.f && Loose < 1.f)
			{
				const int32 Pieces = 4 + FMath::RoundToInt(3.f * M.Weight);
				for (int32 i = 0; i < Pieces; ++i)
				{
					const float Off = Dice.FRandRange(-0.75f, 0.75f) * Reach, Far = Dice.FRandRange(18.f, 52.f) * F, Long = Dice.FRandRange(5.f, 11.f) * F, Skew = Dice.FRandRange(-0.5f, 0.5f);
					const float Speed = Dice.FRandRange(0.8f, 1.25f);
					const FVector2f W = FShape::Way(Toward + Off), Tip = FShape::Way(Toward + Off + Skew);
					const FVector2f From = Middle + W * (R + Thick * 0.6f + Far * Out(Loose * Speed));
					Shape.Sliver(From, From + Tip * Long * (1.f - Loose * 0.5f), 2.8f * F, With(FMath::Lerp(Ember, Hot, Heat), 0.9f * FMath::Square(1.f - Loose) * Shown), 0.2f);
				}
			}
		}
		P.Mesh(Layer, Shape.At, Shape.Tone, Shape.Corners);
	}
}
