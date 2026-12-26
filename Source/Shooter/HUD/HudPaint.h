// Small drawing kit shared by the code-drawn HUD pieces (minimap, score bar, kill feed, leaderboard): one palette, one set of shapes.

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Engine/Texture2D.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Shooter/Team.h"
#include "Styling/CoreStyle.h"

namespace HudColor
{
	const FLinearColor Amber(1.f, 0.62f, 0.15f, 1.f);
	const FLinearColor Red(0.92f, 0.12f, 0.10f, 1.f);
	const FLinearColor White(1.f, 0.97f, 0.92f, 1.f);
	const FLinearColor Muted(0.70f, 0.70f, 0.70f, 1.f);
	const FLinearColor Glass(0.04f, 0.04f, 0.055f, 0.62f);
	const FLinearColor Friend(0.20f, 0.60f, 1.f, 1.f);
	const FLinearColor TeamGreen(0.30f, 0.80f, 0.34f, 1.f);
	const FLinearColor TeamGrey(0.62f, 0.68f, 0.76f, 1.f);

	/** Of what comes out of packs: common, rare, epic, legendary */
	inline FLinearColor Rarity(int32 Which) { static const FLinearColor All[] = { { 0.62f, 0.68f, 0.74f }, { 0.12f, 0.46f, 1.f }, { 0.56f, 0.16f, 1.f }, { 1.f, 0.55f, 0.08f }, { 1.f, 0.06f, 0.12f } }; return All[FMath::Clamp(Which, 0, 4)]; }
	inline FLinearColor Team(ETeam T) { return T == ETeam::ET_GreenTeam ? TeamGreen : T == ETeam::ET_GreyTeam ? TeamGrey : Amber; }
}

struct FHudPaint
{
	const FGeometry& G;
	FSlateWindowElementList& Out;
	FSlateFontInfo BaseFont;
	bool bHasFont = true;
	float Alpha = 1.f;   // on everything drawn

	FHudPaint(const FGeometry& InG, FSlateWindowElementList& InOut, const FSlateFontInfo& InFont, bool bInHasFont = true)
		: G(InG), Out(InOut), BaseFont(InFont), bHasFont(bInHasFont) {}

	static const FSlateBrush* Solid() { return FCoreStyle::Get().GetBrush("WhiteBrush"); }
	static const FSlateBrush* Round() { static const FSlateRoundedBoxBrush B(FLinearColor::White, 3.f); return &B; }
	static const FSlateBrush* Disc() { static const FSlateRoundedBoxBrush B(FLinearColor::White); return &B; }   // without a radius: always a full circle

	FLinearColor A(FLinearColor C) const { C.A *= Alpha; return C; }

	FSlateFontInfo Font(int32 Size, bool bOutline = true) const
	{
		FSlateFontInfo F = bHasFont ? BaseFont : FCoreStyle::GetDefaultFontStyle("Bold", Size);
		F.Size = Size;
		F.OutlineSettings.OutlineSize = bOutline ? 2 : 0;
		F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.75f);
		return F;
	}
	/** Plain, easy to read letters for names and numbers in tables */
	static FSlateFontInfo Plain(int32 Size, bool bBold = true) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }

	FVector2f Measure(const FString& S, const FSlateFontInfo& F) const
	{
		return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, F));
	}
	void Box(int32 L, FVector2f Pos, FVector2f Size, const FLinearColor& C, const FSlateBrush* Brush = nullptr) const
	{
		FSlateDrawElement::MakeBox(Out, L, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Brush ? Brush : Solid(), bGlides ? ESlateDrawEffect::NoPixelSnapping : ESlateDrawEffect::None, A(C));
	}
	/** For what is on its way: it glides instead of going from one whole pixel to the next */
	bool bGlides = false;
	/** Sideways fade through evenly spaced strengths, e.g. { 0, 1, 0 } glows in the middle */
	void Fade(int32 L, FVector2f Pos, FVector2f Size, const FLinearColor& C, std::initializer_list<float> Strengths) const
	{
		TArray<FSlateGradientStop> Stops;
		int32 i = 0;
		for (const float S : Strengths) Stops.Emplace(FVector2D(Size.X * i++ / float(Strengths.size() - 1), 0.0), A(C * FLinearColor(1.f, 1.f, 1.f, S)));
		FSlateDrawElement::MakeGradient(Out, L, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Stops, Orient_Vertical);
	}
	void Spun(int32 L, FVector2f Mid, FVector2f Size, float Radians, const FLinearColor& C, const FSlateBrush* Brush = nullptr) const
	{
		FSlateDrawElement::MakeBox(Out, L, G.ToPaintGeometry(Size, FSlateLayoutTransform(Mid - Size * 0.5f), FSlateRenderTransform(FQuat2D(Radians)), FVector2f(0.5f, 0.5f)), Brush ? Brush : Solid(), ESlateDrawEffect::None, A(C));
	}
	/** How far the HUD's panels lean, like the lettering: sideways per unit of height */
	static constexpr float Slant = 0.142f;
	/** White with a texture behind it, which free shapes need */
	static const FSlateBrush& Blank()
	{
		static FSlateBrush B;
		if (B.GetResourceObject() == nullptr)
		{
			UTexture2D* White = UTexture2D::CreateTransient(4, 4, PF_B8G8R8A8);
			White->AddToRoot();
			FTexture2DMipMap& Mip = White->GetPlatformData()->Mips[0];
			FMemory::Memset(Mip.BulkData.Lock(LOCK_READ_WRITE), 0xFF, Mip.BulkData.GetBulkDataSize());
			Mip.BulkData.Unlock();
			White->UpdateResource();
			B.SetResourceObject(White);
		}
		return B;
	}
	/** Any four corners (top left, top right, bottom left, bottom right), each with its own colour; with a picture or plain */
	void Quad(int32 L, const FVector2f (&At)[4], const FLinearColor (&Colors)[4], const FSlateBrush* Picture = nullptr, const FVector2f* UV = nullptr) const
	{
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(Picture ? *Picture : Blank());
		const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy();
		if (Proxy == nullptr) return;
		const FSlateRenderTransform ToScreen = G.ToPaintGeometry().GetAccumulatedRenderTransform();
		TArray<FSlateVertex> Points;
		for (int32 i = 0; i < 4; ++i)
		{
			const FLinearColor C = A(Colors[i]).GetClamped();
			// As Slate packs its own colours
			const FColor Packed((uint8)FMath::RoundToInt(FMath::Sqrt(C.R) * 255.f), (uint8)FMath::RoundToInt(FMath::Sqrt(C.G) * 255.f), (uint8)FMath::RoundToInt(FMath::Sqrt(C.B) * 255.f), (uint8)FMath::RoundToInt(C.A * 255.f));
			Points.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(ToScreen, At[i], Proxy->StartUV + Proxy->SizeUV * (UV ? UV[i] : FVector2f(0.5f)), Packed));
		}
		FSlateDrawElement::MakeCustomVerts(Out, L, Handle, Points, { 0, 1, 2, 1, 3, 2 }, nullptr, 0, 0);
	}
	/** Any shape of triangles, a colour for each point */
	void Mesh(int32 L, const TArray<FVector2f>& At, const TArray<FLinearColor>& Tones, const TArray<uint32>& Corners) const
	{
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(Blank());
		const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy();
		if (Proxy == nullptr || Corners.Num() == 0 || At.Num() != Tones.Num()) return;
		const FSlateRenderTransform ToScreen = G.ToPaintGeometry().GetAccumulatedRenderTransform();
		const FVector2f UV = Proxy->StartUV + Proxy->SizeUV * 0.5f;
		TArray<FSlateVertex> Points;
		Points.Reserve(At.Num());
		for (int32 i = 0; i < At.Num(); ++i)
		{
			const FLinearColor C = A(Tones[i]).GetClamped();
			const FColor Packed((uint8)FMath::RoundToInt(FMath::Sqrt(C.R) * 255.f), (uint8)FMath::RoundToInt(FMath::Sqrt(C.G) * 255.f), (uint8)FMath::RoundToInt(FMath::Sqrt(C.B) * 255.f), (uint8)FMath::RoundToInt(C.A * 255.f));
			Points.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(ToScreen, At[i], UV, Packed));
		}
		TArray<SlateIndex> Order;
		Order.Reserve(Corners.Num());
		for (const uint32 C : Corners) Order.Add((SlateIndex)C);
		FSlateDrawElement::MakeCustomVerts(Out, L, Handle, Points, Order, nullptr, 0, 0);
	}
	/** A round piece of a picture: Middle and Reach are where in the picture, 0..1 */
	void Portrait(int32 L, FVector2f Mid, float Radius, const FSlateBrush& Picture, FVector2f Middle, float Reach, bool bMirror, float Bright = 1.f) const
	{
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(Picture);
		const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy();
		if (Proxy == nullptr) return;
		const FSlateRenderTransform ToScreen = G.ToPaintGeometry().GetAccumulatedRenderTransform();
		const uint8 Tone = (uint8)FMath::RoundToInt(FMath::Clamp(Bright, 0.f, 1.f) * 255.f);
		const FColor Tint(Tone, Tone, Tone, (uint8)FMath::RoundToInt(Alpha * 255.f));
		TArray<FSlateVertex> Points;
		TArray<SlateIndex> Corners;
		constexpr int32 Sides = 40;
		for (int32 i = 0; i <= Sides; ++i)
		{
			const FVector2f Way = i == Sides ? FVector2f::ZeroVector : FVector2f(FMath::Cos(UE_TWO_PI * i / Sides), FMath::Sin(UE_TWO_PI * i / Sides));
			const FVector2f UV = Middle + FVector2f(bMirror ? -Way.X : Way.X, Way.Y) * Reach;
			Points.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(ToScreen, Mid + Way * Radius, Proxy->StartUV + Proxy->SizeUV * UV, Tint));
			if (i < Sides) Corners.Append({ (SlateIndex)Sides, (SlateIndex)i, (SlateIndex)((i + 1) % Sides) });
		}
		FSlateDrawElement::MakeCustomVerts(Out, L, Handle, Points, Corners, nullptr, 0, 0);
	}
	/** Leaning panel round the box Pos, Size; left and right colour */
	void Panel(int32 L, FVector2f Pos, FVector2f Size, const FLinearColor& Left, const FLinearColor& Right, const FSlateBrush* Picture = nullptr, const FVector2f* UV = nullptr) const
	{
		const FVector2f O(Size.Y * Slant * 0.5f, 0.f), X(Size.X, 0.f), Y(0.f, Size.Y);
		Quad(L, { Pos + O, Pos + X + O, Pos + Y - O, Pos + X + Y - O }, { Left, Right, Left, Right }, Picture, UV);
	}
	void Panel(int32 L, FVector2f Pos, FVector2f Size, const FLinearColor& C) const { Panel(L, Pos, Size, C, C); }
	/** AlignX: 0 left, 0.5 centre, 1 right of Pos.X; AlignY the same */
	FVector2f Text(int32 L, FVector2f Pos, const FString& S, const FSlateFontInfo& F, const FLinearColor& C, float AlignX = 0.f, float AlignY = 0.f) const
	{
		const FVector2f Size = Measure(S, F);
		// The dark edge does not fade with the letters by itself
		FSlateFontInfo Faded = F;
		Faded.OutlineSettings.OutlineColor.A *= FMath::Clamp(C.A * Alpha, 0.f, 1.f);
		FSlateDrawElement::MakeText(Out, L, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos - Size * FVector2f(AlignX, AlignY))), S, Faded, ESlateDrawEffect::None, A(C));
		return Size;
	}
	void Line(int32 L, const TArray<FVector2f>& Points, const FLinearColor& C, float Width) const
	{
		FSlateDrawElement::MakeLines(Out, L, G.ToPaintGeometry(), Points, ESlateDrawEffect::None, A(C), true, Width);
	}
	void Ring(int32 L, FVector2f Mid, float Radius, const FLinearColor& C, float Width) const
	{
		TArray<FVector2f> Points;
		for (int32 i = 0; i <= 33; ++i) Points.Add(Mid + FVector2f(FMath::Cos(UE_TWO_PI * i / 32.f), FMath::Sin(UE_TWO_PI * i / 32.f)) * Radius);
		Line(L, Points, C, Width);
	}
	/** Solid triangle pointing up, from thin slices; Radians turns it */
	void Arrow(int32 L, FVector2f Mid, float Size, float Radians, const FLinearColor& C) const
	{
		const int32 Slices = FMath::Clamp(FMath::CeilToInt(Size * 2.5f), 8, 48);
		const float Sn = FMath::Sin(Radians), Cs = FMath::Cos(Radians);
		for (int32 i = 0; i < Slices; ++i)
		{
			const float T = (i + 0.5f) / Slices;
			const FVector2f At(0.f, (T - 0.62f) * Size * 1.25f);
			const FVector2f Turned(At.X * Cs - At.Y * Sn, At.X * Sn + At.Y * Cs);
			Spun(L, Mid + Turned, FVector2f(Size * T, Size * 1.25f / Slices + 0.25f), Radians, C);
		}
	}
	void Skull(int32 L, FVector2f TopLeft, float H, const FLinearColor& C) const
	{
		const FLinearColor Hole(0.03f, 0.03f, 0.045f, 0.95f);
		const float W = H * 0.9f, Eye = W * 0.27f;
		const FSlateRoundedBoxBrush Cranium(FLinearColor::White, W * 0.45f);
		Box(L, TopLeft, FVector2f(W, H * 0.72f), C, &Cranium);
		Box(L, TopLeft + FVector2f(W * 0.22f, H * 0.58f), FVector2f(W * 0.56f, H * 0.42f), C, Round());
		Box(L + 1, TopLeft + FVector2f(W * 0.17f, H * 0.30f), FVector2f(Eye), Hole, Round());
		Box(L + 1, TopLeft + FVector2f(W * 0.83f - Eye, H * 0.30f), FVector2f(Eye), Hole, Round());
		Box(L + 1, TopLeft + FVector2f(W * 0.5f - 1.f, H * 0.56f), FVector2f(2.f, H * 0.12f), Hole, Round());
		for (int32 T = 1; T < 3; ++T) Box(L + 1, TopLeft + FVector2f(W * 0.22f + W * 0.56f * T / 3.f - 0.5f, H * 0.80f), FVector2f(1.f, H * 0.20f), Hole);
	}
	/** Frag grenade */
	void Grenade(int32 L, FVector2f TopLeft, float H, const FLinearColor& C) const
	{
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 6.f);
		const float W = H * 0.68f;
		Box(L, TopLeft + FVector2f(0.f, H * 0.26f), FVector2f(W, H * 0.74f), C, &Pill);
		Box(L, TopLeft + FVector2f(W * 0.28f, 0.f), FVector2f(W * 0.44f, H * 0.24f), C, Round());
		Box(L, TopLeft + FVector2f(W * 0.7f, H * 0.05f), FVector2f(W * 0.22f, H * 0.5f), C, Round());
	}
};
