#include "AssistNote.h"
#include "HudPaint.h"
#include "Misc/App.h"

void UAssistNote::Add(const FString& Name)
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
	FNote New;
	New.Name = Name.ToUpper();
	New.Time = FApp::GetCurrentTime();
	Notes.Add(New);
	if (Notes.Num() > 2) Notes.RemoveAt(0);
}

int32 UAssistNote::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 L = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled) + 1;
	// The same letters and the same fine upright line as a kill (UMatchHudWidget::PaintKill), but small, without a colour and gone sooner
	constexpr float Stay = 1.25f, Leave = 0.4f;
	const double Clock = FApp::GetCurrentTime();
	if (Notes.Num() == 0 || Clock - Notes.Last().Time > Stay + Leave || !FSlateApplication::IsInitialized()) return L;
	using namespace HudColor;
	auto Letters = [](int32 Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle("BoldCondensed", Size);
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 1;
		F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.4f);
		return F;
	};
	const FSlateFontInfo NameFont = Letters(11, 120), Small = Letters(8, 340);
	FHudPaint P(AllottedGeometry, OutDrawElements, NameFont);
	auto Ease = [](float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; };
	auto Thin = [](FLinearColor In, float Share) { In.A *= Share; return In; };
	const FVector2f C = FVector2f(AllottedGeometry.GetLocalSize()) * 0.5f;
	const float Newest = float(Clock - Notes.Last().Time);

	// Slow movement would step from pixel to pixel
	OutDrawElements.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);
	for (int32 i = Notes.Num() - 1, Step = 0; i >= 0; --i, ++Step)
	{
		const float Old = float(Clock - Notes[i].Time);
		if (Old > Stay + Leave) break;
		const float In = Ease(Old / 0.3f), Off = FMath::SmoothStep(0.f, 1.f, (Old - Stay) / Leave);
		// The kills glide up, these step down
		const FVector2f At(C.X + 92.f, C.Y + 38.f + Step * 19.f * Ease(Newest / 0.32f));
		P.Alpha = In * (1.f - Off) * (Step == 0 ? 0.85f : 0.45f);

		const float Bar = 7.f * In;
		const FLinearColor Mid = Thin(White, 0.6f), End = Thin(White, 0.f);
		const FVector2f W(1.5f, 0.f), Top(0.f, -Bar);
		P.Quad(L + 1, { At + Top, At + Top + W, At, At + W }, { End, End, Mid, Mid });
		P.Quad(L + 1, { At, At + W, At - Top, At - Top + W }, { Mid, Mid, End, End });
		// A breath of shade, so it reads on sand and sky
		const FLinearColor Dark(0.f, 0.f, 0.f, 0.26f), None(0.f, 0.f, 0.f, 0.f);
		P.Quad(L, { At + FVector2f(2.f, -14.f), At + FVector2f(150.f, -14.f), At + FVector2f(2.f, 0.f), At + FVector2f(150.f, 0.f) }, { None, None, Dark, None });
		P.Quad(L, { At + FVector2f(2.f, 0.f), At + FVector2f(150.f, 0.f), At + FVector2f(2.f, 14.f), At + FVector2f(150.f, 14.f) }, { Dark, None, None, None });

		const FVector2f Word = At + FVector2f(12.f - 7.f * (1.f - In), 0.f);
		const float WordW = P.Text(L + 2, Word, TEXT("ASSIST"), Small, Muted, 0.f, 0.5f).X;
		P.Text(L + 2, Word + FVector2f(WordW + 8.f, 0.f), Notes[i].Name, NameFont, Thin(White, 0.85f), 0.f, 0.5f);
	}
	OutDrawElements.PopPixelSnappingMethod();
	return L + 2;
}
