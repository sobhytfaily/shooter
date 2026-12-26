#include "DisplaySettings.h"
#include "Containers/Ticker.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Slate/SceneViewport.h"
#include "UpscalingSettings.h"
#include "Widgets/SViewport.h"

namespace ShooterDisplay
{
	// GameUserSettings.ini, next to the engine's own FullscreenMode and ResolutionSize
	static const TCHAR* DisplaySection = TEXT("Shooter.Settings");
	static const TCHAR* ExclusiveSize = TEXT("ExclusiveSize");     // the last one somebody has seen and kept
	static const TCHAR* WindowSize = TEXT("WindowSize");
	static const TCHAR* PictureBefore = TEXT("PictureBefore");     // only there while a new picture waits for its answer
	static constexpr double TrialSeconds = 12.;

	struct FPicture
	{
		EWindowMode::Type Mode = EWindowMode::WindowedFullscreen;
		FIntPoint Size = FIntPoint::ZeroValue;
	};
	static FPicture Before;
	static double TrialEnds = 0.;
	static FTSTicker::FDelegateHandle ChangeTicker;
	static FTSTicker::FDelegateHandle TrialTicker;

	static UGameUserSettings* Settings() { return UGameUserSettings::GetGameUserSettings(); }

	FSimpleMulticastDelegate& OnChanged()
	{
		static FSimpleMulticastDelegate Changed;
		return Changed;
	}

	const TArray<EWindowMode::Type>& GetModes()
	{
		static const TArray<EWindowMode::Type> Modes = { EWindowMode::WindowedFullscreen, EWindowMode::Fullscreen, EWindowMode::Windowed };
		return Modes;
	}

	EWindowMode::Type GetMode() { const UGameUserSettings* S = Settings(); return S ? S->GetFullscreenMode() : EWindowMode::WindowedFullscreen; }
	FIntPoint GetResolution() { const UGameUserSettings* S = Settings(); return S ? S->GetScreenResolution() : FIntPoint::ZeroValue; }

	static FIntPoint ReadSize(const TCHAR* Key)
	{
		FString Text;
		FIntPoint Size = FIntPoint::ZeroValue;
		if (!GConfig || !GConfig->GetString(DisplaySection, Key, Text, GGameUserSettingsIni) || !Size.InitFromString(Text) || Size.X < 640 || Size.Y < 360) return FIntPoint::ZeroValue;
		return Size;
	}
	static void WriteSize(const TCHAR* Key, const FIntPoint& Size)
	{
		if (GConfig && Size.X > 0 && Size.Y > 0) GConfig->SetString(DisplaySection, Key, *Size.ToString(), GGameUserSettingsIni);
	}

	static FIntPoint Desktop()
	{
		const UGameUserSettings* S = Settings();
		const FIntPoint Size = S ? S->GetDesktopResolution() : FIntPoint::ZeroValue;
		return Size.X > 0 && Size.Y > 0 ? Size : GetResolution();
	}
	/** The desktop without the task bar */
	static FIntPoint Room()
	{
		FDisplayMetrics Metrics;
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().GetInitialDisplayMetrics(Metrics);
		const FPlatformRect& Area = Metrics.PrimaryDisplayWorkAreaRect;
		const FIntPoint Size(Area.Right - Area.Left, Area.Bottom - Area.Top);
		return Size.X > 0 && Size.Y > 0 ? Size : Desktop();
	}
	/** A first window: about two thirds of the screen */
	static FIntPoint FirstWindow()
	{
		const FIntPoint Free = Room();
		FIntPoint Best(1280, 720);
		for (const FIntPoint& Size : { FIntPoint(1600, 900), FIntPoint(1920, 1080), FIntPoint(2560, 1440), FIntPoint(3200, 1800) })
		{
			if (Size.X <= Free.X * 0.75f && Size.Y <= Free.Y * 0.75f) Best = Size;
		}
		return Best;
	}

	TArray<FIntPoint> GetResolutions()
	{
		const EWindowMode::Type Mode = GetMode();
		TArray<FIntPoint> Sizes;
		if (Mode == EWindowMode::WindowedFullscreen) { Sizes.Add(Desktop()); return Sizes; }
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
		const bool bWindow = Mode == EWindowMode::Windowed;
		const FIntPoint Most = bWindow ? Room() : Desktop();
		if (bWindow) for (const FIntPoint& Size : { FIntPoint(1280, 720), FIntPoint(1600, 900), FIntPoint(1920, 1080), FIntPoint(2560, 1440) }) Sizes.AddUnique(Size);
		else Sizes.AddUnique(Desktop());
		Sizes.RemoveAll([&](const FIntPoint& Size) { return Size.X < 1280 || Size.Y < 720 || (Most.X > 0 && (Size.X > Most.X || Size.Y > Most.Y)); });
		if (GetResolution().X > 0) Sizes.AddUnique(GetResolution());   // a window pulled to a size of its own
		Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		return Sizes;
	}

	static void CloseTrial()
	{
		if (TrialTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(TrialTicker);
		TrialTicker.Reset();
		TrialEnds = 0.;
		if (GConfig)
		{
			GConfig->RemoveKey(DisplaySection, PictureBefore, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	static void Keep(UGameUserSettings& S)
	{
		if (S.GetFullscreenMode() == EWindowMode::Fullscreen) WriteSize(ExclusiveSize, S.GetScreenResolution());
		else if (S.GetFullscreenMode() == EWindowMode::Windowed) WriteSize(WindowSize, S.GetScreenResolution());
		S.ConfirmVideoMode();
		S.SaveSettings();
	}

	static void Go(const FPicture& Want, bool bAsk);

	static void OpenTrial()
	{
		// Written down first: whoever has to kill the game because the screen stays black gets the old picture at the next start
		if (GConfig)
		{
			GConfig->SetString(DisplaySection, PictureBefore, *FString::Printf(TEXT("%d %s"), (int32)Before.Mode, *Before.Size.ToString()), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		TrialEnds = FPlatformTime::Seconds() + TrialSeconds;
		TrialTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			if (FPlatformTime::Seconds() < TrialEnds) { OnChanged().Broadcast(); return true; }
			TrialTicker.Reset();
			CloseTrial();
			Go(Before, false);
			return false;
		}), 0.5f);
	}

	static void Apply(const FPicture& Want, bool bAsk)
	{
		UGameUserSettings* S = Settings();
		if (S == nullptr) return;
		if (bAsk) OpenTrial();   // before the change, in case that is what goes wrong
		S->SetFullscreenMode(Want.Mode);
		S->SetScreenResolution(Want.Size);
		S->ApplyResolutionSettings(false);
		if (!bAsk) Keep(*S);
		UE_LOG(LogTemp, Log, TEXT("[Display] mode %d, %d x %d%s"), (int32)Want.Mode, Want.Size.X, Want.Size.Y, bAsk ? TEXT(", waits for an answer") : TEXT(""));
		OnChanged().Broadcast();
	}

	static void Go(const FPicture& Want, bool bAsk)
	{
		if (ChangeTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(ChangeTicker);
		ChangeTicker.Reset();
		// Frame generation may not show pictures while the window changes: it stops first, and a few frames later comes the change
		if (!ShooterUpscaling::RestFrameGen(2.f)) { Apply(Want, bAsk); return; }
		ChangeTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Want, bAsk](float)
		{
			const FPicture Now = Want;
			const bool bWillAsk = bAsk;
			ChangeTicker.Reset();
			Apply(Now, bWillAsk);
			return false;
		}), 0.15f);
	}

	static void Change(const FPicture& Want, bool bMayAsk)
	{
		if (Want.Size.X <= 0 || Want.Size.Y <= 0) return;
		// While a question is open, the picture to go back to stays the one from before it
		if (TrialEnds > 0.) CloseTrial();
		else { Before.Mode = GetMode(); Before.Size = GetResolution(); }
		Go(Want, bMayAsk && Want.Mode == EWindowMode::Fullscreen && ReadSize(ExclusiveSize) != Want.Size);
	}

	static FPicture PictureFor(EWindowMode::Type Mode)
	{
		FPicture Want;
		Want.Mode = Mode;
		Want.Size = Mode == EWindowMode::Fullscreen ? ReadSize(ExclusiveSize) : Mode == EWindowMode::Windowed ? ReadSize(WindowSize) : Desktop();
		if (Want.Size.X > 0) return Want;
		Want.Size = Mode == EWindowMode::Windowed ? FirstWindow() : Desktop();
		return Want;
	}

	/** A window keeps the size it was pulled to */
	static void NoteWindow()
	{
		if (GetMode() == EWindowMode::Windowed) WriteSize(WindowSize, GetResolution());
	}

	void SetMode(EWindowMode::Type Mode)
	{
		if (Mode == GetMode())
		{
			// Changed back before the change came
			if (ChangeTicker.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(ChangeTicker);
			ChangeTicker.Reset();
			return;
		}
		NoteWindow();
		Change(PictureFor(Mode), true);
	}

	void SetResolution(const FIntPoint& Size)
	{
		FPicture Want;
		Want.Mode = GetMode();
		Want.Size = Size;
		if (Want.Mode == EWindowMode::WindowedFullscreen || Size == GetResolution()) return;
		Change(Want, true);
	}

	void Toggle()
	{
		const UGameUserSettings* S = Settings();
		if (S == nullptr) return;
		NoteWindow();
		// No question here: the same keys bring the old picture back
		Change(PictureFor(GetMode() == EWindowMode::Windowed ? S->GetPreferredFullscreenMode() : EWindowMode::Windowed), false);
	}

	int32 GetTrialLeft() { return TrialEnds > 0. ? FMath::Max(1, FMath::CeilToInt32(TrialEnds - FPlatformTime::Seconds())) : 0; }

	void KeepPicture()
	{
		if (TrialEnds <= 0.) return;
		CloseTrial();
		if (UGameUserSettings* S = Settings()) Keep(*S);
		OnChanged().Broadcast();
	}

	static void AtStart()
	{
		UGameUserSettings* S = Settings();
		if (S == nullptr || GConfig == nullptr) return;
		FString Text;
		if (GConfig->GetString(DisplaySection, PictureBefore, Text, GGameUserSettingsIni))
		{
			// The game ended before anybody said yes to the new picture
			FPicture Old;
			FString Mode, Size;
			const bool bRead = Text.Split(TEXT(" "), &Mode, &Size) && Old.Size.InitFromString(Size) && Old.Size.X > 0 && Old.Size.Y > 0;
			Old.Mode = EWindowMode::ConvertIntToWindowMode(FCString::Atoi(*Mode));
			CloseTrial();
			Apply(bRead ? Old : PictureFor(EWindowMode::WindowedFullscreen), false);
		}
		// Whoever already plays in exclusive full screen has seen that it works
		else if (S->GetFullscreenMode() == EWindowMode::Fullscreen && ReadSize(ExclusiveSize).X == 0) WriteSize(ExclusiveSize, S->GetScreenResolution());
	}

	/** Before the engine and the menus see them. The engine's own way loses the full screen size when it comes back from a window */
	class FDisplayKeys : public IInputProcessor
	{
	public:
		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleMouseButtonDownEvent(FSlateApplication& Slate, const FPointerEvent&) override { Wake(Slate); return false; }
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& Slate, const FPointerEvent&) override { Wake(Slate); return false; }
		/** Now and then the word that the game is in front gets lost. Buttons then light up under the mouse and cannot be pressed until the window changes */
		static void Wake(FSlateApplication& Slate)
		{
			if (GEngine == nullptr || GEngine->GameViewport == nullptr) return;
			// The picture behind a menu must not keep the mouse for itself, or the click never reaches the menu
			const TSharedPtr<SViewport> View = GEngine->GameViewport->GetGameViewportWidget();
			const APlayerController* PC = GEngine->GameViewport->GetWorld() ? GEngine->GameViewport->GetWorld()->GetFirstPlayerController() : nullptr;
			if (View.IsValid() && View->HasMouseCapture() && PC && PC->ShouldShowMouseCursor())
			{
				UE_LOG(LogTemp, Display, TEXT("[Display] the view had taken the mouse"));
				Slate.ReleaseAllPointerCapture();
			}
			if (Slate.IsActive()) return;
			const TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow();
			const TSharedPtr<FGenericWindow> Native = Window.IsValid() ? Window->GetNativeWindow() : nullptr;
			bool bInFront = Native.IsValid() && Native->IsForegroundWindow();
#if !UE_BUILD_SHIPPING
			bInFront |= FParse::Param(FCommandLine::Get(), TEXT("PretendInFront"));   // for tests out of sight
#endif
			if (!bInFront) return;
			UE_LOG(LogTemp, Display, TEXT("[Display] in front without knowing it"));
			Slate.ProcessApplicationActivationEvent(true);
		}
		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
		{
			const bool bAltEnter = Event.GetKey() == EKeys::Enter && Event.IsAltDown();
			const bool bF11 = Event.GetKey() == EKeys::F11 && !Event.IsAltDown() && !Event.IsControlDown();
			if (!bAltEnter && !bF11) return false;
			if (!Event.IsRepeat()) Toggle();
			return true;
		}
		virtual const TCHAR* GetDebugName() const override { return TEXT("ShooterDisplayKeys"); }
	};
}

void UDisplaySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Not in the editor, whose windows are its own business
	if (GIsEditor || !FApp::CanEverRender() || IsRunningCommandlet() || !FSlateApplication::IsInitialized()) return;
	ShooterDisplay::AtStart();
	Keys = MakeShared<ShooterDisplay::FDisplayKeys>();
	FSlateApplication::Get().RegisterInputPreProcessor(Keys);
}

void UDisplaySubsystem::Deinitialize()
{
	if (Keys.IsValid() && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Keys);
	Keys.Reset();
	Super::Deinitialize();
}
