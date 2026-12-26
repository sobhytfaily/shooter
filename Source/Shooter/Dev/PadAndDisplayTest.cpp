// Console commands for the hidden test matches ("con Shooter.Test...." in a playtest script): what the controller's buttons did,
// the window settings, and frame generation at rest. Not in the shipping build.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Blueprint/UserWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/HUD/DisplaySettings.h"
#include "Shooter/HUD/MatchBoardWidget.h"
#include "Shooter/HUD/ReturnToMainMenu.h"
#include "Shooter/HUD/SettingsWidget.h"
#include "Shooter/HUD/UpscalingSettings.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "UObject/UObjectIterator.h"

namespace PadDisplayTest
{
	template <class T> static T* Shown(UWorld* World)
	{
		for (TObjectIterator<T> It; It; ++It) if (It->GetWorld() == World && It->IsInViewport()) return *It;
		return nullptr;
	}

	static void State(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		UCombatComponent* Combat = Me ? Me->GetCombatComponent() : nullptr;
		if (Combat == nullptr) { UE_LOG(LogTemp, Display, TEXT("[PAD] %s: no body"), *FString::Join(Args, TEXT(" "))); return; }
		AWeapon* Gun = Me->GetEqiuppedWeapon();
		const ABomb* Bomb = ABomb::Get(World);
		UE_LOG(LogTemp, Display, TEXT("[PAD] %-26s sprint=%d crouch=%d slide=%d speed=%.0f air=%.0f aim=%d lean=%.2f inspect=%d first=%d gun=%s ammo=%d reload=%d state=%d frag=%d flash=%d offered=%s laser=%d bomb=%d board=%d menu=%d prompt[Equip]=%s%s"),
			*FString::Join(Args, TEXT(" ")), Me->IsSprinting(), Me->bIsCrouched, Me->IsSliding(), Me->GetVelocity().Size2D(), Me->GetVelocity().Z, Me->IsAiming(), Me->GetLeanAlpha(), Me->IsInspecting(), Me->IsInFirstPersonView(),
			*GetNameSafe(Gun), Gun ? Gun->GetAmmo() : -1, Combat->bLocallyReloading, (int32)Me->GetCombatState(), Combat->IsHoldingGrenade(), Combat->HasFlash(), *GetNameSafe(Me->GetOverlappingWeapon()), Combat->IsLaserOn(),
			Me->IsUsingBomb(), Shown<UMatchBoardWidget>(World) != nullptr, Shown<UReturnToMainMenu>(World) != nullptr, *ShooterBindings::PromptFor(PC, TEXT("Equip")), ShooterBindings::PromptIsHeld(PC, TEXT("Equip")) ? TEXT(" (held)") : TEXT(""));
	}

	static void Keys()
	{
		for (const ShooterBindings::FBinding& B : ShooterBindings::GetAll())
		{
			if (B.Scale != 0.f) continue;
			const FKey Pad = ShooterBindings::GetKey(B, true), Key = ShooterBindings::GetKey(B, false);
			UE_LOG(LogTemp, Display, TEXT("[KEYS] %-16s pad %-12s%-5s keyboard %s"), *B.Name.ToString(), Pad.IsValid() ? *ShooterBindings::KeyName(Pad) : TEXT("-"),
				ShooterBindings::IsHeld(B.Name, true) ? TEXT("hold") : ShooterBindings::IsTapped(B.Name, true) ? TEXT("tap") : TEXT(""), Key.IsValid() ? *ShooterBindings::KeyName(Key) : TEXT("-"));
		}
	}

	static int32 Number(const TCHAR* Name)
	{
		const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		return V ? V->GetInt() : -1;
	}

	/** display [mode 0-2 | size x y | keep | toggle]: like the settings page, then what is set and saved */
	static void Display(const TArray<FString>& Args)
	{
		const FString What = Args.Num() ? Args[0] : FString();
		if (What == TEXT("mode") && Args.Num() > 1) ShooterDisplay::SetMode(ShooterDisplay::GetModes()[FMath::Clamp(FCString::Atoi(*Args[1]), 0, 2)]);
		if (What == TEXT("size") && Args.Num() > 2) ShooterDisplay::SetResolution(FIntPoint(FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2])));
		if (What == TEXT("keep")) ShooterDisplay::KeepPicture();
		if (What == TEXT("toggle"))
		{
			// The real way, through the key
			const FModifierKeysState Alt(false, false, false, false, true, false, false, false, false);
			FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::Enter, Alt, 0, false, 0, 0));
			FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::Enter, Alt, 0, false, 0, 0));
		}
		FString Exclusive, Window, Before;
		GConfig->GetString(TEXT("Shooter.Settings"), TEXT("ExclusiveSize"), Exclusive, GGameUserSettingsIni);
		GConfig->GetString(TEXT("Shooter.Settings"), TEXT("WindowSize"), Window, GGameUserSettingsIni);
		GConfig->GetString(TEXT("Shooter.Settings"), TEXT("PictureBefore"), Before, GGameUserSettingsIni);
		UE_LOG(LogTemp, Display, TEXT("[DISP] %-16s mode=%d size=%s picture=%dx%d/%d question=%d saved exclusive[%s] window[%s] before[%s] choices=%d"), *FString::Join(Args, TEXT(" ")), (int32)ShooterDisplay::GetMode(),
			*ShooterDisplay::GetResolution().ToString(), GSystemResolution.ResX, GSystemResolution.ResY, (int32)GSystemResolution.WindowMode, ShooterDisplay::GetTrialLeft(), *Exclusive, *Window, *Before, ShooterDisplay::GetResolutions().Num());
	}

	static void FrameGen(const TArray<FString>& Args)
	{
		UE_LOG(LogTemp, Display, TEXT("[FG] %-16s wanted=%d possible nvidia=%d amd=%d | on nvidia=%d amd=%d | active=%d errors=%d"), *FString::Join(Args, TEXT(" ")), ShooterUpscaling::GetSavedFrameGen(), ShooterUpscaling::IsFrameGenAvailable(), ShooterUpscaling::IsFSRFrameGenAvailable(),
			Number(TEXT("r.Streamline.DLSSG.Enable")), Number(TEXT("r.FidelityFX.FI.Enabled")), FSlateApplication::Get().IsActive(), Number(TEXT("r.Streamline.DLSSG.PresentErrors")));
	}

	/** Opens the pause menu's settings on a tab */
	static void Page(const TArray<FString>& Args, UWorld* World)
	{
		for (TObjectIterator<USettingsWidget> It; It; ++It) if (It->GetWorld() == World && Args.Num()) It->ShowTab(FCString::Atoi(*Args[0]));
	}

	static FAutoConsoleCommandWithWorldAndArgs StateCommand(TEXT("Shooter.Test.Pad"), TEXT("What the player is doing"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&State));
	static FAutoConsoleCommandWithWorldAndArgs PageCommand(TEXT("Shooter.Test.Page"), TEXT("Settings tab 0-4"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Page));
	static FAutoConsoleCommand KeysCommand(TEXT("Shooter.Test.Keys"), TEXT("All bindings"), FConsoleCommandDelegate::CreateStatic(&Keys));
	static FAutoConsoleCommand DisplayCommand(TEXT("Shooter.Test.Display"), TEXT("mode 0-2 | size x y | keep | toggle"), FConsoleCommandWithArgsDelegate::CreateStatic(&Display));
	static FAutoConsoleCommand FrameGenCommand(TEXT("Shooter.Test.FrameGen"), TEXT("Frame generation, wanted and running"), FConsoleCommandWithArgsDelegate::CreateStatic(&FrameGen));
	static FAutoConsoleCommand FocusCommand(TEXT("Shooter.Test.Focus"), TEXT("0 = another window comes to the front, 1 = back"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		FSlateApplication::Get().ProcessApplicationActivationEvent(Args.Num() && Args[0] != TEXT("0"));
	}));
}
#endif
