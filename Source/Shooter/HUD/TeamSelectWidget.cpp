#include "TeamSelectWidget.h"
#include "HudPaint.h"
#include "MatchIntro.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameState.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/TeamsGameMode.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Shooter/Search/SearchGameMode.h"

namespace TeamSelect
{
	const FVector2f Panel(620.f, 590.f);
	constexpr float Lean = 84.f;      // how far the top edge stands right of the bottom one
	constexpr float Gap = 16.f;
	bool OnIce(const UObject* World) { return UGameplayStatics::GetCurrentLevelName(World, true) == TEXT("BlackIce"); }
	float Smooth(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
}

UTeamSelectWidget* UTeamSelectWidget::Begin(AShooterPlayerController* Player)
{
	const AGameState* GS = Player ? Player->GetWorld()->GetGameState<AGameState>() : nullptr;
	if (GS == nullptr || !Player->IsLocalController() || (GS->GetMatchState() != MatchState::WaitingToStart && GS->GetMatchState() != MatchState::InProgress)) return nullptr;
	const AShooterPlayerState* Me = Player->GetPlayerState<AShooterPlayerState>();
	if (Me == nullptr) return nullptr;
	const ATeamsGameMode* Mode = GS->GetDefaultGameMode<ATeamsGameMode>();
	if (Mode == nullptr || Player->GetPhaseTimeLeft() < 1.f) return nullptr;
	UTeamSelectWidget* Screen = CreateWidget<UTeamSelectWidget>(Player, UTeamSelectWidget::StaticClass());
	if (Screen == nullptr) return nullptr;
	Screen->Player = Player;
	Screen->Opened = FPlatformTime::Seconds();
	Screen->bLate = GS->GetMatchState() == MatchState::InProgress;
	Screen->CloseAt = Screen->Opened + ATeamsGameMode::JoinPickSeconds;
	if (UObject* Letters = LoadObject<UObject>(nullptr, TEXT("/Game/Fonts/SpaceMission-rgyw9_Font.SpaceMission-rgyw9_Font")))
	{
		Screen->BaseFont = FSlateFontInfo(Letters, 20);
		Screen->bHasFont = true;
	}
	static const TCHAR* Paths[] = { TEXT("/Game/BluePrints/HUD/Teams/T_Side_Soldiers.T_Side_Soldiers"), TEXT("/Game/BluePrints/HUD/Teams/T_Side_Locals.T_Side_Locals") };
	static const TCHAR* IcePaths[] = { TEXT("/Game/BluePrints/HUD/Teams/T_Side_IceWhite.T_Side_IceWhite"), TEXT("/Game/BluePrints/HUD/Teams/T_Side_IceDark.T_Side_IceDark") };
	const bool bIce = TeamSelect::OnIce(Player);
	for (int32 i = 0; i < 2; ++i)
	{
		Screen->Pictures[i] = LoadObject<UTexture2D>(nullptr, bIce ? IcePaths[i] : Paths[i]);
		if (Screen->Pictures[i]) Screen->Brushes[i].SetResourceObject(Screen->Pictures[i]);
	}
	Screen->SetVisibility(ESlateVisibility::Visible);
	Screen->AddToViewport(6);   // over the opening
	FInputModeGameAndUI Mix;
	Mix.SetHideCursorDuringCapture(false);
	Mix.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Player->SetInputMode(Mix);
	Player->SetShowMouseCursor(true);
	return Screen;
}

void UTeamSelectWidget::Close()
{
	RemoveFromParent();
	if (Player == nullptr) return;
	Player->SetShowMouseCursor(false);
	Player->SetInputMode(FInputModeGameOnly());
}

bool UTeamSelectWidget::Update()
{
	const AGameState* GS = GetWorld() ? GetWorld()->GetGameState<AGameState>() : nullptr;
	const double Now = FPlatformTime::Seconds();
	const AShooterPlayerState* Mine = Player ? Player->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (bLate && Mine && Mine->bPickedSide) CloseAt = FMath::Min(CloseAt, Now + 0.8);
	const bool bOver = GS == nullptr || (bLate ? Now >= CloseAt || GS->GetMatchState() != MatchState::InProgress : GS->GetMatchState() != MatchState::WaitingToStart || Player->GetPhaseTimeLeft() <= 0.f);
	if (Player == nullptr || bOver || Player->GetPawn() != nullptr)
	{
		Close();
		return false;
	}
	auto Any = [this](std::initializer_list<FKey> Keys) { for (const FKey& Key : Keys) if (Player->WasInputKeyJustPressed(Key)) return true; return false; };
	if (Any({ EKeys::One, EKeys::NumPadOne, EKeys::Left, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left, EKeys::Gamepad_LeftShoulder })) Pick(0);
	else if (Any({ EKeys::Two, EKeys::NumPadTwo, EKeys::Right, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right, EKeys::Gamepad_RightShoulder })) Pick(1);
	return true;
}

void UTeamSelectWidget::Pick(int32 Card)
{
	const AShooterPlayerState* Me = Player ? Player->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (Me == nullptr || (Me->bPickedSide && Me->GetTeam() == SideOf(Card))) return;
	if (bLate && (Me->bPickedSide || !ATeamsGameMode::HasRoom(GetWorld()->GetGameState(), Me, SideOf(Card)))) return;
	Player->ServerPickSide(SideOf(Card));
	PickedAt = FPlatformTime::Seconds();
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Side_Pick"), 0.8f);
}

float UTeamSelectWidget::Fit(const FVector2f& Screen) { return FMath::Min3(1.f, Screen.X / 1480.f, Screen.Y / 1000.f); }

float UTeamSelectWidget::Shown() const
{
	const float In = TeamSelect::Smooth((float)(FPlatformTime::Seconds() - Opened - 0.45) / 0.55f);
	const float Left = bLate ? (float)(CloseAt - FPlatformTime::Seconds()) : Player ? Player->GetPhaseTimeLeft() : 1.f;
	const float Out = TeamSelect::Smooth(((bLate ? 0.45f : 0.6f) - Left) / (bLate ? 0.4f : 0.5f));
	return In * (1.f - Out);
}

FVector2f UTeamSelectWidget::PanelPoint(const FVector2f& Screen, int32 Card, float U, float V) const
{
	using namespace TeamSelect;
	const float Out = Card == 0 ? -1.f : 1.f, F = Fit(Screen);
	const float Scale = F * (1.f + 0.028f * Hover[Card] + 0.02f * Chosen[Card] - 0.02f * Chosen[1 - Card]);
	const FVector2f Mid(Screen.X * 0.5f + Out * (Panel.X + Gap) * 0.5f * F + Out * (1.f - Shown()) * 340.f, Screen.Y * 0.455f);
	return Mid + FVector2f((U - 0.5f) * Panel.X + (0.5f - V) * Lean, (V - 0.5f) * Panel.Y) * Scale;
}

int32 UTeamSelectWidget::CardAt(const FGeometry& Geometry, const FVector2D& ScreenPos) const
{
	const FVector2f At = FVector2f(Geometry.AbsoluteToLocal(ScreenPos)), Size = FVector2f(Geometry.GetLocalSize());
	for (int32 i = 0; i < 2; ++i)
	{
		const FVector2f A = PanelPoint(Size, i, 0.f, 0.f), B = PanelPoint(Size, i, 1.f, 0.f), C = PanelPoint(Size, i, 0.f, 1.f);
		const float V = (At.Y - A.Y) / (C.Y - A.Y);
		const float Left = FMath::Lerp(A.X, C.X, V);
		if (V >= 0.f && V <= 1.f && At.X >= Left && At.X <= Left + B.X - A.X) return i;
	}
	return INDEX_NONE;
}

void UTeamSelectWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const AShooterPlayerState* Me = Player ? Player->GetPlayerState<AShooterPlayerState>() : nullptr;
	for (int32 i = 0; i < 2; ++i)
	{
		Hover[i] = FMath::FInterpTo(Hover[i], Hovered == i ? 1.f : 0.f, InDeltaTime, 11.f);
		Chosen[i] = FMath::FInterpTo(Chosen[i], Me && Me->bPickedSide && Me->GetTeam() == SideOf(i) ? 1.f : 0.f, InDeltaTime, 10.f);
	}
}

FReply UTeamSelectWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const int32 Card = CardAt(InGeometry, InMouseEvent.GetScreenSpacePosition());
	if (Card != INDEX_NONE) Pick(Card);
	return FReply::Handled();
}

FReply UTeamSelectWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Hovered = CardAt(InGeometry, InMouseEvent.GetScreenSpacePosition());
	return FReply::Unhandled();
}

void UTeamSelectWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	Hovered = INDEX_NONE;
}

int32 UTeamSelectWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 L = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled) + 1;
	const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	const AShooterPlayerState* Me = Player ? Player->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (GS == nullptr || Me == nullptr) return L;
	using namespace HudColor;
	using TeamSelect::Smooth;
	FHudPaint P(AllottedGeometry, OutDrawElements, BaseFont, bHasFont);
	const FVector2f S = FVector2f(AllottedGeometry.GetLocalSize());
	const float In = Shown(), F = Fit(S);
	const double Now = FPlatformTime::Seconds();
	const bool bPicked = Me->bPickedSide;
	auto Size = [F](float Points) { return FMath::Max(8, FMath::RoundToInt(Points * F)); };
	auto With = [](FLinearColor C, float A) { C.A = A; return C; };

	// Its colours carry their own strength
	auto Quad = [&](int32 Layer, const FVector2f (&At)[4], const FLinearColor (&Colors)[4], const FSlateBrush* Picture = nullptr, const FVector2f* UV = nullptr)
	{
		TGuardValue<float> Full(P.Alpha, 1.f);
		P.Quad(Layer, At, Colors, Picture, UV);
	};
	// A leaning box anywhere, one colour
	auto Tag = [&](int32 Layer, FVector2f At, FVector2f Box, const FLinearColor& C)
	{
		const float Over = Box.Y * TeamSelect::Lean / TeamSelect::Panel.Y;
		Quad(Layer, { At + FVector2f(Over, 0.f), At + FVector2f(Over + Box.X, 0.f), At + FVector2f(0.f, Box.Y), At + Box }, { C, C, C, C });
	};

	// The town steps back
	P.Box(L, FVector2f(0.f), S, FLinearColor(0.f, 0.f, 0.f, 0.5f * In));

	const bool bIce = TeamSelect::OnIce(this), bIceKills = bIce && GS && GS->GetDefaultGameMode<ASearchGameMode>() == nullptr;   // no bomb: nobody attacks or defends
	for (int32 i = 0; i < 2; ++i)
	{
		const ETeam Side = SideOf(i);
		const bool bMine = bPicked && Me->GetTeam() == Side;
		const FLinearColor C = i == 1 ? FLinearColor(1.f, 0.42f, 0.12f) : bIce ? FLinearColor(0.45f, 0.78f, 1.f) : FLinearColor(0.26f, 0.78f, 0.25f);   // camouflage (on Black Ice snow light) against desert dusk
		const float Lift = FMath::Max(Hover[i], Chosen[i]);
		const bool bFull = bLate && !bMine && !ATeamsGameMode::HasRoom(GS, Me, Side);
		const float Light = (bFull ? 0.5f : 1.f) * FMath::Lerp(0.72f, 1.06f, Lift) * FMath::Lerp(1.f, 0.42f, Chosen[1 - i] * (1.f - Hover[i] * 0.6f));
		auto At = [&](float U, float V) { return PanelPoint(S, i, U, V); };
		// Part of the panel from V0 to V1, upper and lower colour
		auto Band = [&](int32 Layer, float V0, float V1, const FLinearColor& Upper, const FLinearColor& Lower) { Quad(Layer, { At(0.f, V0), At(1.f, V0), At(0.f, V1), At(1.f, V1) }, { Upper, Upper, Lower, Lower }); };

		// Light around it
		if (Lift > 0.01f) for (int32 k = 1; k <= 7; ++k)
		{
			const float Ux = k * 4.f / TeamSelect::Panel.X, Vy = k * 4.f / TeamSelect::Panel.Y;
			const FLinearColor Glow = With(C, 0.055f * Lift * In);
			Quad(L + 1, { At(-Ux, -Vy), At(1.f + Ux, -Vy), At(-Ux, 1.f + Vy), At(1.f + Ux, 1.f + Vy) }, { Glow, Glow, Glow, Glow });
		}
		Band(L + 2, 0.f, 1.f, FLinearColor(0.02f, 0.02f, 0.03f, In), FLinearColor(0.02f, 0.02f, 0.03f, In));
		if (Pictures[i])
		{
			// Square picture over the box round the leaning panel; it comes a little closer under the mouse. The soldier is mirrored: they face each other
			const float Wide = TeamSelect::Panel.X + TeamSelect::Lean, Zoom = 1.04f + 0.05f * Lift + 0.012f * FMath::Sin((float)(Now * 0.6) + i * 2.f);
			auto UV = [&](float U, float V)
			{
				const float X = ((U - 0.5f) * TeamSelect::Panel.X + (0.5f - V) * TeamSelect::Lean) / Wide / Zoom;
				return FVector2f(0.5f + (i == 0 ? -X : X), 0.47f + (V - 0.5f) * TeamSelect::Panel.Y / Wide / Zoom);
			};
			const FVector2f UVs[] = { UV(0.f, 0.f), UV(1.f, 0.f), UV(0.f, 1.f), UV(1.f, 1.f) };
			const FLinearColor Lit(Light, Light, Light, In);
			Quad(L + 3, { At(0.f, 0.f), At(1.f, 0.f), At(0.f, 1.f), At(1.f, 1.f) }, { Lit, Lit, Lit, Lit }, &Brushes[i], UVs);
		}
		// Night rises from below, with the colour of the side in it
		Band(L + 4, 0.f, 0.22f, FLinearColor(0.f, 0.f, 0.f, 0.45f * In), FLinearColor(0.f, 0.f, 0.f, 0.f));
		Band(L + 4, 0.42f, 0.74f, With(C * 0.05f, 0.f), With(C * 0.05f, 0.82f * In));
		Band(L + 4, 0.74f, 1.f, With(C * 0.05f, 0.82f * In), With(C * 0.12f, 0.96f * In));
		Band(L + 5, 0.86f, 1.f, With(C, 0.f), With(C, (0.10f + 0.22f * Lift) * In));

		// A streak of light runs over it when it is chosen
		const float Run = (float)(Now - PickedAt) / 0.5f;
		if (bMine && Run < 1.f)
		{
			const float U = FMath::Lerp(-0.35f, 1.05f, Run), U0 = FMath::Clamp(U, 0.f, 1.f), U1 = FMath::Clamp(U + 0.15f, 0.f, 1.f), U2 = FMath::Clamp(U + 0.3f, 0.f, 1.f);
			const FLinearColor Off(1.f, 1.f, 1.f, 0.f), On(1.f, 1.f, 1.f, 0.34f * (1.f - Run * 0.5f));
			Quad(L + 6, { At(U0, 0.f), At(U1, 0.f), At(U0, 1.f), At(U1, 1.f) }, { Off, On, Off, On });
			Quad(L + 6, { At(U1, 0.f), At(U2, 0.f), At(U1, 1.f), At(U2, 1.f) }, { On, Off, On, Off });
		}

		// Frame: a hairline, in colour when it is yours; a heavy foot under it
		P.Alpha = 1.f;
		const FLinearColor Frame = With(FMath::Lerp(FMath::Lerp(White, White, Hover[i]), C, Chosen[i]), FMath::Lerp(0.28f, 1.f, Lift) * In);
		P.Line(L + 7, { At(0.f, 0.f), At(1.f, 0.f), At(1.f, 1.f), At(0.f, 1.f), At(0.f, 0.f) }, Frame, FMath::Lerp(1.2f, 2.6f, Chosen[i]));
		const float Foot = 7.f / TeamSelect::Panel.Y;
		Quad(L + 7, { At(0.f, 1.f - Foot), At(FMath::Lerp(0.3f, 1.f, Lift), 1.f - Foot), At(0.f, 1.f), At(FMath::Lerp(0.3f, 1.f, Lift), 1.f) }, { With(C, In), With(C, In), With(C, In), With(C, In) });

		// Name
		P.Alpha = In * FMath::Lerp(1.f, 0.6f, Chosen[1 - i] * (1.f - Hover[i]));
		const FVector2f Name = At(0.f, 0.655f) + FVector2f(34.f, 0.f) * F;
		P.Text(L + 8, Name, UBotMatchSubsystem::NameOfMap(FName(*UGameplayStatics::GetCurrentLevelName(this, true))), P.Font(Size(24)), C);
		P.Text(L + 8, Name + FVector2f(-6.f, 26.f) * F, bIceKills ? (i == 0 ? TEXT("SNOW TROOPS") : TEXT("NIGHT GUARD")) : i == 0 ? TEXT("ATTACKERS") : TEXT("DEFENDERS"), P.Font(Size(54)), White);

		// The key that picks it, and the seal once it has
		const FVector2f Key = At(0.f, 0.f) + FVector2f(14.f, 18.f) * F;
		const float KeyH = 36.f * F;
		Tag(L + 8, Key, FVector2f(40.f * F, KeyH), With(Amber, P.Alpha));
		P.Text(L + 9, Key + FVector2f(22.5f * F, KeyH * 0.5f), i == 0 ? TEXT("1") : TEXT("2"), P.Font(Size(20), false), FLinearColor(0.02f, 0.02f, 0.025f), 0.5f, 0.5f);
		if (bFull)
		{
			const FVector2f Seal = At(1.f, 0.f) + FVector2f(-110.f, 18.f) * F;
			Tag(L + 8, Seal, FVector2f(86.f * F, KeyH), FLinearColor(0.5f, 0.5f, 0.52f, In));
			P.Text(L + 9, Seal + FVector2f(46.f * F, KeyH * 0.5f), TEXT("FULL"), P.Font(Size(15), false), FLinearColor(0.02f, 0.02f, 0.025f), 0.5f, 0.5f);
		}
		if (Chosen[i] > 0.02f)
		{
			const FVector2f Seal = At(1.f, 0.f) + FVector2f(-150.f + 24.f * (1.f - Chosen[i]), 18.f) * F;
			P.Alpha = In * Chosen[i];
			Tag(L + 8, Seal, FVector2f(126.f * F, KeyH), With(C, P.Alpha));
			P.Text(L + 9, Seal + FVector2f(66.f * F, KeyH * 0.5f), TEXT("YOUR SIDE"), P.Font(Size(15), false), FLinearColor(0.02f, 0.02f, 0.025f), 0.5f, 0.5f);
		}

		// Who is on this side
		P.Alpha = In;
		FVector2f Row = At(0.f, 0.93f) + FVector2f(34.f, 0.f) * F;
		const float RowEnd = At(1.f, 0.925f).X - 30.f * F;
		int32 More = 0;
		for (const APlayerState* Each : GS->PlayerArray)
		{
			const AShooterPlayerState* Other = Cast<AShooterPlayerState>(Each);
			if (Other == nullptr || Other->GetTeam() != Side) continue;
			if (!Other->bPickedSide && (!bLate || Other == Me || Other->IsABot())) continue;
			const bool bMe = Other == Me;
			FString Who = bMe ? FString(TEXT("You")) : Other->GetPlayerName();
			if (Who.Len() > 12) Who = Who.Left(11) + TEXT(".");
			const FSlateFontInfo Small = FHudPaint::Plain(Size(13));
			const float W = P.Measure(Who, Small).X + 22.f * F, H = 26.f * F;
			if (Row.X + W > RowEnd) { ++More; continue; }
			Tag(L + 8, Row - FVector2f(0.f, H * 0.5f), FVector2f(W, H), bMe ? With(C, In) : FLinearColor(1.f, 1.f, 1.f, 0.16f * In));
			P.Text(L + 9, Row + FVector2f(W * 0.5f + 2.f, 0.f), Who, Small, bMe ? FLinearColor(0.02f, 0.02f, 0.02f) : White, 0.5f, 0.5f);
			Row.X += W + 8.f * F;
		}
		if (More > 0) P.Text(L + 8, Row, FString::Printf(TEXT("+%d"), More), FHudPaint::Plain(Size(13)), White, 0.f, 0.5f);
	}

	// Between them
	P.Alpha = In;
	{
		const FVector2f Mid(S.X * 0.5f, S.Y * 0.455f), Box = FVector2f(84.f, 62.f) * F;
		const FVector2f Corner = Mid - Box * 0.5f - FVector2f(Box.Y * TeamSelect::Lean / TeamSelect::Panel.Y * 0.5f, 0.f);
		Tag(L + 10, Corner - FVector2f(3.f), Box + FVector2f(6.f), With(Amber, In));
		Tag(L + 11, Corner, Box, FLinearColor(0.02f, 0.02f, 0.03f, In));
		P.Text(L + 12, Mid, TEXT("VS"), P.Font(Size(28), false), White, 0.5f, 0.5f);
	}

	// Title and what happens next
	const FVector2f Title(S.X * 0.5f, S.Y * 0.455f - (TeamSelect::Panel.Y * 0.5f + 76.f) * F - (1.f - In) * 30.f);
	P.Text(L + 8, Title, TEXT("CHOOSE YOUR SIDE"), P.Font(Size(40)), White, 0.5f, 0.5f);
	Tag(L + 8, Title + FVector2f(-38.f, 30.f) * F, FVector2f(76.f, 5.f) * F, With(Amber, In));
	int32 Waiting = 0;
	for (const APlayerState* Each : GS->PlayerArray) { const AShooterPlayerState* Other = Cast<AShooterPlayerState>(Each); if (Other && !Other->IsABot() && !Other->bPickedSide) ++Waiting; }
	const FString Line = bLate ? (bPicked ? FString(TEXT("")) : FString::Printf(TEXT("Match running. Auto pick in %d"), FMath::Max(0, FMath::CeilToInt((float)(CloseAt - Now))))) : !bPicked ? FString(TEXT("No pick puts you in the smaller team")) : Waiting > 0 ? FString::Printf(TEXT("Waiting for %d more %s"), Waiting, Waiting == 1 ? TEXT("player") : TEXT("players")) : FString(TEXT("Everyone is ready"));
	P.Text(L + 8, FVector2f(S.X * 0.5f, S.Y * 0.455f + (TeamSelect::Panel.Y * 0.5f + 42.f) * F), Line, FHudPaint::Plain(Size(15), false), FLinearColor(0.9f, 0.88f, 0.85f), 0.5f, 0.5f);
	return L + 13;
}
