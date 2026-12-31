#include "ChatBox.h"
#include "Shooter/Search/PlayerPurse.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableText.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/FontCache.h"
#include "GameFramework/PlayerController.h"
#include "Shooter/HUD/CharacterOverlay.h"
#include "Shooter/HUD/HudPaint.h"
#include "Shooter/HUD/LoadingScreens.h"
#include "Shooter/HUD/TeamSelectWidget.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "VoiceSign.h"

bool UChatBox::bTeamChosen = true;
TWeakObjectPtr<UGameViewportClient> UChatBox::Taken;

namespace ChatBox
{
	constexpr double Stay = 8.0;
	constexpr float Leave = 0.8f;
	constexpr int32 MostQuiet = 6;    // lines on the screen
	constexpr int32 MostOpen = 9;     // while typing
	constexpr int32 MostKept = 40;
	constexpr float Left = 46.f;
	constexpr float Up = 214.f;       // the line to type in, from the lower edge: the cards of the bomb and of the watched player stay free
	constexpr float Wide = 500.f;
	constexpr float TagWide = 38.f;
	constexpr float RowHigh = 20.f;

	static FSlateFontInfo Letters(const TCHAR* Face, int32 Size, int32 Spacing = 0)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(Face, Size);
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 1;
		F.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.35f);
		return F;
	}
	static FSlateFontInfo NameFont() { return Letters(TEXT("Bold"), 11); }
	static FSlateFontInfo TextFont() { return Letters(TEXT("Regular"), 11); }
	static FSlateFontInfo TagFont() { return Letters(TEXT("BoldCondensed"), 8, 200); }

	static float Width(const FString& S, const FSlateFontInfo& F) { return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(S, F)).X; }

	/** Arabic, Hebrew and their neighbours: the letters join and run from the right, which plain drawing cannot do */
	static bool NeedsShaping(const FString& S)
	{
		for (const TCHAR C : S) if ((C >= 0x0590 && C <= 0x0FFF) || (C >= 0xFB1D && C <= 0xFDFF) || (C >= 0xFE70 && C <= 0xFEFC)) return true;
		return false;
	}
	static void Write(const FHudPaint& P, int32 L, FVector2f LeftMid, const FString& S, const FSlateFontInfo& F, const FLinearColor& C)
	{
		if (!NeedsShaping(S)) { P.Text(L, LeftMid, S, F, C, 0.f, 0.5f); return; }
		const float Scale = P.G.GetAccumulatedLayoutTransform().GetScale();
		if (Scale <= 0.f) return;
		const FShapedGlyphSequenceRef Shaped = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeBidirectionalText(S, F, Scale, TextBiDi::ComputeBaseDirection(S), ETextShapingMethod::Auto);
		const FVector2f Size(Shaped->GetMeasuredWidth() / Scale, Shaped->GetMaxTextHeight() / Scale);
		FLinearColor Edge = F.OutlineSettings.OutlineColor;
		Edge.A *= P.Alpha;
		FSlateDrawElement::MakeShapedText(P.Out, L, P.G.ToPaintGeometry(Size, FSlateLayoutTransform(LeftMid - FVector2f(0.f, Size.Y * 0.5f))), Shaped, ESlateDrawEffect::None, P.A(C), Edge);
	}

	static const TCHAR* TagOf(EChatTo To) { return To == EChatTo::Team ? TEXT("TEAM") : To == EChatTo::Dead ? TEXT("DEAD") : TEXT("ALL"); }
	static FLinearColor ToneOf(EChatTo To) { return To == EChatTo::Team ? HudColor::Friend : To == EChatTo::Dead ? FLinearColor(0.95f, 0.42f, 0.40f) : HudColor::Muted; }
}

bool UChatBox::Initialize()
{
	if (!Super::Initialize()) return false;
	if (WidgetTree && WidgetTree->RootWidget == nullptr)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
		Root->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = Root;
		Entry = WidgetTree->ConstructWidget<UEditableText>();
		FEditableTextStyle Look = FCoreStyle::Get().GetWidgetStyle<FEditableTextStyle>("NormalEditableText");
		Look.SetFont(ChatBox::TextFont());
		Look.SetColorAndOpacity(FSlateColor(HudColor::White));
		Entry->SetWidgetStyle(Look);
		Entry->AllowContextMenu = false;
		Entry->SetRevertTextOnEscape(false);
		Entry->SetClearKeyboardFocusOnCommit(false);
		Entry->SetSelectAllTextOnCommit(false);
		Entry->SetVisibility(ESlateVisibility::Collapsed);
		Entry->OnTextChanged.AddDynamic(this, &UChatBox::OnTyped);
		EntrySlot = Root->AddChildToCanvas(Entry);
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	return true;
}

bool UChatBox::ToTeam() const { return bTeamChosen && UMatchChat::HasTeams(GetWorld()); }   // asked now: what was drawn last may be old

// ---------------------------------------------------------------- lines

void UChatBox::Add(const AShooterPlayerState* From, const FString& Text, EChatTo To)
{
	const AShooterPlayerController* PC = Cast<AShooterPlayerController>(GetOwningPlayer());
	const AShooterPlayerState* Mine = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (From == nullptr || !FSlateApplication::IsInitialized()) return;
	FLine Line;
	Line.Name = From->GetPlayerName();
	if (Line.Name.Len() > 20) Line.Name = Line.Name.Left(19) + TEXT("..");
	Line.Text = Text;
	Line.To = To;
	Line.Tone = From == Mine ? HudColor::Amber : !UMatchChat::HasTeams(GetWorld()) || Mine == nullptr || Mine->GetTeam() == ETeam::ET_NoTeam || From->GetTeam() == ETeam::ET_NoTeam ? HudColor::White
		: Mine->IsMateOf(From) ? FMath::Lerp(HudColor::Friend, HudColor::White, 0.35f) : FLinearColor(0.95f, 0.42f, 0.40f);
	Line.Since = FPlatformTime::Seconds();
	Break(Line);
	Lines.Add(MoveTemp(Line));
	if (Lines.Num() > ChatBox::MostKept) Lines.RemoveAt(0);
}

void UChatBox::Break(FLine& Line) const
{
	using namespace ChatBox;
	const FSlateFontInfo Font = TextFont();
	Line.NameWidth = Width(Line.Name, NameFont());
	const float First = Wide - TagWide - Line.NameWidth - 10.f, Rest = Wide - TagWide;
	Line.Rows.Reset();
	FString Row;
	auto Fits = [&](const FString& S) { return Width(S, Font) <= (Line.Rows.Num() == 0 ? First : Rest); };
	TArray<FString> Words;
	Line.Text.ParseIntoArray(Words, TEXT(" "), true);
	for (FString Word : Words)
	{
		const FString Longer = Row.IsEmpty() ? Word : Row + TEXT(" ") + Word;
		if (Fits(Longer)) { Row = Longer; continue; }
		if (!Row.IsEmpty()) { Line.Rows.Add(Row); Row.Reset(); }
		// A word longer than a whole row
		while (!Fits(Word))
		{
			int32 Cut = Word.Len() - 1;
			while (Cut > 1 && !Fits(Word.Left(Cut))) --Cut;
			if (Cut < 1) break;
			Line.Rows.Add(Word.Left(Cut));
			Word.RightChopInline(Cut);
		}
		Row = Word;
	}
	if (!Row.IsEmpty() || Line.Rows.Num() == 0) Line.Rows.Add(Row);
}

// ---------------------------------------------------------------- typing

void UChatBox::Open()
{
	APlayerController* PC = GetOwningPlayer();
	const AShooterPlayerController* Mine = Cast<AShooterPlayerController>(PC);
	UGameViewportClient* View = GetWorld() ? GetWorld()->GetGameViewport() : nullptr;
	// A menu, a page or the choice of a side has the mouse
	if (bOpen || Taken.IsValid() || Entry == nullptr || View == nullptr || PC == nullptr || PC->bShowMouseCursor || (Mine && (Mine->SideChoice || Mine->IsViewHeld())) || ULoadingScreens::IsCovering(this)) return;
	bOpen = true;
	Taken = View;
	OpenedAt = FPlatformTime::Seconds();
	Entry->SetText(FText::GetEmpty());
	Entry->SetVisibility(ESlateVisibility::HitTestInvisible);
	SetVisibility(ESlateVisibility::Visible);   // a click ends here and not in the game
	PC->FlushPressedKeys();
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Entry->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
}

void UChatBox::Close()
{
	if (!bOpen) return;
	bOpen = false;
	ClosedAt = FPlatformTime::Seconds();
}

void UChatBox::GiveBack()
{
	if (!Taken.IsValid()) return;
	APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr || PC->GetLocalPlayer() == nullptr) return;   // on the way to the next match: its own chat does it
	Taken.Reset();
	if (Entry) Entry->SetVisibility(ESlateVisibility::Collapsed);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	// Something with a mouse pointer came over it and has set the input for itself
	if (!PC->bShowMouseCursor) PC->SetInputMode(FInputModeGameOnly());
}

void UChatBox::Watch()
{
	const APlayerController* PC = GetOwningPlayer();
	const UWorld* World = GetWorld();
	if (PC == nullptr || World == nullptr || !Taken.IsValid() || Taken.Get() != World->GetGameViewport()) return;
	const double Now = FPlatformTime::Seconds();
	if (bOpen)
	{
		if (PC->bShowMouseCursor) Close();
		// The window had lost the keyboard, or a click went elsewhere
		else if (Now - OpenedAt > 0.25 && Entry && !Entry->HasKeyboardFocus() && FSlateApplication::Get().IsActive()) Entry->SetKeyboardFocus();
	}
	// Until the closing key is up: if it is held, its repeats would open the chat again, or the menu
	if (!bOpen && (Now - ClosedAt > 0.8 || PC->bShowMouseCursor)) GiveBack();
}

void UChatBox::Send()
{
	if (!bOpen || Entry == nullptr) return;
	UMatchChat* Chat = UMatchChat::Of(GetOwningPlayer());
	if (Chat && !Chat->Say(Entry->GetText().ToString(), ToTeam())) { RefusedAt = FPlatformTime::Seconds(); return; }   // the words stay
	Close();
}

void UChatBox::Switch() { if (UMatchChat::HasTeams(GetWorld())) bTeamChosen = !bTeamChosen; }

void UChatBox::OnTyped(const FText& Text)
{
	const FString Now = Text.ToString();
	if (Now.Len() > UMatchChat::Longest) Entry->SetText(FText::FromString(Now.Left(UMatchChat::Longest)));
}

FReply UChatBox::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	const bool bPad = Key.IsGamepadKey();
	if (!Taken.IsValid()) return Super::NativeOnPreviewKeyDown(Geometry, Event);
	if (!bOpen) return FReply::Handled();
	if (Key == EKeys::Enter) { if (!Event.IsRepeat()) Send(); return FReply::Handled(); }
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) { if (!Event.IsRepeat()) Close(); return FReply::Handled(); }
	if (Key == EKeys::Tab) { if (!Event.IsRepeat()) Switch(); return FReply::Handled(); }
	return bPad ? FReply::Handled() : FReply::Unhandled();
}

FReply UChatBox::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) { return Taken.IsValid() ? FReply::Handled() : Super::NativeOnKeyDown(Geometry, Event); }

FReply UChatBox::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (!Taken.IsValid()) return Super::NativeOnKeyUp(Geometry, Event);
	const FKey Key = Event.GetKey();
	if (!bOpen && (Key == EKeys::Enter || Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)) GiveBack();
	return FReply::Handled();
}

FReply UChatBox::NativeOnAnalogValueChanged(const FGeometry& Geometry, const FAnalogInputEvent& Event) { return Taken.IsValid() ? FReply::Handled() : Super::NativeOnAnalogValueChanged(Geometry, Event); }
FReply UChatBox::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) { return Taken.IsValid() ? FReply::Handled() : Super::NativeOnMouseButtonDown(Geometry, Event); }
FReply UChatBox::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) { return Taken.IsValid() ? FReply::Handled() : Super::NativeOnMouseWheel(Geometry, Event); }
FCursorReply UChatBox::NativeOnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) { return Taken.IsValid() ? FCursorReply::Cursor(EMouseCursor::None) : Super::NativeOnCursorQuery(Geometry, Event); }

#if !UE_BUILD_SHIPPING
void UChatBox::TestType(const FString& Text) { if (bOpen && Entry) Entry->SetText(FText::FromString(Text)); }
bool UChatBox::HasInput() const { return Taken.IsValid(); }
#endif

void UChatBox::NativeDestruct()
{
	Close();
	GiveBack();
	Super::NativeDestruct();
}

void UChatBox::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	bTeams = UMatchChat::HasTeams(GetWorld());
	Shown = FMath::FInterpConstantTo(Shown, bOpen ? 1.f : 0.f, DeltaTime, bOpen ? 7.f : 9.f);
	if (EntrySlot && Taken.IsValid())
	{
		const FVector2D S = Geometry.GetLocalSize();
		EntrySlot->SetPosition(FVector2D(ChatBox::Left + UCharacterOverlay::SideInset(S) + (bTeams ? ChatBox::TagWide : 0.f), S.Y - ChatBox::Up - 10.f));
		EntrySlot->SetSize(FVector2D(ChatBox::Wide - (bTeams ? ChatBox::TagWide : 0.f), 20.f));
		Entry->SetRenderOpacity(Shown);
	}
}

// ---------------------------------------------------------------- drawing

int32 UChatBox::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const APlayerController* PC = GetOwningPlayer();
	const UMatchChat* Chat = UMatchChat::Of(PC);
	// Shade and letters first, the line to type in over it
	const int32 L = Layer + 1;
	const UPlayerPurse* Purse = UPlayerPurse::Of(PC);
	if (Chat && FSlateApplication::IsInitialized() && (!PC->bShowMouseCursor || (Purse && Purse->IsMenuOpen())))
	{
		using namespace HudColor;
		using namespace ChatBox;
		Out.PushPixelSnappingMethod(EWidgetPixelSnapping::Disabled);
		FHudPaint P(Geometry, Out, FHudPaint::Plain(11), true);
		auto Thin = [](FLinearColor C, float A) { C.A *= A; return C; };
		const FVector2f S(Geometry.GetLocalSize());
		const float X = ChatBox::Left + UCharacterOverlay::SideInset(FVector2D(S)), EntryY = S.Y - Up;
		const float In = FMath::SmoothStep(0.f, 1.f, Shown);
		const double Now = FPlatformTime::Seconds();
		const FLinearColor Dark(0.f, 0.f, 0.f, 0.30f), None(0.f, 0.f, 0.f, 0.f);
		const float Tag = bTeams ? TagWide : 0.f;

		// ---- the line to type in ----
		if (In > 0.01f)
		{
			P.Alpha = In;
			const float Top = EntryY - 15.f, Foot = EntryY + 14.f;
			P.Quad(L, { FVector2f(0.f, Top), FVector2f(X + Wide + 60.f, Top), FVector2f(0.f, Foot), FVector2f(X + Wide + 60.f, Foot) }, { Thin(Dark, 1.6f), None, Thin(Dark, 1.6f), None });
			const float Refused = 1.f - FMath::Clamp(float(Now - RefusedAt) / 0.6f, 0.f, 1.f);
			const FLinearColor Rule = Thin(FMath::Lerp(Amber, Red, Refused), 0.85f), Tip = Thin(Rule, 0.f);
			const FVector2f At(X, EntryY + 13.f);
			P.Quad(L + 1, { At, At + FVector2f(Wide * In, 0.f), At + FVector2f(0.f, 1.3f), At + FVector2f(Wide * In, 1.3f) }, { Rule, Tip, Rule, Tip });
			if (bTeams)
			{
				const EChatTo To = ToTeam() ? EChatTo::Team : EChatTo::All;
				P.Text(L + 2, FVector2f(X, EntryY), TagOf(To), TagFont(), ToneOf(To), 0.f, 0.5f);
				P.Text(L + 2, FVector2f(X, EntryY + 24.f), ToTeam() ? TEXT("TAB  ALL") : TEXT("TAB  TEAM"), TagFont(), Thin(Muted, 0.7f), 0.f, 0.5f);
			}
		}

		// ---- what was said, the newest at the bottom ----
		float Y = EntryY - 28.f;
		int32 Num = 0;
		for (int32 i = Lines.Num() - 1; i >= 0 && Num < (Shown > 0.f ? MostOpen : MostQuiet); --i, ++Num)
		{
			const FLine& Line = Lines[i];
			const float Age = float(Now - Line.Since);
			const float Quiet = Num < MostQuiet ? 1.f - FMath::SmoothStep(0.f, Leave, float(Age - Stay)) : 0.f;
			P.Alpha = FMath::Max(Quiet, In) * FMath::SmoothStep(0.f, 0.18f, Age);
			const float High = Line.Rows.Num() * RowHigh;
			if (P.Alpha > 0.01f)
			{
				const float Top = Y - High + RowHigh * 0.5f, Foot = Y + RowHigh * 0.5f;
				P.Quad(L, { FVector2f(0.f, Top), FVector2f(X + Wide, Top), FVector2f(0.f, Foot), FVector2f(X + Wide, Foot) }, { Dark, None, Dark, None });
				const float First = Y - (Line.Rows.Num() - 1) * RowHigh;
				if (bTeams || Line.To != EChatTo::All) P.Text(L + 2, FVector2f(X, First), TagOf(Line.To), TagFont(), ToneOf(Line.To), 0.f, 0.5f);
				Write(P, L + 2, FVector2f(X + Tag, First), Line.Name, NameFont(), Line.Tone);
				for (int32 r = 0; r < Line.Rows.Num(); ++r) Write(P, L + 2, FVector2f(X + Tag + (r == 0 ? Line.NameWidth + 10.f : 0.f), First + r * RowHigh), Line.Rows[r], TextFont(), White);
			}
			Y -= High + 2.f;
		}

		// ---- who is talking ----
		P.Alpha = 1.f;
		float Row = EntryY + 40.f;
		int32 Voices = 0;
		for (const AShooterPlayerState* Each : Chat->GetTalking())
		{
			if (++Voices > 3) break;
			const bool bMe = Each == PC->PlayerState.Get();
			VoiceSign::Draw(P, L + 2, FVector2f(X, Row), 11.f, bMe ? Amber : White);
			Write(P, L + 2, FVector2f(X + 18.f, Row), bMe ? FString(TEXT("YOU")) : Each->GetPlayerName().Left(20), NameFont(), bMe ? Amber : White);
			Row += 17.f;
		}
		Out.PopPixelSnappingMethod();
	}
	return Super::NativePaint(Args, Geometry, Culling, Out, L + 3, Style, bEnabled);
}
