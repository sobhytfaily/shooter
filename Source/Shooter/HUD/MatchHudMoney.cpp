// Money of Search and Destroy on the match HUD: what one has, over the block of the gun, what comes in beside it, what the round has brought
// under its banner, and the key of the shop while it is open. The shop itself is BuyMenu.cpp.

#include "MatchHudWidget.h"
#include "HudPaint.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/HUD/BuyMenu.h"
#include "Shooter/HUD/MatchBoardWidget.h"
#include "Shooter/HUD/MatchIntro.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/Search/PlayerPurse.h"

void UMatchHudWidget::PaintMoney(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer) const
{
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const UPlayerPurse* Purse = UPlayerPurse::Of(PC);
	const AShooterGameState* GS = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	if (Purse == nullptr || GS == nullptr || !GS->IsSearch() || GS->Search.Phase == ESearchPhase::Done || (IsValid(PC->Intro) && PC->Intro->GetHeightShare() > 0.1f)) return;
	using namespace HudColor;
	const double Now = FPlatformTime::Seconds();
	const FVector2f S(Geometry.GetLocalSize());
	const float Free = 1.f - UMatchBoardWidget::Presence();
	auto Ease = [](float T) { return 1.f - FMath::Cube(1.f - FMath::Clamp(T, 0.f, 1.f)); };
	auto Thin = [](FLinearColor C, float A) { C.A *= A; return C; };
	Out.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);
	FHudPaint P(Geometry, Out, FHudPaint::Plain(12), true);

	// ---- what one has ----
	const float Dt = FMath::Min((float)FApp::GetDeltaTime(), 0.05f);
	if (MoneyShown < 0.f) MoneyShown = float(Purse->Money);
	MoneyShown = FMath::Abs(MoneyShown - Purse->Money) < 6.f ? float(Purse->Money) : FMath::FInterpTo(MoneyShown, float(Purse->Money), Dt, 9.f);
	const bool bMenu = Purse->IsMenuOpen();
	const FVector2f At(S.X - Margin, S.Y - Margin - 104.f - 63.f);
	P.Alpha = Free;
	if (!bMenu)
	{
		// On the same dark glass as the gun block under it: a banknote, the sum, and a line that lights up when it changes
		const FString Sum = SearchShop::Write(FMath::RoundToInt(MoneyShown));
		const FSlateFontInfo Big = ShopSign::Letters(18, 40);
		const float Wide = P.Measure(Sum, Big).X, High = 31.f, Rim = 13.f, Note = 19.f;
		const float Lit = FMath::Square(FMath::Clamp(1.f - float(Now - Purse->MoneyChanged) / 0.9f, 0.f, 1.f));
		const FLinearColor Tone = Purse->LastChange < 0 ? FLinearColor(1.f, 0.36f, 0.26f, 1.f) : Amber;
		const float W = Rim + Note + 10.f + Wide + Rim, L = At.X + 10.f - W;
		const FVector2f Corner(L, At.Y - High * 0.5f);
		for (int32 i = 4; i >= 1; --i)
		{
			const FSlateRoundedBoxBrush Soft(FLinearColor::White, 10.f + i * 2.5f);
			P.Box(Layer, Corner - FVector2f(i * 2.5f), FVector2f(W, High) + FVector2f(i * 5.f), Thin(Glass, 0.16f * (1.f - i / 5.f)), &Soft);
		}
		static const FSlateRoundedBoxBrush Core(FLinearColor::White, 10.f);
		P.Box(Layer, Corner, FVector2f(W, High), Thin(Glass, 0.85f), &Core);
		if (Lit > 0.f) P.Fade(Layer + 1, FVector2f(L + 6.f, At.Y + High * 0.5f - 1.5f), FVector2f(W - 12.f, 1.5f), Tone, { 0.f, 0.9f * Lit, 0.9f * Lit, 0.f });
		static const FSlateRoundedBoxBrush Paper(FLinearColor::Transparent, 2.5f, FLinearColor::White, 1.4f);
		P.Box(Layer + 2, FVector2f(L + Rim, At.Y - 5.5f), FVector2f(Note, 11.f), Thin(Amber, 0.95f), &Paper);
		P.Box(Layer + 2, FVector2f(L + Rim + Note * 0.5f - 2.f, At.Y - 2.f), FVector2f(4.f), Thin(Amber, 0.95f), FHudPaint::Disc());
		P.Text(Layer + 2, FVector2f(At.X + 10.f - Rim, At.Y), Sum, Big, FMath::Lerp(White, Tone, Lit * 0.8f), 1.f, 0.5f);
		float X = L - 16.f;
		if (Purse->bKit) { ShopSign::Draw(P, Layer + 2, EShopKind::Kit, FVector2f(X, At.Y), 17.f, Friend); X -= 22.f; }
		// What has just come in stands beside it and goes into it
		float Row = 0.f;
		for (int32 i = Purse->Earned.Num() - 1; i >= 0; --i)
		{
			const UPlayerPurse::FEarned& Each = Purse->Earned[i];
			const float Age = float(Now - Each.At);
			if (Age > 2.6f || GS->Search.Phase == ESearchPhase::RoundOver) continue;
			P.Alpha = Free * Ease(Age / 0.2f) * (1.f - Ease((Age - 2.f) / 0.6f));
			P.Text(Layer + 2, FVector2f(X - 10.f * (1.f - Ease(Age / 0.3f)), At.Y - Row), (Each.Amount > 0 ? TEXT("+") : TEXT("")) + SearchShop::Write(Each.Amount), ShopSign::Letters(12, 60), Each.Amount > 0 ? Amber : FLinearColor(1.f, 0.32f, 0.26f), 1.f, 0.5f);
			Row += 19.f * P.Alpha;
		}
	}

	// ---- the key of the shop ----
	if (!bMenu && Purse->CanBuyNow() && !PC->IsViewHeld() && !PC->SideChoice)
	{
		const int32 Left = FMath::Max(0, FMath::CeilToInt(Purse->GetTimeLeft()));
		const FString Key = ShooterBindings::PromptFor(this, TEXT("Buy")), Clock = FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60);
		const FSlateFontInfo F = ShopSign::Letters(11, 120);
		const FVector2f K = P.Measure(Key, F), W = P.Measure(TEXT("BUY"), F), C = P.Measure(Clock, F);
		P.Alpha = Free * FMath::Clamp(Purse->GetTimeLeft() / 0.5f, 0.f, 1.f);
		float X = S.X * 0.5f - (K.X + W.X + C.X + 26.f) * 0.5f;
		const float Y = S.Y - 40.f;
		P.Fade(Layer, FVector2f(S.X * 0.5f - 130.f, Y - 14.f), FVector2f(260.f, 28.f), FLinearColor::Black, { 0.f, 0.32f, 0.32f, 0.f });
		P.Text(Layer + 1, FVector2f(X, Y), Key, F, Amber, 0.f, 0.5f);
		X += K.X + 10.f;
		P.Text(Layer + 1, FVector2f(X, Y), TEXT("BUY"), F, White, 0.f, 0.5f);
		X += W.X + 16.f;
		P.Text(Layer + 1, FVector2f(X, Y), Clock, F, Thin(White, 0.55f), 0.f, 0.5f);
	}

	// ---- what the round has brought ----
	if (GS->Search.Phase == ESearchPhase::RoundOver)
	{
		struct FPart { FString Sum, Word; float Wide = 0.f; };
		TArray<FPart> Parts;
		for (const EMoneyWhy Why : { EMoneyWhy::Won, EMoneyWhy::Lost, EMoneyWhy::PlantedLost, EMoneyWhy::Plant, EMoneyWhy::Defuse, EMoneyWhy::Kill, EMoneyWhy::Mate })
		{
			int32 Sum = 0, Count = 0;
			for (const UPlayerPurse::FEarned& Each : Purse->Earned) if (Each.Why == Why && Each.Round == GS->Search.Round) { Sum += Each.Amount; ++Count; }
			if (Count == 0) continue;
			FPart New;
			New.Sum = (Sum > 0 ? TEXT("+") : TEXT("")) + SearchShop::Write(Sum);
			switch (Why)
			{
			case EMoneyWhy::Won:         New.Word = TEXT("ROUND WON"); break;
			case EMoneyWhy::Lost:        New.Word = TEXT("ROUND LOST"); break;
			case EMoneyWhy::PlantedLost: New.Word = TEXT("BOMB WAS PLANTED"); break;
			case EMoneyWhy::Plant:       New.Word = TEXT("PLANT"); break;
			case EMoneyWhy::Defuse:      New.Word = TEXT("DEFUSE"); break;
			case EMoneyWhy::Mate:        New.Word = TEXT("TEAMMATE"); break;
			default:                     New.Word = Count == 1 ? FString(TEXT("KILL")) : FString::Printf(TEXT("%d KILLS"), Count); break;
			}
			Parts.Add(New);
		}
		const FSlateFontInfo Big = ShopSign::Letters(12, 60), Small = ShopSign::Letters(8, 220);
		float Whole = -34.f;
		for (FPart& Each : Parts) { Each.Wide = P.Measure(Each.Sum, Big).X + 8.f + P.Measure(Each.Word, Small).X; Whole += Each.Wide + 34.f; }
		const float Since = float(FApp::GetCurrentTime() - PC->SearchPhaseSince), Y = S.Y * 0.235f + (GS->RoundMvp.IsSet() ? EarnedBelowMvp : EarnedBelowBanner);
		float X = S.X * 0.5f - Whole * 0.5f;
		for (int32 i = 0; i < Parts.Num(); ++i)
		{
			const float In = Ease((Since - 0.9f - i * 0.12f) / 0.45f);
			P.Alpha = Free * In;
			const FVector2f To(X, Y + 5.f * (1.f - In));
			const float Sum = P.Text(Layer + 2, To, Parts[i].Sum, Big, Parts[i].Sum.StartsWith(TEXT("-")) ? FLinearColor(1.f, 0.32f, 0.26f) : White, 0.f, 0.5f).X;
			P.Text(Layer + 2, To + FVector2f(Sum + 8.f, 1.f), Parts[i].Word, Small, Thin(White, 0.6f), 0.f, 0.5f);
			X += Parts[i].Wide + 34.f;
		}
	}
	Out.PopPixelSnappingMethod();
}
