#include "MainMenuWidget.h"
#include "HudPaint.h"
#include "MenuStage.h"
#include "HostSettings.h"
#include "SettingsWidget.h"
#include "Shooter/Loadout/PacksPage.h"
#include "Shooter/Loadout/WeaponsPage.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GeneralProjectSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Particles/Emitter.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"

namespace MainMenu
{
	constexpr float Left = 120.f;       // everything starts here
	constexpr float ValueAt = 236.f;    // the values of a settings page, right of Left
	constexpr float HomeTop = 0.425f, PageTop = 0.345f;
	const FLinearColor Idle(1.f, 0.97f, 0.92f, 0.62f);
	const FLinearColor Dark(0.006f, 0.006f, 0.009f, 1.f);
	const TCHAR* Skills[] = { TEXT("RECRUIT"), TEXT("REGULAR"), TEXT("VETERAN"), TEXT("ELITE"), TEXT("MIXED") };
	const TCHAR* SkillHints[] = { TEXT("30 % XP"), TEXT("50 % XP"), TEXT("70 % XP"), TEXT("80 % XP"), TEXT("30 to 80 % XP") };

	float Ease(float T) { T = 1.f - FMath::Clamp(T, 0.f, 1.f); return 1.f - T * T * T; }
	FLinearColor With(FLinearColor C, float Share) { C.A *= Share; return C; }
	FSlateFontInfo Face(const TCHAR* Cut, float Size, int32 Spacing)
	{
		FSlateFontInfo F = FCoreStyle::GetDefaultFontStyle(Cut, FMath::Max(1, FMath::RoundToInt(Size)));
		F.LetterSpacing = Spacing;
		F.OutlineSettings.OutlineSize = 0;
		return F;
	}
	EBotMatchMode ModeOf(int32 HostMode)
	{
		const FString Type = FHostSettings::ModeType(HostMode);
		return Type == TEXT("Teams") ? EBotMatchMode::Teams : Type == TEXT("SearchAndDestroy") ? EBotMatchMode::SearchAndDestroy : EBotMatchMode::FreeForAll;
	}
	int32 IndexOf(EBotMatchMode Mode) { return FHostSettings::IndexOf(Mode == EBotMatchMode::Teams ? TEXT("Teams") : Mode == EBotMatchMode::SearchAndDestroy ? TEXT("SearchAndDestroy") : TEXT("FreeForAll")); }
}

// ---------------------------------------------------------------- what there is

TArrayView<const UMainMenuWidget::ELine> UMainMenuWidget::LinesOf(EPage Which)
{
	static const ELine Home[] = { ELine::Play, ELine::Weapons, ELine::Packs, ELine::Settings, ELine::Exit };
	static const ELine Play[] = { ELine::Multiplayer, ELine::PlayBots, ELine::Range, ELine::Back };
	static const ELine Bots[] = { ELine::BotMode, ELine::BotMap, ELine::BotCount, ELine::BotSkill, ELine::BotEven, ELine::BotStart, ELine::Back };
	static const ELine Host[] = { ELine::HostMode, ELine::HostMap, ELine::HostPlayers, ELine::HostAccess, ELine::HostPassword, ELine::HostBots, ELine::HostBotCount, ELine::HostBotSkill, ELine::HostStart, ELine::Back };
	return Which == EPage::Home ? TArrayView<const ELine>(Home) : Which == EPage::Play ? TArrayView<const ELine>(Play) : Which == EPage::Bots ? TArrayView<const ELine>(Bots) : TArrayView<const ELine>(Host);
}

UMainMenuWidget::EKind UMainMenuWidget::KindOf(ELine Line)
{
	switch (Line)
	{
	case ELine::BotEven: case ELine::HostBots: return EKind::Tick;
	case ELine::HostPassword: return EKind::Letters;
	case ELine::BotMode: case ELine::BotMap: case ELine::HostMap: case ELine::BotCount: case ELine::BotSkill: case ELine::HostMode: case ELine::HostPlayers: case ELine::HostAccess: case ELine::HostBotCount: case ELine::HostBotSkill: return EKind::Choice;
	default: return EKind::Action;
	}
}

bool UMainMenuWidget::IsOffered(ELine Line) const
{
	switch (Line)
	{
	case ELine::BotEven: return Bots.Mode != EBotMatchMode::FreeForAll;
	case ELine::HostPassword: return FHostSettings::Get().bPrivate;
	case ELine::HostBotCount: case ELine::HostBotSkill: return FHostSettings::Get().bBots;
	default: return true;
	}
}

FName UMainMenuWidget::TurnMap(EBotMatchMode Mode, FName Map, int32 Step)
{
	const TArray<FName>& Maps = UBotMatchSubsystem::MapsOf(Mode);
	const int32 Count = Maps.Num() + 1, At = (Maps.IndexOfByKey(Map) + 1 + Step + Count) % Count;
	return At == 0 ? FName() : Maps[At - 1];
}

FString UMainMenuWidget::MapHint(EBotMatchMode Mode, FName Map)
{
	const TArray<FName>& Maps = UBotMatchSubsystem::MapsOf(Mode);
	if (const int32 Most = FHostSettings::MostOn(Map.ToString()); !Map.IsNone() && Most > FHostSettings::MaxPlayers) return FString::Printf(TEXT("Up to %d players"), Most);
	if (!Map.IsNone() || Maps.Num() < 2) return TEXT("");
	auto Name = [](FName Of) { FString N = FString(UBotMatchSubsystem::NameOfMap(Of)).ToLower(); for (int32 i = 0; i < N.Len(); ++i) if (i == 0 || N[i - 1] == TEXT(' ')) N[i] = FChar::ToUpper(N[i]); return N; };
	FString All = Name(Maps[0]);
	for (int32 i = 1; i < Maps.Num(); ++i) All += (i + 1 < Maps.Num() ? TEXT(", ") : TEXT(" and ")) + Name(Maps[i]);
	return All + TEXT("");
}

FString UMainMenuWidget::NameOf(ELine Line) const
{
	switch (Line)
	{
	case ELine::Play: return TEXT("PLAY");
	case ELine::PlayBots: return TEXT("PLAY VS BOTS");
	case ELine::Multiplayer: return TEXT("MULTIPLAYER");
	case ELine::Weapons: return TEXT("WEAPONS");
	case ELine::Packs: return TEXT("PACKS");
	case ELine::Range: return TEXT("SHOOTING RANGE");
	case ELine::Settings: return TEXT("SETTINGS");
	case ELine::Exit: return TEXT("EXIT");
	case ELine::BotMode: case ELine::HostMode: return TEXT("MODE");
	case ELine::BotMap: case ELine::HostMap: return TEXT("MAP");
	case ELine::BotCount: case ELine::HostBots: return TEXT("BOTS");
	case ELine::BotSkill: case ELine::HostBotSkill: return TEXT("DIFFICULTY");
	case ELine::BotEven: return TEXT("EVEN TEAMS");
	case ELine::BotStart: return TEXT("START MATCH");
	case ELine::HostPlayers: return TEXT("MAX PLAYERS");
	case ELine::HostAccess: return TEXT("ACCESS");
	case ELine::HostPassword: return TEXT("PASSWORD");
	case ELine::HostBotCount: return TEXT("HOW MANY");
	case ELine::HostStart: return TEXT("CREATE MATCH");
	default: return TEXT("BACK");
	}
}

FString UMainMenuWidget::ValueOf(ELine Line) const
{
	const FHostSettings& Mine = FHostSettings::Get();
	switch (Line)
	{
	case ELine::BotMode: return FHostSettings::ModeName(MainMenu::IndexOf(Bots.Mode));
	case ELine::BotMap: return Bots.MapChoice.IsNone() ? TEXT("ROTATION") : UBotMatchSubsystem::NameOfMap(Bots.MapChoice);
	case ELine::HostMap: return Mine.Map.IsEmpty() ? TEXT("ROTATION") : UBotMatchSubsystem::NameOfMap(FName(*Mine.Map));
	case ELine::BotCount: return FString::FromInt(Bots.BotCount);
	case ELine::BotSkill: return MainMenu::Skills[FMath::Clamp((int32)Bots.Difficulty, 0, 4)];
	case ELine::HostMode: return FHostSettings::ModeName(Mine.Mode);
	case ELine::HostPlayers: return FString::FromInt(Mine.Players);
	case ELine::HostAccess: return Mine.bPrivate ? TEXT("PRIVATE") : TEXT("PUBLIC");
	case ELine::HostPassword: return Mine.Password;
	case ELine::HostBotCount: return FString::FromInt(Mine.Bots);
	case ELine::HostBotSkill: return MainMenu::Skills[Mine.BotSkill];
	default: return FString();
	}
}

FString UMainMenuWidget::HintOf(ELine Line) const
{
	const FHostSettings& Mine = FHostSettings::Get();
	switch (Line)
	{
	case ELine::PlayBots: return TEXT("");
	case ELine::Multiplayer: return TEXT("");
	case ELine::Weapons: return TEXT("");
	case ELine::Packs: return TEXT("");
	case ELine::Range: return TEXT("");
	case ELine::Settings: return TEXT("");
	case ELine::Exit: return TEXT("");
	case ELine::BotMode: return FHostSettings::ModeHint(MainMenu::IndexOf(Bots.Mode));
	case ELine::BotMap: return MapHint(Bots.Mode, Bots.MapChoice);
	case ELine::HostMap: return MapHint(MainMenu::ModeOf(Mine.Mode), FName(*Mine.Map));
	case ELine::BotCount: return TEXT("");
	case ELine::BotSkill: return MainMenu::SkillHints[FMath::Clamp((int32)Bots.Difficulty, 0, 4)];
	case ELine::BotEven: return TEXT("");
	case ELine::HostMode: return FHostSettings::ModeHint(Mine.Mode);
	case ELine::HostPlayers: return TEXT("Bots included");
	case ELine::HostAccess: return Mine.bPrivate ? TEXT("Password needed to join") : TEXT("");
	case ELine::HostPassword: return FString::Printf(TEXT("%d to %d letters or numbers"), FHostSettings::MinPassword, FHostSettings::MaxPassword);
	case ELine::HostBots: return Mine.bBots ? TEXT("They leave when players join") : TEXT("");
	case ELine::HostBotCount: return TEXT("");
	case ELine::HostBotSkill: return MainMenu::SkillHints[Mine.BotSkill];
	default: return FString();
	}
}

// ---------------------------------------------------------------- doing things

void UMainMenuWidget::OpenPage(EPage New)
{
	Page = New;
	Turned = FPlatformTime::Seconds();
	Status.Reset();
	bBusy = false;
	if (const UBotMatchSubsystem* Sub = GetGameInstance()->GetSubsystem<UBotMatchSubsystem>()) Bots = Sub->GetSettings();
	Chosen = LinesOf(Page)[0];
	for (float& Each : Lit) Each = 0.f;
	for (int32 i = 0; i < (int32)ELine::Num; ++i) Open[i] = IsOffered((ELine)i) ? 1.f : 0.f;
}

void UMainMenuWidget::Leave()
{
	if (Page == EPage::Home || IsBusy()) return;
	const bool bHost = Page == EPage::Host, bPlay = Page == EPage::Play;
	OpenPage(bPlay ? EPage::Home : EPage::Play);
	Chosen = bPlay ? ELine::Play : bHost ? ELine::Multiplayer : ELine::PlayBots;
	if (bHost && Menu.IsValid()) Menu->OnCreatePageClosed();
}

void UMainMenuWidget::Move(int32 Step)
{
	const TArrayView<const ELine> Lines = LinesOf(Page);
	int32 At = Lines.IndexOfByKey(Chosen);
	do At = (At + Step + Lines.Num()) % Lines.Num(); while (!IsOffered(Lines[At]));
	Chosen = Lines[At];
}

void UMainMenuWidget::Use(ELine Line, int32 Step)
{
	APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr || !Menu.IsValid() || IsBusy()) return;
	FHostSettings& Mine = FHostSettings::Get();
	UBotMatchSubsystem* Sub = GetGameInstance()->GetSubsystem<UBotMatchSubsystem>();
	auto Turn = [Step](int32 Value, int32 Count) { return (Value + Step + Count) % Count; };
	Status.Reset();
	switch (Line)
	{
	case ELine::Play: OpenPage(EPage::Play); return;
	case ELine::PlayBots: OpenPage(EPage::Bots); return;
	case ELine::Multiplayer: Menu->OpenServerList(); return;
	case ELine::Weapons: Weapons = UWeaponsPage::Open(PC); return;
	case ELine::Packs: Packs = UPacksPage::Open(PC); return;
	case ELine::Range: if (Sub) Sub->StartRange(); return;
	case ELine::Settings: Settings = USettingsWidget::Open(PC); return;
	case ELine::Exit: UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false); return;
	case ELine::Back: Leave(); return;

	case ELine::BotMode:
		do Bots.Mode = (EBotMatchMode)Turn((int32)Bots.Mode, 4); while (!UBotMatchSubsystem::IsModeOffered(Bots.Mode));
		break;
	case ELine::BotMap: Bots.MapChoice = TurnMap(Bots.Mode, Bots.MapChoice, Step); break;
	case ELine::BotCount: Bots.BotCount = FMath::Clamp(Bots.BotCount + Step, UBotMatchSubsystem::MinBots, UBotMatchSubsystem::MostBotsOn(Bots.MapChoice)); break;
	case ELine::BotSkill: Bots.Difficulty = (EBotDifficulty)Turn((int32)Bots.Difficulty, 5); break;
	case ELine::BotEven: Bots.bFillTeams = !Bots.bFillTeams; break;
	case ELine::BotStart: if (Sub) { Sub->SetSettings(Bots); Sub->StartBotMatch(); } return;

	case ELine::HostMode:
		Mine.Mode = Turn(Mine.Mode, FHostSettings::NumModes());
		if (!UBotMatchSubsystem::MapsOf(MainMenu::ModeOf(Mine.Mode)).Contains(FName(*Mine.Map))) Mine.Map.Reset();
		break;
	case ELine::HostMap:
	{
		const FName Map = TurnMap(MainMenu::ModeOf(Mine.Mode), FName(*Mine.Map), Step);
		Mine.Map = Map.IsNone() ? FString() : Map.ToString();
		break;
	}
	case ELine::HostPlayers:
	{
		const bool bAll = Mine.Bots >= Mine.Players - 1;   // bots in every empty place: still so with more places
		Mine.Players = FMath::Clamp(Mine.Players + Step, FHostSettings::MinPlayers, FHostSettings::MostOn(Mine.Map));
		if (bAll) Mine.Bots = Mine.Players - 1;
		break;
	}
	case ELine::HostAccess: Mine.bPrivate = !Mine.bPrivate; break;
	case ELine::HostPassword: return;
	case ELine::HostBots: Mine.bBots = !Mine.bBots; break;
	case ELine::HostBotCount: Mine.Bots += Step; break;
	case ELine::HostBotSkill: Mine.BotSkill = Turn(Mine.BotSkill, 5); break;
	case ELine::HostStart:
		if (Mine.bPrivate && Mine.Password.Len() < FHostSettings::MinPassword)
		{
			Chosen = ELine::HostPassword;
			Status = FString::Printf(TEXT("The password needs at least %d letters or numbers"), FHostSettings::MinPassword);
			return;
		}
		SetBusy(true, TEXT("Creating the match..."));
		Menu->HostFromPanel(FHostSettings::ModeType(Mine.Mode), Mine.Players, Mine.bPrivate ? Mine.Password : FString());
		return;
	default: return;
	}
	if (Page == EPage::Host) Mine.Save();
	else if (Sub) { Sub->SetSettings(Bots); Bots = Sub->GetSettings(); }
}

bool UMainMenuWidget::IsAway() const
{
	return (Menu.IsValid() && Menu->IsListOpen()) || (Weapons.IsValid() && Weapons->IsInViewport()) || (Packs.IsValid() && Packs->IsInViewport()) || (Settings.IsValid() && Settings->IsInViewport());
}

// ---------------------------------------------------------------- hands

const UMainMenuWidget::FPlace* UMainMenuWidget::Under(const TArray<FPlace>& Places, const FVector2f& Screen, const FVector2f& At) const
{
	const float F = Scale(Screen);
	if (At.X < (MainMenu::Left - 60.f) * F || At.X > (MainMenu::Left + 640.f) * F) return nullptr;
	return Places.FindByPredicate([&](const FPlace& Each) { return Each.Here > 0.5f && FMath::Abs(At.Y - Each.Mid) <= Each.Height * 0.5f; });
}

FReply UMainMenuWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2f S(Geometry.GetLocalSize()), At(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	Mouse = FVector2f(FMath::Clamp(At.X / S.X * 2.f - 1.f, -1.f, 1.f), FMath::Clamp(At.Y / S.Y * 2.f - 1.f, -1.f, 1.f));
	const TArray<FPlace> Places = Arrange(S);
	if (const FPlace* Hit = Under(Places, S, At)) Chosen = Hit->Line;
	return FReply::Handled();
}

FReply UMainMenuWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FReply Mine = FReply::Handled().SetUserFocus(TakeWidget(), EFocusCause::Mouse);
	if (Event.GetEffectingButton() == EKeys::RightMouseButton || Event.GetEffectingButton() == EKeys::ThumbMouseButton) { Leave(); return Mine; }
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return Mine;
	const FVector2f S(Geometry.GetLocalSize()), At(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	const TArray<FPlace> Places = Arrange(S);
	if (const FPlace* Hit = Under(Places, S, At))
	{
		Chosen = Hit->Line;
		// The left arrow goes back, everywhere else goes on
		const float Arrow = At.X / Scale(S) - MainMenu::Left - MainMenu::ValueAt;
		Use(Hit->Line, KindOf(Hit->Line) == EKind::Choice && Arrow > -24.f && Arrow < 20.f ? -1 : 1);
	}
	return Mine;
}

FReply UMainMenuWidget::NativeOnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (KindOf(Chosen) == EKind::Choice) Use(Chosen, Event.GetWheelDelta() > 0.f ? 1 : -1);
	return FReply::Handled();
}

FReply UMainMenuWidget::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const FKey Key = Event.GetKey();
	auto Any = [&Key](std::initializer_list<FKey> Keys) { for (const FKey& Each : Keys) if (Key == Each) return true; return false; };
	const bool bTyping = Page == EPage::Host && Chosen == ELine::HostPassword;   // then letters are letters
	if (Any({ EKeys::Up, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }) || (!bTyping && Key == EKeys::W)) Move(-1);
	else if (Any({ EKeys::Down, EKeys::Tab, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }) || (!bTyping && Key == EKeys::S)) Move(1);
	else if (Any({ EKeys::Left, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left }) || (!bTyping && Key == EKeys::A)) { if (KindOf(Chosen) != EKind::Action) Use(Chosen, -1); }
	else if (Any({ EKeys::Right, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right }) || (!bTyping && Key == EKeys::D)) { if (KindOf(Chosen) != EKind::Action) Use(Chosen, 1); }
	else if (Any({ EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom }) || (!bTyping && Key == EKeys::SpaceBar)) { if (!Event.IsRepeat()) { if (bTyping) Move(1); else Use(Chosen, 1); } }
	else if (Any({ EKeys::Escape, EKeys::Gamepad_FaceButton_Right })) Leave();
	else if (Key == EKeys::BackSpace && bTyping) FHostSettings::Get().Password.LeftChopInline(1);
	else return Super::NativeOnKeyDown(Geometry, Event);
	return FReply::Handled();
}

FReply UMainMenuWidget::NativeOnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event)
{
	FString& Password = FHostSettings::Get().Password;
	const TCHAR Letter = FChar::ToUpper(Event.GetCharacter());
	if (Page != EPage::Host || Chosen != ELine::HostPassword || IsBusy() || !FHostSettings::IsPasswordLetter(Letter)) return Super::NativeOnKeyChar(Geometry, Event);
	if (Password.Len() < FHostSettings::MaxPassword) Password.AppendChar(Letter);
	Status.Reset();
	return FReply::Handled();
}

// ---------------------------------------------------------------- the scene

void UMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	Born = Turned = FPlatformTime::Seconds();
	Prepared = UPacksPage::Prepare();
	OpenPage(EPage::Home);
	LeftBecause = AShooterPlayerController::TakeLeaveReason();
	Logo = LoadObject<UTexture2D>(nullptr, TEXT("/Game/BluePrints/HUD/Menu/T_MenuLogo.T_MenuLogo"));
	if (Logo) LogoBrush.SetResourceObject(Logo);

}

void UMainMenuWidget::TurnCamera(float DeltaTime)
{
	APlayerController* PC = GetOwningPlayer();
	if (PC == nullptr || PC->PlayerCameraManager == nullptr) return;
	if (Camera == nullptr)
	{
		// The player may not stand at his place yet
		if (PC->GetPawn() == nullptr && FPlatformTime::Seconds() - Born < 1.0) return;
		FVector At;
		FRotator Look;
		PC->GetPlayerViewPoint(At, Look);
		FVector Shift(200.f, -60.f, 10.f);
		float DustFrom = 5000.f;
		FRotator Turn(4.6f, -20.f, 0.f);   // the soldier in front stands right of the writing
#if !UE_BUILD_SHIPPING
		FString Try;
		if (FParse::Value(FCommandLine::Get(), TEXT("-MenuShift="), Try)) Shift.InitFromString(Try);
		FParse::Value(FCommandLine::Get(), TEXT("-MenuDust="), DustFrom);
		FParse::Value(FCommandLine::Get(), TEXT("-MenuYaw="), Turn.Yaw);
		FParse::Value(FCommandLine::Get(), TEXT("-MenuPitch="), Turn.Pitch);
#endif
		// The scene drowns in glowing dust and in sparks that never end: none close by, and what is left drifts slowly
		for (TActorIterator<AEmitter> It(GetWorld()); It; ++It)
		{
			UParticleSystemComponent* Fx = It->GetParticleSystemComponent();
			if (!Fx || !Fx->Template) continue;
			const FString Name = Fx->Template->GetName();
			const bool bDust = Name.Contains(TEXT("pollen"));
			if (bDust) Fx->CustomTimeDilation = 0.35f;
			const float From = bDust ? DustFrom : Name.Contains(TEXT("Impact")) ? 1700.f : Name.Contains(TEXT("Tracer")) ? 520.f : 0.f;
			if (FVector::Dist2D(It->GetActorLocation(), At) < From && !Name.Contains(TEXT("rocket"))) It->SetActorHiddenInGame(true);
		}
		if (!bStaged) bStaged = AMenuActor::Raise(GetWorld());
		CameraLook = Look + Turn;
		CameraAt = At + FRotator(0.f, Look.Yaw, 0.f).RotateVector(Shift);
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Camera = GetWorld()->SpawnActor<ACameraActor>(CameraAt, CameraLook, Params);
		if (Camera == nullptr) return;
#if !UE_BUILD_SHIPPING
		// A closer look at something: -MenuEye=X=..,Y=..,Z=.. -MenuAt=X=..,Y=..,Z=..
		FVector Eye, Mark;
		if (FParse::Value(FCommandLine::Get(), TEXT("-MenuEye="), Try, false) && Eye.InitFromString(Try) && FParse::Value(FCommandLine::Get(), TEXT("-MenuAt="), Try, false) && Mark.InitFromString(Try))
		{
			CameraAt = Eye;
			CameraLook = (Mark - Eye).Rotation();
		}
#endif
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		AMenuActor::Lens(Camera->GetCameraComponent());
		PC->SetViewTarget(Camera);
	}
	Lean += (Mouse - Lean) * FMath::Clamp(DeltaTime * 2.2f, 0.f, 1.f);
	float Now = float(FPlatformTime::Seconds() - Born);
#if !UE_BUILD_SHIPPING
	// For cleaning the map (docs/maps/clean_menu_map.py): jumps to the ends of its movement with a wider view, then tells who was ever seen
	static const bool bSurvey = FParse::Param(FCommandLine::Get(), TEXT("MenuSurvey"));
	if (bSurvey)
	{
		Lean = FVector2f(FMath::RandBool() ? 1.f : -1.f, FMath::RandBool() ? 1.f : -1.f);
		Camera->GetCameraComponent()->SetFieldOfView(76.f);
		if (Now > 16.f && Now < 1000.f)
		{
			for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			{
				float Screen = -1.f, Any = -1.f;
				It->ForEachComponent<UPrimitiveComponent>(false, [&](const UPrimitiveComponent* Each) { Screen = FMath::Max(Screen, Each->GetLastRenderTimeOnScreen()); Any = FMath::Max(Any, Each->GetLastRenderTime()); });
				UE_LOG(LogTemp, Display, TEXT("[Seen] %d %d %s %s"), Screen > 1.f, Any > 1.f, *It->GetName(), *It->GetClass()->GetName());
			}
			Born -= 100000.0;
		}
		Now = FMath::FRand() * 400.f;
	}
#endif
	const FVector Side = FRotationMatrix(CameraLook).GetScaledAxis(EAxis::Y);
	const FVector Drift = Side * (FMath::Sin(Now * 0.17f) * 9.f + Lean.X * 9.f) + FVector(0.f, 0.f, FMath::Sin(Now * 0.23f) * 3.f - Lean.Y * 4.f);
	const FRotator Sway(FMath::Sin(Now * 0.31f) * 0.18f - Lean.Y * 0.5f, FMath::Sin(Now * 0.19f) * 0.35f + Lean.X * 0.9f, FMath::Sin(Now * 0.13f) * 0.12f);
	Camera->SetActorLocationAndRotation(CameraAt + Drift, CameraLook + Sway);
}

void UMainMenuWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const float Dt = FMath::Min(DeltaTime, 0.05f);
	for (int32 i = 0; i < (int32)ELine::Num; ++i)
	{
		Lit[i] = FMath::FInterpTo(Lit[i], (ELine)i == Chosen ? 1.f : 0.f, Dt, 14.f);
		Open[i] = FMath::FInterpTo(Open[i], IsOffered((ELine)i) ? 1.f : 0.f, Dt, 13.f);
	}
	const bool bAway = IsAway();
	Away = FMath::FInterpTo(Away, bAway ? 1.f : 0.f, Dt, 11.f);
	Wide = FMath::FInterpTo(Wide, Menu.IsValid() && Menu->IsListOpen() ? 1.f : 0.f, Dt, 8.f);
	// Back from another page, or from another window: the keys are ours again
	APlayerController* PC = GetOwningPlayer();
	if (!bAway && PC && !HasUserFocus(PC) && !HasUserFocusedDescendants(PC)) SetUserFocus(PC);
	TurnCamera(Dt);
}

// ---------------------------------------------------------------- the picture

TArray<UMainMenuWidget::FPlace> UMainMenuWidget::Arrange(const FVector2f& Screen) const
{
	const float F = Scale(Screen);
	TArray<FPlace> Places;
	float Y = IsList(Page) ? MainMenu::HomeTop * Screen.Y : MainMenu::PageTop * Screen.Y + 88.f * F;
	const float Less = Page == EPage::Host ? 4.f : 0.f;   // ten lines have to end above the version number
	for (const ELine Line : LinesOf(Page))
	{
		const float Here = Open[(int32)Line];
		const bool bFirstAction = Line == ELine::BotStart || Line == ELine::HostStart;
		if (bFirstAction) Y += 22.f * F;
		const float H = (IsList(Page) ? 76.f : (KindOf(Line) == EKind::Action ? 54.f : 48.f) - Less) * F * Here;
		Places.Add({ Line, Y + H * 0.5f, H, Here });
		Y += H;
	}
	return Places;
}

int32 UMainMenuWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	using namespace MainMenu;
	using namespace HudColor;
	const int32 L = Super::NativePaint(Args, Geometry, Culling, Out, Layer, Style, bEnabled) + 1;
	if ((Weapons.IsValid() && Weapons->HasStage()) || (Packs.IsValid() && Packs->HasStage())) return L;   // the camera is somewhere else
	const FVector2f S(Geometry.GetLocalSize());
	const float F = Scale(S);
	const double Now = FPlatformTime::Seconds();
	const float Life = float(Now - Born), Since = float(Now - Turned);
	const float Shown = 1.f - Away;
	FHudPaint P(Geometry, Out, Face(TEXT("BoldCondensed"), 20.f, 60));

	// Night comes in from the left, where the words are
	P.Alpha = FMath::Max(Shown, Wide);
	P.Fade(L, FVector2f::ZeroVector, FVector2f(S.X * FMath::Lerp(0.58f, 0.68f, Wide), S.Y), Dark, { 0.965f, 0.955f, 0.92f, 0.84f, 0.70f, 0.50f, 0.28f, 0.10f, 0.f });
	P.Alpha = 1.f;
	P.Quad(L, { FVector2f(0.f, S.Y * 0.72f), FVector2f(S.X, S.Y * 0.72f), FVector2f(0.f, S.Y), S }, { With(Dark, 0.f), With(Dark, 0.f), With(Dark, 0.5f), With(Dark, 0.5f) });
	P.Quad(L, { FVector2f::ZeroVector, FVector2f(S.X, 0.f), FVector2f(0.f, S.Y * 0.2f), FVector2f(S.X, S.Y * 0.2f) }, { With(Dark, 0.35f), With(Dark, 0.35f), With(Dark, 0.f), With(Dark, 0.f) });

	if (Shown > 0.01f)
	{
		// The logo as it is
		if (Logo)
		{
			const float In = Ease((Life - 0.35f) / 0.8f);
			P.Alpha = Shown;
			const FVector2f Size = FVector2f(520.f, 520.f * 410.f / 1024.f) * F, At((Left - 16.f) * F, 92.f * F + 10.f * (1.f - In));
			const FLinearColor Glow(1.f, 1.f, 1.f, In);
			const FVector2f UV[] = { FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(0.f, 410.f / 512.f), FVector2f(1.f, 410.f / 512.f) };
			P.Quad(L + 2, { At, At + FVector2f(Size.X, 0.f), At + FVector2f(0.f, Size.Y), At + Size }, { Glow, Glow, Glow, Glow }, &LogoBrush, UV);
		}

		const float X0 = Left * F;
		if (Page != EPage::Home)
		{
			// Whose page this is
			const float In = Ease(Since / 0.3f), Y = PageTop * S.Y;
			P.Alpha = Shown * In;
			P.Text(L + 2, FVector2f(X0 - 14.f * F * (1.f - In), Y), Page == EPage::Play ? TEXT("PLAY") : Page == EPage::Bots ? TEXT("PLAY VS BOTS") : TEXT("CREATE MATCH"), Face(TEXT("BoldCondensed"), 30.f * F, 60), White, 0.f, 0.5f);
			P.Box(L + 2, FVector2f(X0, Y + 36.f * F), FVector2f(44.f * F * In, 2.f * F), Amber);
		}

		const TArray<FPlace> Places = Arrange(S);
		for (int32 i = 0; i < Places.Num(); ++i)
		{
			const FPlace& Each = Places[i];
			if (Each.Here < 0.03f) continue;
			const float T = Lit[(int32)Each.Line];
			// One after the other
			const float In = Page == EPage::Home && Life < 2.5f ? Ease((Life - 0.6f - i * 0.09f) / 0.5f) : Ease((Since - 0.04f - i * 0.03f) / 0.26f);
			const float X = X0 - 18.f * F * (1.f - In), Y = Each.Mid;
			P.Alpha = Shown * In * FMath::Square(Each.Here) * (IsBusy() && Each.Line != Chosen ? 0.35f : 1.f);
			const EKind Kind = KindOf(Each.Line);

			if (Kind == EKind::Action)
			{
				const bool bHome = IsList(Page);
				const float Run = bHome ? 40.f : 28.f, Step = (bHome ? 58.f : 42.f) * T;
				P.Box(L + 2, FVector2f(X, Y - 1.f * F), FVector2f(Run * T, 2.f) * F, Amber);
				const float W = P.Text(L + 3, FVector2f(X + Step * F, Y), NameOf(Each.Line), Face(TEXT("BoldCondensed"), (bHome ? 29.f : 21.f) * F, 70), FMath::Lerp(Idle, White, T), 0.f, 0.5f).X;
				// So many wait to be opened
				if (const int32 Have = Each.Line == ELine::Packs ? GetGameInstance()->GetSubsystem<ULevelSubsystem>()->GetPacks().Have : 0)
					P.Text(L + 3, FVector2f(X + Step * F + W + 14.f * F, Y - 7.f * F), FString::FromInt(Have), Face(TEXT("BoldCondensed"), 15.f * F, 20), Amber, 0.f, 0.5f);
				else if (ULevelSubsystem* Mine = Each.Line == ELine::Packs ? GetGameInstance()->GetSubsystem<ULevelSubsystem>() : nullptr; Mine && Mine->GetPacks().CanBuyAny())   // enough brass for one
					P.Box(L + 3, FVector2f(X + Step * F + W + 12.f * F, Y - 18.f * F), FVector2f(22.f * F), White, &Mine->BrassSign());
				if (bHome && T > 0.02f) P.Text(L + 3, FVector2f(X + Step * F, Y + 31.f * F), HintOf(Each.Line), Face(TEXT("Regular"), 12.f * F, 20), With(FLinearColor(0.82f, 0.80f, 0.77f), T), 0.f, 0.5f);
				continue;
			}

			// LABEL   < VALUE >
			const bool bUnder = Each.Line == ELine::HostPassword || Each.Line == ELine::HostBotCount || Each.Line == ELine::HostBotSkill;   // belongs to the line above
			const float Label = X + ((bUnder ? 22.f : 0.f) + 26.f * T) * F, V = X + ValueAt * F;
			P.Box(L + 2, FVector2f(X + (bUnder ? 22.f : 0.f) * F, Y - 1.f * F), FVector2f(16.f * T, 2.f) * F, Amber);
			P.Text(L + 3, FVector2f(Label, Y), NameOf(Each.Line), Face(TEXT("Regular"), (bUnder ? 11.f : 12.f) * F, 140), FMath::Lerp(Idle, White, T), 0.f, 0.5f);
			const FLinearColor Tone = FMath::Lerp(With(White, 0.85f), White, T);
			const FSlateFontInfo Big = Face(TEXT("BoldCondensed"), 19.f * F, 70);
			if (Kind == EKind::Choice)
			{
				const float W = P.Text(L + 3, FVector2f(V + 24.f * F, Y), ValueOf(Each.Line), Big, Tone, 0.f, 0.5f).X;
				const FLinearColor Mark = FMath::Lerp(FLinearColor(1.f, 1.f, 1.f, 0.28f), Amber, T);
				const float R = 6.f * F, B = V + 24.f * F + W + 20.f * F;
				P.Line(L + 3, { FVector2f(V + R, Y - R), FVector2f(V, Y), FVector2f(V + R, Y + R) }, Mark, 1.8f * F);
				P.Line(L + 3, { FVector2f(B - R, Y - R), FVector2f(B, Y), FVector2f(B - R, Y + R) }, Mark, 1.8f * F);
			}
			else if (Kind == EKind::Tick)
			{
				const bool bOn = Each.Line == ELine::HostBots ? FHostSettings::Get().bBots : Bots.bFillTeams;
				const float B = 21.f * F;
				const FVector2f A(V, Y - B * 0.5f);
				P.Line(L + 3, { A, A + FVector2f(B, 0.f), A + FVector2f(B, B), A + FVector2f(0.f, B), A }, bOn ? Amber : FMath::Lerp(With(White, 0.5f), White, T), 1.6f * F);
				if (bOn)
				{
					P.Box(L + 2, A, FVector2f(B), With(Amber, 0.16f));
					P.Line(L + 4, { A + FVector2f(0.22f, 0.52f) * B, A + FVector2f(0.43f, 0.73f) * B, A + FVector2f(0.80f, 0.28f) * B }, Amber, 2.6f * F);
				}
			}
			else
			{
				const FString& Password = FHostSettings::Get().Password;
				const float W = Password.IsEmpty() ? 0.f : P.Text(L + 3, FVector2f(V, Y), Password, Big, Tone, 0.f, 0.5f).X;
				if (Password.IsEmpty() && T < 0.5f) P.Text(L + 3, FVector2f(V, Y), TEXT("type it here"), Face(TEXT("Regular"), 12.f * F, 20), With(White, 0.4f), 0.f, 0.5f);
				P.Box(L + 3, FVector2f(V, Y + 17.f * F), FVector2f(230.f * F, 1.5f * F), FMath::Lerp(With(White, 0.35f), Amber, T));
				if (T > 0.5f && FMath::Fmod((float)Now, 1.f) < 0.55f) P.Box(L + 3, FVector2f(V + W + 3.f * F, Y - 11.f * F), FVector2f(2.f, 22.f) * F, Amber);
			}
		}

		// What the chosen line means, or what is going on
		if (!IsList(Page) && Places.Num())
		{
			P.Alpha = Shown * Ease((Since - 0.2f) / 0.3f);
			const FVector2f At(X0, Places.Last().Mid + 62.f * F);
			const FString Line = Status.IsEmpty() ? HintOf(Chosen) : Status;
			P.Text(L + 3, At, Line, Face(TEXT("Regular"), 13.f * F, 20), Status.IsEmpty() ? FLinearColor(0.82f, 0.80f, 0.77f) : Amber, 0.f, 0.5f);
		}
		if (Page == EPage::Home && Places.Num() && !LeftBecause.IsEmpty() && Life < 20.f)
		{
			P.Alpha = Shown * Ease((Life - 1.4f) / 0.6f) * (1.f - FMath::SmoothStep(18.5f, 20.f, Life));
			P.Text(L + 3, FVector2f(X0, Places.Last().Mid + 72.f * F), LeftBecause, Face(TEXT("Regular"), 13.f * F, 20), Amber, 0.f, 0.5f);
		}
		P.Alpha = Shown * Ease((Life - 1.2f) / 0.6f);
		P.Text(L + 2, FVector2f(X0, S.Y - 58.f * F), TEXT("v") + GetDefault<UGeneralProjectSettings>()->ProjectVersion, Face(TEXT("Regular"), 10.f * F, 80), FLinearColor(1.f, 1.f, 1.f, 0.4f), 0.f, 0.5f);
	}

	// Out of the dark
	if (Life < 1.1f)
	{
		P.Alpha = 1.f;
		P.Box(L + 8, FVector2f::ZeroVector, S, FLinearColor(0.f, 0.f, 0.f, 1.f - FMath::SmoothStep(0.15f, 1.1f, Life)));
	}
	return L + 9;
}
