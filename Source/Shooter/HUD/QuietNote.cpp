#include "QuietNote.h"
#include "HudPaint.h"

namespace QuietNote
{
	constexpr double Stay = 5.0;
	constexpr float Leave = 0.45f;
}

void UQuietNote::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UQuietNote::Say(const FString& InWord, const FString& InLine)
{
	Word = InWord;
	Line = InLine;
	Since = FPlatformTime::Seconds();
	Until = Since + QuietNote::Stay;
	Whole = 0.f;
	bAside = false;
}

void UQuietNote::CountDown(const FString& InWord, const FString& InLine, float ForSeconds, bool bInAside)
{
	Word = InWord;
	Line = InLine;
	Since = FPlatformTime::Seconds();
	Left = Until = Since + ForSeconds;
	Whole = ForSeconds;
	bAside = bInAside;
}

void UQuietNote::Clear()
{
	Until = FMath::Min(Until, FPlatformTime::Seconds());
}

int32 UQuietNote::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const int32 L = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bEnabled) + 1;
	const double Now = FPlatformTime::Seconds();
	const float Age = float(Now - Since), Off = FMath::SmoothStep(0.f, QuietNote::Leave, float(Now - Until));
	if (!FSlateApplication::IsInitialized() || Off >= 1.f) return L;
	using namespace HudColor;
	Out.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);
	FHudPaint P(Geometry, Out, FHudPaint::Plain(12), true);
	auto Ease = [](float T) { return 1.f - FMath::Pow(1.f - FMath::Clamp(T, 0.f, 1.f), 3.f); };
	auto Thin = [](FLinearColor C, float A) { C.A *= A; return C; };
	auto Letters = [](int32 Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(TEXT("BoldCondensed"), Size);
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 1;
		F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.35f);
		return F;
	};
	const FVector2f S(Geometry.GetLocalSize());
	const float X0 = bAside ? S.X * 0.6f : 0.f;
	const FVector2f At(X0 + 64.f - 30.f * (1.f - Ease(Age / 0.6f)) - 14.f * Off * Off, S.Y * 0.185f + 70.f);   // where the unlock note has its words
	P.Alpha = Ease(Age / 0.5f) * (1.f - Off);

	// A breath of shade without an edge, so it reads on sand and snow
	const FLinearColor Dark(0.f, 0.f, 0.f, bAside ? 0.f : 0.3f), None(0.f, 0.f, 0.f, 0.f);
	const float Rows[4] = { -34.f, 0.f, 36.f, 78.f }, Deep[4] = { 0.f, 1.f, 1.f, 0.f };
	for (int32 i = 0; i < 3; ++i)
		P.Quad(L, { FVector2f(X0, At.Y + Rows[i]), FVector2f(X0 + 360.f, At.Y + Rows[i]), FVector2f(X0, At.Y + Rows[i + 1]), FVector2f(X0 + 360.f, At.Y + Rows[i + 1]) }, { Thin(Dark, Deep[i]), None, Thin(Dark, Deep[i + 1]), None });

	// The hairline runs out with the time that is left
	const float Rest = Whole > 0.f ? FMath::Clamp(float(Left - Now) / Whole, 0.f, 1.f) : 1.f, Long = 200.f * Ease((Age - 0.1f) / 0.8f) * Rest;
	const FLinearColor Tone = Thin(Amber, 0.9f), Tip = Thin(Tone, Whole > 0.f ? 0.5f : 0.f);
	P.Quad(L + 1, { At, At + FVector2f(Long, 0.f), At + FVector2f(0.f, 1.3f), At + FVector2f(Long, 1.3f) }, { Tone, Tip, Tone, Tip });

	P.Text(L + 2, At + FVector2f(0.f, 7.f), Word, Letters(8, 340), Amber);
	const FSlateFontInfo Name = Letters(16, 140);
	const float Wide = P.Text(L + 2, At + FVector2f(0.f, 21.f), Line, Name, White).X;
	if (Whole > 0.f) P.Text(L + 2, At + FVector2f(Wide + 11.f, 21.f), FString::FromInt(FMath::Max(0, FMath::CeilToInt(Left - Now))), Name, Amber);
	Out.PopPixelSnappingMethod();
	return L + 3;
}
