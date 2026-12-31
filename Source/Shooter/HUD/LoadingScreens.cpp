// What is seen while the game starts and while levels load.

#include "LoadingScreens.h"
#include "ContentStreaming.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PendingNetGame.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "HudPaint.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MoviePlayer.h"
#include "MultiplayerSessionsSubsystem.h"
#include "PipelineStateCache.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Shooter/ShooterGameMode.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/SLeafWidget.h"

namespace LoadingScreens
{
	const TCHAR* Tips[] =
	{
		TEXT("Lean to peek. You show less of yourself."),
		TEXT("Short bursts stay on target."),
		TEXT("Your own flashbang blinds you too."),
		TEXT("Crouching steadies your aim."),
		TEXT("Roofs and towers have ladders."),
		TEXT("Switching to your pistol is faster than reloading."),
		TEXT("Crouch to keep your footsteps quiet."),
		TEXT("You can't shoot while planting or defusing."),
		TEXT("Health comes back when you stay out of the fight."),
		TEXT("A knife in the back takes one hit."),
		TEXT("You run faster with the knife out."),
		TEXT("Bots can't see through smoke either."),
	};

	/** Every map with its name and its own picture, /Game/HUD/Loading/T_Load_<Picture>; the folder is always cooked (DefaultGame.ini) */
	struct FPlace { const TCHAR* Map; const TCHAR* Title; const TCHAR* Picture; };
	const FPlace Places[] =
	{
		{ TEXT("Airfield"), TEXT("AIRFIELD"), TEXT("Airfield") },
		{ TEXT("LaunchSite"), TEXT("LAUNCH SITE"), TEXT("LaunchSite") },
		{ TEXT("BlackIce"), TEXT("BLACK ICE"), TEXT("BlackIce") },
		{ TEXT("OilTown"), TEXT("OIL TOWN"), TEXT("OilTown") },
		{ TEXT("ShootingRange"), TEXT("SHOOTING RANGE"), TEXT("Range") },
		{ TEXT("Flag"), TEXT("CAPTURE THE FLAG"), TEXT("Flag") },
	};

	class SLoadingScreen : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLoadingScreen) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, const ULoadingScreens* InOwner)
		{
			Owner = InOwner;
			SetCanTick(false);
			ForceVolatile(true);
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920., 1080.); }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 L, const FWidgetStyle& Style, bool bEnabled) const override
		{
			const ULoadingScreens::FLook& Look = Owner->GetLook();
			FHudPaint P(G, Out, Owner->Letters, Owner->Letters.FontObject != nullptr);
			const FVector2f Size(G.GetLocalSize());
			const double Now = FPlatformTime::Seconds();
			const float T = float(Now - Look.Start);
			const float Leaving = Look.Leave > 0. ? FMath::Clamp(float(Now - Look.Leave) / ULoadingScreens::LeaveSeconds, 0.f, 1.f) : 0.f;
			P.Alpha = 1.f - FMath::SmoothStep(0.f, 1.f, Leaving);
			const float U = Size.Y / 1080.f;   // everything grows with the height of the screen
			if (Look.Kind == ELoading::Opening) Opening(P, L, Size, U, T); else Level(P, L, Size, U, T, Look);
			return L + 12;
		}

	private:
		const ULoadingScreens* Owner = nullptr;

		static float Ease(float T, float From, float Length) { return FMath::SmoothStep(0.f, 1.f, (T - From) / Length); }

		/** Fills the screen whatever its shape, coming slowly closer */
		static void Cover(const FHudPaint& P, int32 L, FVector2f Size, const FSlateBrush& Picture, float Zoom, FLinearColor C, FVector2f Shift = FVector2f::ZeroVector)
		{
			const float Scale = FMath::Max(Size.X / 16.f, Size.Y / 9.f) * Zoom;
			const FVector2f Box(16.f * Scale, 9.f * Scale);
			P.Box(L, (Size - Box) * 0.5f + Shift, Box, C, &Picture);
		}
		static void Down(const FHudPaint& P, int32 L, FVector2f Pos, FVector2f Size, float From, float To)
		{
			TArray<FSlateGradientStop> Stops;
			for (int32 i = 0; i <= 4; ++i) Stops.Emplace(FVector2D(0., Size.Y * i / 4.), P.A(FLinearColor(0.012f, 0.006f, 0.014f, FMath::Lerp(From, To, FMath::SmoothStep(0.f, 1.f, i / 4.f)))));
			FSlateDrawElement::MakeGradient(P.Out, L, P.G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), Stops, Orient_Horizontal);
		}
		/** How far it looks: quick at first, never quite there, full once the level is in */
		float Share(float T, float Settle) const
		{
			const ULoadingScreens::FLook& Look = Owner->GetLook();
			const float Guess = 0.9f * (1.f - FMath::Exp(-T / Settle));
			if (Look.Loaded <= 0.) return Guess;
			const float At = 0.9f * (1.f - FMath::Exp(-float(Look.Loaded - Look.Start) / Settle));
			return FMath::Lerp(At, Look.Leave > 0. ? 1.f : 0.97f, Ease(float(FPlatformTime::Seconds() - Look.Loaded), 0.f, 0.8f));
		}
		static void Bar(const FHudPaint& P, int32 L, FVector2f Pos, FVector2f Size, float Full, float T)
		{
			P.Box(L, Pos, Size, FLinearColor(1.f, 1.f, 1.f, 0.14f));
			P.Box(L + 1, Pos, FVector2f(Size.X * Full, Size.Y), HudColor::Amber);
			// A glint runs along, so it never looks stuck
			const float Run = FMath::Frac(T / 1.5f), W = Size.X * 0.16f;
			const float X0 = FMath::Clamp(Run * (Size.X * Full + W) - W, 0.f, Size.X * Full), X1 = FMath::Clamp(Run * (Size.X * Full + W), 0.f, Size.X * Full);
			if (X1 > X0 + 1.f) P.Fade(L + 2, FVector2f(Pos.X + X0, Pos.Y), FVector2f(X1 - X0, Size.Y), FLinearColor(1.f, 0.95f, 0.8f, 0.85f), { 0.f, 1.f, 0.f });
		}

		void Opening(const FHudPaint& P, int32 L, FVector2f Size, float U, float T) const
		{
			P.Box(L, FVector2f::ZeroVector, Size, FLinearColor(0.006f, 0.004f, 0.008f, 1.f));
			const float Out = Ease(T, 2.35f, 0.5f);
			// First the sign alone on black, with the name under its light
			const float Scene = Ease(T, 2.35f, 0.7f);
			if (Scene > 0.f)
			{
				Cover(P, L + 1, Size, Owner->Key, 1.12f - 0.05f * Ease(T, 2.35f, 5.f), FLinearColor(1.f, 1.f, 1.f, Scene), FVector2f(0.f, 8.f * U));
				Down(P, L + 2, FVector2f(0.f, Size.Y * 0.62f), FVector2f(Size.X, Size.Y * 0.38f), 0.f, 0.9f * Scene);
			}
			// The whole lettering and the head lie on one sheet, 1280 x 640
			const FVector2f Sheet = FVector2f(1280.f, 640.f) * U * FMath::Lerp(0.78f, 0.80f, Out);
			const FVector2f Middle = FMath::Lerp(FVector2f(Size.X * 0.5f, Size.Y * 0.47f), FVector2f(Size.X * 0.5f + 360.f * U, Size.Y * 0.62f), Out);
			const float Head = Ease(T, 0.25f, 0.8f), Name = Ease(T, 0.95f, 0.6f);
			const float Glow = Head * (0.55f + 0.1f * FMath::Sin(T * 2.2f)) * (1.f - Scene);
			if (Glow > 0.f) P.Fade(L + 3, FVector2f(Size.X * 0.12f, Middle.Y + 225.f * U), FVector2f(Size.X * 0.76f, FMath::Max(2.f, 2.f * U)), HudColor::Amber * FLinearColor(1.f, 1.f, 1.f, Glow * Name), { 0.f, 1.f, 0.f });
			const FVector2f Grown = Sheet * (1.14f - 0.14f * Head);
			// Before the name comes, the head stands in the middle
			const float Aside = 370.f * U * (1.f - Ease(T, 0.8f, 0.65f));
			P.Box(L + 4, Middle - Grown * 0.5f - FVector2f(Aside, 0.f), Grown, FLinearColor(1.f, 1.f, 1.f, Head), &Owner->Emblem);
			P.Box(L + 5, Middle - Sheet * 0.5f + FVector2f(46.f * U * (1.f - Name), 0.f), Sheet, FLinearColor(1.f, 1.f, 1.f, Name), &Owner->Text);
			// The scene opens with the light of a muzzle flash
			const float Flash = T > 2.35f ? FMath::Exp(-(T - 2.35f) * 6.f) : 0.f;
			if (Flash > 0.01f) P.Box(L + 6, FVector2f::ZeroVector, Size, FLinearColor(1.f, 0.72f, 0.38f, 0.55f * Flash));
			if (Scene > 0.f)
			{
				FHudPaint In(P);
				In.Alpha = P.Alpha * Scene;
				const FVector2f At(Size.X * 0.5f + 60.f * U, Size.Y * 0.885f);
				Bar(In, L + 7, At, FVector2f(600.f * U, 4.f * U), Share(T, 3.2f), T);
				In.Text(L + 7, At + FVector2f(0.f, 16.f * U), TEXT("GETTING READY"), In.Font(FMath::RoundToInt(13.f * U), false), HudColor::Muted);
			}
		}

		void Level(const FHudPaint& P, int32 L, FVector2f Size, float U, float T, const ULoadingScreens::FLook& Look) const
		{
			P.Box(L, FVector2f::ZeroVector, Size, FLinearColor(0.006f, 0.004f, 0.008f, 1.f));
			const float In = Ease(T, 0.f, 0.35f);
			const FSlateBrush& Picture = Owner->Picture.GetResourceObject() ? Owner->Picture : Owner->Key;
			Cover(P, L + 1, Size, Picture, 1.03f + 0.06f * (1.f - FMath::Exp(-T / 14.f)), FLinearColor(0.94f, 0.93f, 0.95f, In));
			Down(P, L + 2, FVector2f(0.f, Size.Y * 0.62f), FVector2f(Size.X, Size.Y * 0.38f), 0.f, 0.86f);
			P.Fade(L + 3, FVector2f::ZeroVector, FVector2f(Size.X * 0.6f, Size.Y), FLinearColor(0.012f, 0.006f, 0.014f, 0.60f), { 1.f, 0.45f, 0.f });

			const float X = 96.f * U, Slide = (1.f - Ease(T, 0.1f, 0.5f)) * -40.f * U;
			FHudPaint W(P);
			W.Alpha = P.Alpha * Ease(T, 0.1f, 0.5f);
			const float Y = Size.Y - 300.f * U;
			W.Panel(L + 4, FVector2f(X + Slide, Y + 4.f * U), FVector2f(7.f * U, 100.f * U), HudColor::Amber);
			W.Text(L + 5, FVector2f(X + Slide + 30.f * U, Y), Look.Title, W.Font(FMath::RoundToInt(46.f * U), false), HudColor::White);
			W.Text(L + 5, FVector2f(X + Slide + 30.f * U, Y + 78.f * U), Look.Line, FHudPaint::Plain(FMath::RoundToInt(17.f * U), false), FLinearColor(0.86f, 0.83f, 0.80f, 1.f));

			// A new tip now and then
			const float Each = 6.f, Turn = T / Each, Beat = FMath::Frac(Turn) * Each;
			FHudPaint Hint(P);
			Hint.Alpha = P.Alpha * Ease(T, 0.4f, 0.5f) * FMath::Min(Ease(Beat, 0.f, 0.35f), 1.f - Ease(Beat, Each - 0.35f, 0.35f));
			const float TipY = Size.Y - 128.f * U;
			Hint.Text(L + 5, FVector2f(X, TipY), TEXT("TIP"), Hint.Font(FMath::RoundToInt(13.f * U), false), HudColor::Amber);
			Hint.Text(L + 5, FVector2f(X + 62.f * U, TipY - 4.f * U), Tips[(Look.Tip + FMath::FloorToInt32(Turn)) % UE_ARRAY_COUNT(Tips)], FHudPaint::Plain(FMath::RoundToInt(15.f * U), false), HudColor::White);

			Bar(P, L + 6, FVector2f(X, Size.Y - 76.f * U), FVector2f(Size.X - 2.f * X, 4.f * U), Share(T, 2.6f), T);
			// The whole sign, small in the corner
			const FVector2f Sheet = FVector2f(1280.f, 640.f) * U * 0.22f;
			W.Box(L + 6, FVector2f(Size.X - X * 0.6f - Sheet.X, 34.f * U), Sheet, FLinearColor::White, &Owner->Text);
			W.Box(L + 6, FVector2f(Size.X - X * 0.6f - Sheet.X, 34.f * U), Sheet, FLinearColor(1.f, 1.f, 1.f, 0.9f + 0.1f * FMath::Sin(T * 2.5f)), &Owner->Emblem);
		}
	};
}

/** Any key or button ends the opening early, and is not passed on to the menu behind it */
class FLoadingKeys : public IInputProcessor
{
public:
	explicit FLoadingKeys(ULoadingScreens* InOwner) : Owner(InOwner) {}
	virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override { return Press(); }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent&) override { return Press(); }

private:
	bool Press()
	{
		ULoadingScreens* Screens = Owner.Get();
		if (Screens == nullptr || !Screens->IsShowing() || Screens->Look.Kind != ELoading::Opening || Screens->Look.Leave > 0.) return false;
		Screens->bSkip = true;
		return true;
	}
	TWeakObjectPtr<ULoadingScreens> Owner;
};

ULoadingScreens::ULoadingScreens()
{
	auto Find = [](const TCHAR* Name) { ConstructorHelpers::FObjectFinder<UTexture2D> Found(*FString::Printf(TEXT("/Game/HUD/Loading/%s"), Name)); return Found.Object; };
	KeyArt = Find(TEXT("T_Load_Key"));
	LogoText = Find(TEXT("T_Load_Text"));
	LogoEmblem = Find(TEXT("T_Load_Emblem"));
	static ConstructorHelpers::FObjectFinder<UObject> Face(TEXT("/Game/Fonts/SpaceMission-rgyw9_Font"));
	Font = Face.Object;
}

static void UseTexture(FSlateBrush& Brush, UTexture2D* Texture)
{
	Brush.SetResourceObject(Texture);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	if (Texture) Brush.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
}

void ULoadingScreens::TakePicture(const FString& Name)
{
	const FString Path = FString::Printf(TEXT("/Game/HUD/Loading/T_Load_%s.T_Load_%s"), *Name, *Name);
	if (!Photo || Photo->GetPathName() != Path) Photo = Name.IsEmpty() ? nullptr : LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UseTexture(Picture, Photo);   // none: the picture of the opening
}

void ULoadingScreens::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Not in the editor, where maps open in a window of their own, and not while filming tests that start in the middle of things
	if (GIsEditor || IsRunningDedicatedServer() || IsRunningCommandlet() || !FSlateApplication::IsInitialized()) return;
	if (FCString::Strifind(FCommandLine::Get(), TEXT("-Playtest=")) && !FParse::Param(FCommandLine::Get(), TEXT("PlaytestLoading"))) return;

	UseTexture(Key, KeyArt);
	UseTexture(Text, LogoText);
	UseTexture(Emblem, LogoEmblem);
	if (Font) Letters = FSlateFontInfo(Font.Get(), 20);
	FHudPaint::Blank();   // made here: not possible while the loading thread draws

	FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &ULoadingScreens::OnPreLoadMap);
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ULoadingScreens::OnPostLoadMap);
	FWorldDelegates::OnSeamlessTravelStart.AddUObject(this, &ULoadingScreens::OnSeamlessTravel);
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ULoadingScreens::Tick));
	Keys = MakeShared<FLoadingKeys>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(Keys, 0);
}

void ULoadingScreens::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.RemoveAll(this);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	FWorldDelegates::OnSeamlessTravelStart.RemoveAll(this);
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	if (Keys.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Keys);
	HideOverlay();
	Super::Deinitialize();
}

void ULoadingScreens::Begin(const FString& Map, const FString& Options)
{
	const FString Name = FPackageName::GetShortName(Map);
	const bool bMenu = Name.Contains(TEXT("StartGame")), bLobby = Name.Contains(TEXT("Lobby"));
	Look = FLook();
	Look.Start = FPlatformTime::Seconds();
	Look.Kind = !bOpened && bMenu ? ELoading::Opening : bMenu || bLobby ? ELoading::Menu : ELoading::Match;
	bOpened |= bMenu;
	bSkip = false;
	Look.Tip = FMath::RandHelper(UE_ARRAY_COUNT(LoadingScreens::Tips));

	// The rules: from the address, the own bot match or the session this machine is in
	FString Mode = Options;
	const UBotMatchSubsystem* Bots = GetGameInstance()->GetSubsystem<UBotMatchSubsystem>();
	const UMultiplayerSessionsSubsystem* Sessions = GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>();
	if (Mode.IsEmpty() && Bots && Bots->IsStartingOrInBotMatch()) Mode = UEnum::GetValueAsString(Bots->GetSettings().Mode);
	else if (Mode.IsEmpty() && Sessions && GetGameInstance()->GetWorld() && GetGameInstance()->GetWorld()->GetNetMode() == NM_ListenServer) Mode = Sessions->DesiredMatchType;
	// Along with the host, or on to the next match: the rules stay the ones of the match that ends
	if (Mode.IsEmpty() && !bMenu && !bLobby)
	{
		const UWorld* World = GetGameInstance()->GetWorld();
		const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
		if (GS && GS->GameModeClass && GS->GameModeClass->IsChildOf(AShooterGameMode::StaticClass())) Mode = GS->GameModeClass->GetName();
	}
	// The map gives the name and the picture, the rules stand below
	const LoadingScreens::FPlace* Place = nullptr;
	for (const LoadingScreens::FPlace& Each : LoadingScreens::Places) if (Place == nullptr && Name.Contains(Each.Map)) Place = &Each;
	TakePicture(Place ? Place->Picture : bMenu || bLobby ? TEXT("Menu") : TEXT(""));
	if (bMenu) { Look.Title = TEXT("BACK TO BASE"); return; }
	if (bLobby) { Look.Title = TEXT("GATHERING"); return; }
	const bool bRange = Name.Contains(TEXT("ShootingRange")), bFlag = Mode.Contains(TEXT("Flag")) || Mode.Contains(TEXT("CTF")) || Name.Contains(TEXT("Flag"));
	FString Rules, Goal;
	if (bRange) {}   // before the modes: the rules may still name the last bot match
	else if (Mode.Contains(TEXT("Search")) || Name.Contains(TEXT("OilTown"))) { Rules = TEXT("Search and Destroy"); Goal = TEXT("First to 12. One life per round"); }
	else if (bFlag) { Rules = TEXT("Capture the Flag"); Goal = TEXT("Steal the enemy flag and bring it home"); }
	else if (Mode.Contains(TEXT("Teams")) || Name.Contains(TEXT("Teams"))) { Rules = TEXT("Team Deathmatch"); Goal = TEXT("Most kills wins"); }
	else if (!Mode.IsEmpty() || Place == nullptr) { Rules = TEXT("Free for All"); Goal = TEXT("Most kills wins"); }
	// Along from the lobby the mode is not known yet: then only the map
	Look.Title = Place ? FString(Place->Title) : Rules.ToUpper();
	Look.Line = Place == nullptr || bFlag || Rules.IsEmpty() ? Goal : Rules + TEXT(".  ") + Goal;
}

void ULoadingScreens::OnPreLoadMap(const FString& Map)
{
	// A client that joins knows the rules from the host's address
	FString Options;
	if (const FWorldContext* Context = GetGameInstance()->GetWorldContext(); Context && Context->PendingNetGame) Options = Context->PendingNetGame->URL.ToString();
	Begin(Map, Options.Contains(TEXT("game=")) ? Options : FString());
	HideOverlay();
	if (IGameMoviePlayer* Player = GetMoviePlayer(); Player && IsMoviePlayerEnabled())
	{
		FLoadingScreenAttributes Screen;
		Screen.WidgetLoadingScreen = SNew(LoadingScreens::SLoadingScreen, this);
		Screen.bAutoCompleteWhenLoadingCompletes = true;
		Screen.bMoviesAreSkippable = false;
		Screen.MinimumLoadingScreenDisplayTime = 0.f;
		Player->SetupLoadingScreen(Screen);
	}
}

void ULoadingScreens::OnSeamlessTravel(UWorld* World, const FString& Map)
{
	if (World == nullptr || World->GetGameInstance() != GetGameInstance()) return;
	Begin(Map, FString());
	ShowOverlay();
}

void ULoadingScreens::OnPostLoadMap(UWorld* World)
{
	if (World == nullptr || World->GetGameInstance() != GetGameInstance() || World->GetName().Contains(TEXT("Transition"))) return;
	Look.Loaded = FPlatformTime::Seconds();
	ShowOverlay();
}

bool ULoadingScreens::IsReady() const
{
	const double Now = FPlatformTime::Seconds(), Since = Now - Look.Loaded;
	if (Look.Loaded <= 0.) return false;
#if !UE_BUILD_SHIPPING
	// -LoadingHold=5: stays that long, for looking at it
	if (float Hold = 0.f; FParse::Value(FCommandLine::Get(), TEXT("-LoadingHold="), Hold) && Since < Hold) return false;
#endif
	if (Look.Kind == ELoading::Opening && !bSkip && Now - Look.Start < OpeningSeconds) return false;
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Player = World && World->HasBegunPlay() && World->GetGameState() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	if (Player == nullptr || Since < 0.6) return Since > 20.;
	// The pictures on the walls and the shaders should be there too, within reason
	if (Since > (Look.Kind == ELoading::Match ? 7. : 3.)) return true;
	return PipelineStateCache::NumActivePrecacheRequests() == 0 && IStreamingManager::Get().GetNumWantingResources() < 8;
}

bool ULoadingScreens::Tick(float)
{
	if (!Overlay.IsValid()) return true;
	const double Now = FPlatformTime::Seconds();
	if (Look.Leave <= 0.)
	{
		if (IsReady())
		{
			Look.Leave = Now;
			UE_LOG(LogTemp, Log, TEXT("[Loading] %s: level %.1f s, open after %.1f s"), *Look.Title, Look.Loaded - Look.Start, Now - Look.Start);
		}
		// A journey that never arrived: the host is gone or the level is missing
		else if (Look.Loaded <= 0. && Now - Look.Start > 60.) Look.Leave = Now;
	}
	else if (Now - Look.Leave > LeaveSeconds) HideOverlay();
	return true;
}

bool ULoadingScreens::IsCovering(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	const ULoadingScreens* Screens = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<ULoadingScreens>() : nullptr;
	return Screens && Screens->IsShowing() && Screens->Look.Leave <= 0.;
}

void ULoadingScreens::ShowOverlay()
{
	UGameViewportClient* View = GetGameInstance()->GetGameViewportClient();
	if (View == nullptr) return;
	if (Overlay.IsValid()) View->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	Overlay = SNew(LoadingScreens::SLoadingScreen, this).Visibility(EVisibility::HitTestInvisible);
	View->AddViewportWidgetContent(Overlay.ToSharedRef(), 10000);
}

void ULoadingScreens::HideOverlay()
{
	if (!Overlay.IsValid()) return;
	if (UGameViewportClient* View = GetGameInstance() ? GetGameInstance()->GetGameViewportClient() : nullptr) View->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	Overlay.Reset();
}
