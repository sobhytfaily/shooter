#include "LevelWidget.h"
#include "UnlockNote.h"
#include "Shooter/HUD/HudPaint.h"
#include "Shooter/HUD/MatchBoardWidget.h"

void ULevelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void ULevelWidget::SetInMenu(bool bNow, const FMyLevel& Level)
{
	if (bNow && !bMenu) MenuSince = FPlatformTime::Seconds();
	bMenu = bNow;
	if (bMenu) { New = Level; bFresh = false; }
}

void ULevelWidget::ShowEarned(const FMyLevel& From, const FMyLevel& To, int32 Earned, const FString& Why, const TArray<FGunNews>& Guns, int32 NewPacks, const TArray<FDayTask>& Finished)
{
	Tasks = Finished;
	Old = From;
	New = To;
	Gain = Earned;
	Packs = NewPacks;
	Reason = Why == TEXT("no match") ? TEXT("The players' results did not match") : Why == TEXT("unconfirmed") ? TEXT("Others left early: counted like a bot match")
		: Why == TEXT("too short") ? TEXT("The match was too short") : Why == TEXT("day is full") ? TEXT("Daily limit reached") : FString();
	Lines = Guns.FilterByPredicate([](const FGunNews& Each) { return Each.Level > Each.From || Each.Opened.Num() > 0; });
	Lines.Sort([](const FGunNews& A, const FGunNews& B) { return A.Xp > B.Xp; });
	if (Lines.Num() > 3) Lines.SetNum(3);
	Pictures.Reset();
	for (const FGunNews& Each : Lines) for (int32 k = 0; k < 2; ++k) Pictures.AddDefaulted_GetRef().SetResourceObject(Each.Opened.IsValidIndex(k) ? UUnlockNote::PictureOf(Each.Key, Each.Opened[k]) : nullptr);
	bFresh = !bMenu;
}

int32 ULevelWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const int32 L = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bEnabled) + 1;
	if (!FSlateApplication::IsInitialized()) return L;
	using namespace HudColor;
	const FVector2f S(Geometry.GetLocalSize());
	FHudPaint P(Geometry, Out, FHudPaint::Plain(12), true);
	const double Time = FPlatformTime::Seconds();
	auto Bar = [&](FVector2f At, float Width, float Part, float Glow)
	{
		P.Box(L, At, FVector2f(Width, 3.f), FLinearColor(1.f, 1.f, 1.f, 0.16f));
		P.Box(L + 1, At, FVector2f(Width * FMath::Clamp(Part, 0.f, 1.f), 3.f), FMath::Lerp(Amber, White, Glow));
	};
	auto PartOf = [](const FMyLevel& One) { return One.Need > 0 ? float(One.Into) / One.Need : 1.f; };

	if (bMenu)
	{
		P.Alpha = FMath::Clamp(float(Time - MenuSince - 0.6) / 0.6f, 0.f, 1.f);
		const float K = FMath::Min(S.X / 1920.f, S.Y / 1080.f), W = 190.f * K, X = S.X - 76.f * K - W, Y = 64.f * K;
		const FSlateFontInfo Big = FHudPaint::Plain(FMath::RoundToInt(15 * K)), Small = FHudPaint::Plain(FMath::RoundToInt(10 * K), false);
		P.Text(L + 1, FVector2f(X, Y), FString::Printf(TEXT("LEVEL %d"), New.Level), Big, White, 0.f, 1.f);
		P.Text(L + 1, FVector2f(X + W, Y - 1.f), New.Need > 0 ? FString::Printf(TEXT("%s / %s XP"), *FText::AsNumber(New.Into).ToString(), *FText::AsNumber(New.Need).ToString()) : FString(TEXT("TOP LEVEL")), Small, Muted, 1.f, 1.f);
		Bar(FVector2f(X, Y + 7.f * K), W, PartOf(New), 0.f);
		return L + 2;
	}

	if (bFresh && UMatchBoardWidget::IsMoment()) return L;   // the best player first
	if (bFresh) { bFresh = false; ShownAt = Time; }
	const float Age = float(Time - ShownAt);
	if (Age >= Seconds) return L;
	auto Ease = [Age](float Delay, float Length) { const float T = FMath::Clamp((Age - Delay) / Length, 0.f, 1.f); return 1.f - FMath::Cube(1.f - T); };
	P.Alpha = Ease(0.f, 0.35f) * FMath::Clamp((float(Seconds) - Age) / 0.5f, 0.f, 1.f);
	// The bar runs through every level gained
	const float Ran = Ease(0.3f, 1.3f) * (New.Level - Old.Level + PartOf(New) - PartOf(Old)) + PartOf(Old);
	const int32 Steps = FMath::Min(FMath::FloorToInt(Ran + 0.0001f), New.Level - Old.Level);
	const bool bUp = Steps > 0;
	const float W = 420.f, X = (S.X - W) * 0.5f, Y = S.Y - 54.f - (Lines.Num() + Tasks.Num() > 0 || Packs > 0 ? 8.f + (Lines.Num() + Tasks.Num() + (Packs > 0)) * 21.f : Reason.IsEmpty() ? 0.f : 18.f);
	P.Fade(L - 1, FVector2f(X - 160.f, Y - 52.f), FVector2f(W + 320.f, S.Y - Y + 52.f - 22.f), FLinearColor(0.f, 0.f, 0.f, 0.55f), { 0.f, 1.f, 1.f, 0.f });
	P.Text(L + 1, FVector2f(X, Y - 9.f), FString::Printf(TEXT("LEVEL %d"), Old.Level + Steps), FHudPaint::Plain(15), bUp ? Amber : White, 0.f, 1.f);
	P.Text(L + 1, FVector2f(X + W, Y - 8.f), Gain > 0 || Reason.IsEmpty() ? FString::Printf(TEXT("+%s XP"), *FText::AsNumber(FMath::RoundToInt(Gain * Ease(0.3f, 1.3f))).ToString()) : FString(TEXT("NO XP")), FHudPaint::Plain(15), Gain > 0 ? Amber : Muted, 1.f, 1.f);
	Bar(FVector2f(X, Y), W, Ran - Steps, 0.f);
	if (!Reason.IsEmpty()) P.Text(L + 1, FVector2f(X + W * 0.5f, Y + 10.f), Reason, FHudPaint::Plain(10, false), Muted, 0.5f, 0.f);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		const FGunNews& Each = Lines[i];
		const float In = Ease(1.1f + i * 0.18f, 0.4f), At = Y + 15.f + i * 21.f;
		const FLinearColor Lit(White.R, White.G, White.B, In), Soft(Muted.R, Muted.G, Muted.B, In);
		const FVector2f Name = P.Text(L + 1, FVector2f(X, At), Each.Level > Each.From ? FString::Printf(TEXT("%s  LEVEL %d"), *Each.Gun, Each.Level) : Each.Gun, FHudPaint::Plain(11), Lit);
		// What it opened, from the right: silhouette and name
		float Right = X + W;
		if (Each.Opened.Num() > 2) Right -= P.Text(L + 1, FVector2f(Right, At), FString::Printf(TEXT("+%d"), Each.Opened.Num() - 2), FHudPaint::Plain(11, false), Soft, 1.f, 0.f).X + 12.f;
		for (int32 k = FMath::Min(2, Each.Opened.Num()) - 1; k >= 0; --k)
		{
			Right -= P.Text(L + 1, FVector2f(Right, At), Each.Opened[k].Name, FHudPaint::Plain(11, false), Soft, 1.f, 0.f).X + 7.f;
			const FSlateBrush& Picture = Pictures[i * 2 + k];
			if (const UTexture2D* Icon = Cast<UTexture2D>(Picture.GetResourceObject()))
			{
				const float Fit = FMath::Min(34.f / Icon->GetSizeX(), 16.f / Icon->GetSizeY()) * FMath::Clamp(Icon->GetSizeX() / 200.f, 0.75f, 1.f);
				const FVector2f Size(Icon->GetSizeX() * Fit, Icon->GetSizeY() * Fit);
				P.Box(L + 1, FVector2f(Right - Size.X, At + 8.f - Size.Y * 0.5f), Size, Lit, &Picture);
				Right -= Size.X;
			}
			Right -= 16.f;
		}
	}
	for (int32 i = 0; i < Tasks.Num(); ++i)
	{
		const int32 Row = Lines.Num() + i;
		const float In = Ease(1.1f + Row * 0.18f, 0.4f), At = Y + 15.f + Row * 21.f;
		P.Text(L + 1, FVector2f(X, At), Tasks[i].Name, FHudPaint::Plain(11), FLinearColor(White.R, White.G, White.B, In));
		const FLinearColor Lit(Amber.R, Amber.G, Amber.B, In);
		float Right = X + W;
		if (Tasks[i].Xp > 0) Right -= P.Text(L + 1, FVector2f(Right, At), FString::Printf(TEXT("+%s XP"), *FText::AsNumber(Tasks[i].Xp).ToString()), FHudPaint::Plain(11, false), Lit, 1.f, 0.f).X + 14.f;
		Right -= P.Text(L + 1, FVector2f(Right, At), FString::Printf(TEXT("+%d"), Tasks[i].Coins), FHudPaint::Plain(11, false), Lit, 1.f, 0.f).X + 21.f;
		P.Box(L + 1, FVector2f(Right, At), FVector2f(17.f), FLinearColor(1.f, 1.f, 1.f, In), &GetGameInstance()->GetSubsystem<ULevelSubsystem>()->BrassSign());
	}
	if (Packs > 0)
	{
		const int32 Row = Lines.Num() + Tasks.Num();
		const float In = Ease(1.1f + Row * 0.18f, 0.4f), At = Y + 15.f + Row * 21.f;
		P.Text(L + 1, FVector2f(X, At), Packs > 1 ? FString::Printf(TEXT("%d NEW PACKS"), Packs) : FString(TEXT("NEW PACK")), FHudPaint::Plain(11), FLinearColor(Amber.R, Amber.G, Amber.B, In));
		P.Text(L + 1, FVector2f(X + W, At), Packs > 1 ? TEXT("Open them in the main menu") : TEXT("Open it in the main menu"), FHudPaint::Plain(11, false), FLinearColor(Muted.R, Muted.G, Muted.B, In), 1.f, 0.f);
	}
	return L + 2;
}
