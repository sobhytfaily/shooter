#include "MvpPaint.h"
#include "BuyMenu.h"
#include "HudPaint.h"
#include "Shooter/Search/SearchMvp.h"

namespace MvpPaint
{
	float Ease(float T) { return 1.f - FMath::Cube(1.f - FMath::Clamp(T, 0.f, 1.f)); }
	FLinearColor Thin(FLinearColor C, float A) { C.A *= A; return C; }

	void Star(const FHudPaint& P, int32 L, const FVector2f& Mid, float R, const FLinearColor& C)
	{
		TArray<FVector2f> At;
		TArray<uint32> Corners;
		for (uint32 i = 0; i < 10; ++i)
		{
			const float Way = UE_PI * (0.2f * i - 0.5f);
			At.Add(Mid + FVector2f(FMath::Cos(Way), FMath::Sin(Way)) * (i % 2 ? R * 0.45f : R));
			Corners.Append({ 10u, i, (i + 1) % 10 });
		}
		TArray<FVector2f> Edge = At;
		Edge.Add(At[0]);
		At.Add(Mid);
		TArray<FLinearColor> Tones;
		Tones.Init(C, At.Num());
		P.Mesh(L, At, Tones, Corners);
		P.Line(L, Edge, C, 1.f);   // smooths the steps of the triangles
	}

	/** A ring that draws itself from the top round to there */
	void Arc(const FHudPaint& P, int32 L, const FVector2f& Mid, float R, float Part, const FLinearColor& C, float Width)
	{
		if (Part <= 0.f) return;
		TArray<FVector2f> Points;
		constexpr int32 Sides = 72;
		for (int32 i = 0; i <= Sides + (Part >= 1.f); ++i)   // over its own start, or a notch stays
		{
			const float Way = UE_TWO_PI * Part * i / Sides - UE_HALF_PI;
			Points.Add(Mid + FVector2f(FMath::Cos(Way), FMath::Sin(Way)) * R);
		}
		P.Line(L, Points, C, Width);
	}

	/** Cut to what fits */
	FString Fitting(const FHudPaint& P, FString Name, const FSlateFontInfo& Font, float Room)
	{
		if (P.Measure(Name, Font).X <= Room) return Name;
		while (Name.Len() > 1 && P.Measure(Name + TEXT(".."), Font).X > Room) Name.LeftChopInline(1);
		return Name + TEXT("..");
	}

	struct FDeed { int32 Count = 0; const TCHAR* Word = nullptr; };   // without a number: only the word

	TArray<FDeed> DeedsOf(const FSearchMvp& Mvp, bool bMatch)
	{
		TArray<FDeed> All;
		auto Add = [&All](int32 Count, const TCHAR* One, const TCHAR* More) { if (Count > 0) All.Add({ Count, Count == 1 ? One : More }); };
		if (!bMatch && Mvp.Defuses) All.Add({ 0, TEXT("BOMB DEFUSED") });
		else if (!bMatch && Mvp.Plants) All.Add({ 0, TEXT("BOMB PLANTED") });
		Add(Mvp.Kills, TEXT("KILL"), TEXT("KILLS"));
		if (Mvp.Kills == 0) Add(Mvp.Assists, TEXT("ASSIST"), TEXT("ASSISTS"));
		Add(Mvp.Damage, TEXT("DAMAGE"), TEXT("DAMAGE"));
		if (!bMatch) return All;
		Add(Mvp.Plants, TEXT("PLANT"), TEXT("PLANTS"));
		Add(Mvp.Defuses, TEXT("DEFUSE"), TEXT("DEFUSES"));
		return All;
	}
}

void MvpPaint::Card(FHudPaint& P, int32 L, const FVector2f& Mid, const FSearchMvp& Mvp, const FTeamFace& Face, bool bMe, bool bMatch, float K, float Age, float Shown)
{
	if (!Mvp.IsSet() || Age <= 0.f || Shown <= 0.f) return;
	using namespace HudColor;
	auto Px = [K](float Size) { return FMath::RoundToInt(Size * K); };
	auto In = [Age](float Delay, float Length) { return Ease((Age - Delay) / Length); };
	P.Out.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);

	const FSlateFontInfo Title = ShopSign::Letters(Px(21.f), 260), Big = P.Font(Px(48.f)), Number = ShopSign::Letters(Px(23.f), 20), Word = ShopSign::Letters(Px(14.f), 120);   // the V of the game's letters reads like a U
	const FString Tag = bMe ? TEXT("YOU ARE THE MVP") : bMatch ? TEXT("MATCH MVP") : TEXT("ROUND MVP");
	const FString Name = Fitting(P, Mvp.Name.ToUpper(), Big, 640.f * K);
	const TArray<FDeed> Deeds = DeedsOf(Mvp, bMatch);
	const float R = 66.f * K, Gap = 34.f * K, Between = 28.f * K, Near = 8.f * K, StarR = 10.5f * K;
	const int32 Stars = bMatch ? Mvp.Stars : 0;
	float Row = 0.f;
	for (const FDeed& Each : Deeds) Row += (Each.Count ? P.Measure(FText::AsNumber(Each.Count).ToString(), Number).X + Near : 0.f) + P.Measure(Each.Word, Word).X + Between;
	Row += Stars ? StarR * 2.f + Near + P.Measure(FString::FromInt(Stars), Number).X : -Between;
	const float Text = FMath::Max3(P.Measure(Tag, Title).X, P.Measure(Name, Big).X, Row), Wide = R * 2.f + Gap + Text;
	const FVector2f Head(Mid.X - Wide * 0.5f + R, Mid.Y);
	const float X = Head.X + R + Gap;

	// ---- the ground it stands on, opening from the middle ----
	const float Ground = (Wide + 380.f * K) * (0.55f + 0.45f * In(0.f, 0.5f)), High = R * 2.f + 28.f * K;
	const FVector2f From(Mid.X - Ground * 0.5f, Mid.Y - High * 0.5f);
	P.Alpha = Shown * In(0.f, 0.3f);
	P.Fade(L, From, FVector2f(Ground, High), FLinearColor::Black, { 0.f, 0.55f, 0.66f, 0.55f, 0.f });
	if (bMe)
	{
		P.Fade(L, From, FVector2f(Ground, High), Amber, { 0.f, 0.13f, 0.20f, 0.13f, 0.f });
		if (bMatch) P.Fade(L + 1, From, FVector2f(Ground, 2.f), Amber, { 0.f, 1.f, 0.f });   // after a round the banner's own line is there
		P.Fade(L + 1, From + FVector2f(0.f, High - 2.f), FVector2f(Ground, 2.f), Amber, { 0.f, 1.f, 0.f });
		// One light runs over it
		const float Run = (Age - 0.55f) / 0.9f;
		if (Run > 0.f && Run < 1.f) P.Fade(L + 1, FVector2f(Mid.X + (Run - 0.5f) * Wide * 1.1f - 90.f * K, From.Y), FVector2f(180.f * K, High), FLinearColor(1.f, 0.85f, 0.55f), { 0.f, 0.30f * FMath::Sin(Run * UE_PI), 0.f });
	}

	// ---- the soldier ----
	const float Come = In(0.05f, 0.45f), Rad = R * (0.82f + 0.18f * Come);
	P.Alpha = Shown * Come;
	P.Box(L + 2, Head - FVector2f(Rad + 3.f), FVector2f(Rad * 2.f + 6.f), FLinearColor(0.02f, 0.02f, 0.03f, 0.95f), FHudPaint::Disc());
	if (Face.Picture && Face.Picture->GetResourceObject()) P.Portrait(L + 3, Head, Rad, *Face.Picture, Face.At, Face.Reach, true);
	else Star(P, L + 3, Head, Rad * 0.6f, Amber);
	Arc(P, L + 4, Head, Rad, In(0.15f, 0.7f), Amber, 4.f * K);
	const float Wave = (Age - 0.6f) / 0.8f;
	if (Wave > 0.f && Wave < 1.f) P.Ring(L + 2, Head, R + 24.f * K * Ease(Wave), Thin(Amber, (1.f - Wave) * (bMe ? 0.9f : 0.5f)), 2.f);
	const float Badge = In(0.5f, 0.35f);
	P.Alpha = Shown * Badge;
	const FVector2f Below = Head + FVector2f(0.f, R);
	const float BadgeR = 17.f * K * (1.5f - 0.5f * Badge);
	P.Box(L + 5, Below - FVector2f(BadgeR), FVector2f(BadgeR * 2.f), FLinearColor(0.02f, 0.02f, 0.03f, 1.f), FHudPaint::Disc());
	Star(P, L + 6, Below + FVector2f(0.f, 0.5f * K), BadgeR * 0.72f, Amber);

	// ---- title, name, deeds ----
	auto Write = [&](float Delay, float Off, float Y, const FString& What, const FSlateFontInfo& Font, const FLinearColor& C)
	{
		const float T = In(Delay, 0.45f);
		P.Alpha = Shown * T;
		P.Text(L + 5, FVector2f(X + Off + 26.f * K * (1.f - T), Mid.Y + Y * K), What, Font, C, 0.f, 0.5f);
	};
	Write(0.18f, 0.f, -49.f, Tag, Title, Amber);
	Write(0.28f, 5.f * K, -7.f, Name, Big, bMe ? Amber : White);
	float Off = 0.f, Delay = 0.45f;
	for (const FDeed& Each : Deeds)
	{
		if (Each.Count)
		{
			// A large one runs up; the room is that of the whole number
			Write(Delay, Off, 49.f, FText::AsNumber(Each.Count < 50 ? Each.Count : FMath::RoundToInt(Each.Count * In(Delay, 0.6f))).ToString(), Number, White);
			Off += P.Measure(FText::AsNumber(Each.Count).ToString(), Number).X + Near;
		}
		Write(Delay, Off, Each.Count ? 51.f : 49.f, Each.Word, Word, Each.Count ? Thin(White, 0.72f) : White);
		Off += P.Measure(Each.Word, Word).X + Between;
		Delay += 0.1f;
	}
	if (Stars)
	{
		const float T = In(Delay, 0.45f);
		P.Alpha = Shown * T;
		Star(P, L + 5, FVector2f(X + Off + StarR + 26.f * K * (1.f - T), Mid.Y + 48.f * K), StarR, Amber);
		Write(Delay, Off + StarR * 2.f + Near, 49.f, FString::FromInt(Stars), Number, Amber);
	}
	P.Alpha = 1.f;
	P.Out.PopPixelSnappingMethod();
}

void MvpPaint::Line(const FHudPaint& P, int32 L, const FVector2f& Mid, const FSearchMvp& Mvp, bool bMe)
{
	if (!Mvp.IsSet()) return;
	using namespace HudColor;
	const FSlateFontInfo Small = ShopSign::Letters(14, 160), Big = FHudPaint::Plain(16), Words = FHudPaint::Plain(14, false);
	const FString Tag = TEXT("MVP"), Name = Fitting(P, Mvp.Name, Big, 260.f), Why = Mvp.Words(), Count = FString::FromInt(Mvp.Stars);
	const float Gap = 14.f, Far = 22.f, StarR = 7.f;
	const float TagW = P.Measure(Tag, Small).X, NameW = P.Measure(Name, Big).X, WhyW = P.Measure(Why, Words).X;
	const float StarsW = Mvp.Stars ? Far + StarR * 2.f + 6.f + P.Measure(Count, Big).X : 0.f;
	float X = Mid.X - (TagW + Gap + NameW + Far + WhyW + StarsW) * 0.5f;
	P.Text(L, FVector2f(X, Mid.Y), Tag, Small, Amber, 0.f, 0.5f);
	X += TagW + Gap;
	P.Text(L, FVector2f(X, Mid.Y), Name, Big, bMe ? Amber : White, 0.f, 0.5f);
	X += NameW + Far;
	P.Text(L, FVector2f(X, Mid.Y), Why, Words, Thin(White, 0.85f), 0.f, 0.5f);
	if (Mvp.Stars == 0) return;
	X += WhyW + Far;
	Star(P, L, FVector2f(X + StarR, Mid.Y - 0.5f), StarR, Amber);
	P.Text(L, FVector2f(X + StarR * 2.f + 6.f, Mid.Y), Count, Big, White, 0.f, 0.5f);
}

void MvpPaint::Stars(const FHudPaint& P, int32 L, const FVector2f& Left, int32 Count)
{
	if (Count <= 0) return;
	Star(P, L, Left + FVector2f(5.5f, 0.f), 5.5f, HudColor::Amber);
	P.Text(L, Left + FVector2f(14.f, 0.f), FString::FromInt(Count), FHudPaint::Plain(11), HudColor::Muted, 0.f, 0.5f);
}
