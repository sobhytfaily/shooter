#include "ShooterBindings.h"
#include "PadNames.h"
#include "Engine/World.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ConfigCacheIni.h"
#include "Shooter/ShooterCharacter.h"

namespace ShooterBindings
{
	static const TCHAR* BindSection = TEXT("Shooter.Bindings");
	static const TCHAR* FlagSection = TEXT("Shooter.Settings");
	static TArray<FInputActionKeyMapping> DefaultActions;
	static TArray<FInputAxisKeyMapping> DefaultAxes;

	const TArray<FBinding>& GetAll()
	{
		static const TArray<FBinding> All = {
			{ TEXT("MoveForward"), 1.f, TEXT("Move Forward"), true, false }, { TEXT("MoveForward"), -1.f, TEXT("Move Back"), true, false },
			{ TEXT("MoveRight"), -1.f, TEXT("Move Left"), true, false }, { TEXT("MoveRight"), 1.f, TEXT("Move Right"), true, false },
			{ TEXT("Jump"), 0.f, TEXT("Jump") }, { TEXT("Sprint"), 0.f, TEXT("Sprint (Hold)") }, { TEXT("SprintToggle"), 0.f, TEXT("Sprint (Toggle)") },
			{ TEXT("Crouch"), 0.f, TEXT("Crouch (Toggle)") }, { TEXT("CrouchHold"), 0.f, TEXT("Crouch (Hold)") },
			{ TEXT("LeanLeft"), 0.f, TEXT("Lean Left") }, { TEXT("LeanRight"), 0.f, TEXT("Lean Right") },   // controller: while aiming
			{ TEXT("Fire"), 0.f, TEXT("Fire") }, { TEXT("Aim"), 0.f, TEXT("Aim") }, { TEXT("Reload"), 0.f, TEXT("Reload") }, { TEXT("FireMode"), 0.f, TEXT("Fire Mode / Other Sight") }, { TEXT("Laser"), 0.f, TEXT("Laser / Flashlight") },
			{ TEXT("Gernade"), 0.f, TEXT("Frag Grenade (Hold To Cook)") }, { TEXT("SmokeGernade"), 0.f, TEXT("Smoke / Flashbang") }, { TEXT("SwapTactical"), 0.f, TEXT("Choose Smoke Or Flash") },
			{ TEXT("Equip"), 0.f, TEXT("Pick Up / Inspect") }, { TEXT("Inspect"), 0.f, TEXT("Inspect"), false, true }, { TEXT("SwapToPrimary"), 0.f, TEXT("Primary Weapon") }, { TEXT("SwapToSecondary"), 0.f, TEXT("Secondary Weapon") }, { TEXT("NextWeapon"), 0.f, TEXT("Next Weapon") }, { TEXT("Knife"), 0.f, TEXT("Knife") }, { TEXT("DropWeapon"), 0.f, TEXT("Drop Weapon") }, { TEXT("Buy"), 0.f, TEXT("Buy (Search And Destroy)") },
			{ TEXT("Ping"), 0.f, TEXT("Ping") }, { TEXT("ChangeFOV"), 0.f, TEXT("First / Third Person") }, { TEXT("Map"), 0.f, TEXT("Big Map") }, { TEXT("Scoreboard"), 0.f, TEXT("Scoreboard") },
			{ TEXT("Talk"), 0.f, TEXT("Talk (Hold)") }, { TEXT("Chat"), 0.f, TEXT("Chat"), true, false }, { TEXT("Quit"), 0.f, TEXT("Menu"), true, false } };
		return All;
	}

	using FPadList = TArray<TPair<FName, FKey>>;
	/** The controller out of the box, as in the big shooters of today. DefaultInput.ini says the same, but this list is the one that counts */
	static const FPadList& PadLayout()
	{
		static const FPadList Layout = {
			{ TEXT("Fire"), EKeys::Gamepad_RightTrigger }, { TEXT("Aim"), EKeys::Gamepad_LeftTrigger },
			{ TEXT("Gernade"), EKeys::Gamepad_RightShoulder }, { TEXT("SmokeGernade"), EKeys::Gamepad_LeftShoulder },
			{ TEXT("Jump"), EKeys::Gamepad_FaceButton_Bottom }, { TEXT("Crouch"), EKeys::Gamepad_FaceButton_Right },
			{ TEXT("Reload"), EKeys::Gamepad_FaceButton_Left }, { TEXT("Equip"), EKeys::Gamepad_FaceButton_Left },          // tap and hold
			{ TEXT("NextWeapon"), EKeys::Gamepad_FaceButton_Top }, { TEXT("Knife"), EKeys::Gamepad_FaceButton_Top },        // tap and hold
			{ TEXT("SprintToggle"), EKeys::Gamepad_LeftThumbstick }, { TEXT("LeanLeft"), EKeys::Gamepad_LeftThumbstick },   // leaning only while aiming
			{ TEXT("Inspect"), EKeys::Gamepad_RightThumbstick }, { TEXT("LeanRight"), EKeys::Gamepad_RightThumbstick },
			{ TEXT("Ping"), EKeys::Gamepad_DPad_Up }, { TEXT("Talk"), EKeys::Gamepad_DPad_Up },                             // tap and hold
			{ TEXT("ChangeFOV"), EKeys::Gamepad_DPad_Down }, { TEXT("Buy"), EKeys::Gamepad_DPad_Down },                          // the shop only while it is open
			{ TEXT("FireMode"), EKeys::Gamepad_DPad_Left }, { TEXT("Laser"), EKeys::Gamepad_DPad_Left },                    // tap and hold
			{ TEXT("SwapTactical"), EKeys::Gamepad_DPad_Right },
			{ TEXT("Map"), EKeys::Gamepad_Special_Left }, { TEXT("Scoreboard"), EKeys::Gamepad_Special_Left },              // tap and hold
			{ TEXT("Quit"), EKeys::Gamepad_Special_Right } };
		return Layout;
	}
	/** What it was up to 0.9.0 */
	static const FPadList& OldPadLayout()
	{
		static const FPadList Layout = {
			{ TEXT("Fire"), EKeys::Gamepad_RightTrigger }, { TEXT("Aim"), EKeys::Gamepad_LeftTrigger },
			{ TEXT("Gernade"), EKeys::Gamepad_RightShoulder }, { TEXT("SmokeGernade"), EKeys::Gamepad_LeftShoulder },
			{ TEXT("Jump"), EKeys::Gamepad_FaceButton_Bottom }, { TEXT("Crouch"), EKeys::Gamepad_FaceButton_Right },
			{ TEXT("Reload"), EKeys::Gamepad_FaceButton_Left }, { TEXT("Equip"), EKeys::Gamepad_FaceButton_Top },
			{ TEXT("SprintToggle"), EKeys::Gamepad_LeftThumbstick }, { TEXT("LeanLeft"), EKeys::Gamepad_LeftThumbstick }, { TEXT("LeanRight"), EKeys::Gamepad_RightThumbstick },
			{ TEXT("FireMode"), EKeys::Gamepad_DPad_Up }, { TEXT("Laser"), EKeys::Gamepad_DPad_Up }, { TEXT("ChangeFOV"), EKeys::Gamepad_DPad_Down },
			{ TEXT("SwapToPrimary"), EKeys::Gamepad_DPad_Left }, { TEXT("SwapToSecondary"), EKeys::Gamepad_DPad_Right },
			{ TEXT("Scoreboard"), EKeys::Gamepad_Special_Left } };
		return Layout;
	}

	static FString SaveName(const FBinding& B, bool bGamepad)
	{
		return B.Name.ToString() + (B.Scale > 0.f ? TEXT("Plus") : B.Scale < 0.f ? TEXT("Minus") : TEXT("")) + (bGamepad ? TEXT(".Pad") : TEXT(".Key"));
	}

	bool IsReserved(const FKey& Key) { return Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right; }

	/** The shop is open for some seconds of a round, and takes its key only then: it may share it with the fire mode, as it does out of the box */
	static bool MayShare(FName A, FName B) { static const FName Buy(TEXT("Buy")), Mode(TEXT("FireMode")); return (A == Buy && B == Mode) || (A == Mode && B == Buy); }

	/** Takes the binding's keys off one device and puts Key there */
	static void Put(UInputSettings* Input, const FBinding& B, bool bGamepad, const FKey& Key)
	{
		// Next Weapon has both directions of the wheel: it only gives up the one somebody else wants
		if (Key.IsValid() && B.Name != TEXT("NextWeapon")) Input->RemoveActionMapping(FInputActionKeyMapping(TEXT("NextWeapon"), Key), false);
		// These came later than some players' own keys: whoever had M, T, Z, 3, N, Enter or the middle mouse button already keeps it. A controller button may be shared
		for (const TCHAR* Later : { TEXT("Map"), TEXT("Laser"), TEXT("Ping"), TEXT("Talk"), TEXT("Chat"), TEXT("Knife"), TEXT("DropWeapon"), TEXT("Buy") })
		{
			if (Key.IsValid() && !bGamepad && B.Name != Later && !MayShare(B.Name, Later)) Input->RemoveActionMapping(FInputActionKeyMapping(Later, Key), false);
		}
		// Talking shares its button with the ping and with nothing else
		if (Key.IsValid() && bGamepad && B.Name != TEXT("Talk") && B.Name != TEXT("Ping")) Input->RemoveActionMapping(FInputActionKeyMapping(TEXT("Talk"), Key), false);
		if (B.Scale == 0.f)
		{
			TArray<FInputActionKeyMapping> Maps;
			Input->GetActionMappingByName(B.Name, Maps);
			for (const FInputActionKeyMapping& M : Maps)
			{
				if (M.Key.IsGamepadKey() == bGamepad && !IsReserved(M.Key)) Input->RemoveActionMapping(M, false);
			}
			if (Key.IsValid()) Input->AddActionMapping(FInputActionKeyMapping(B.Name, Key), false);
			return;
		}
		TArray<FInputAxisKeyMapping> Maps;
		Input->GetAxisMappingByName(B.Name, Maps);
		for (const FInputAxisKeyMapping& M : Maps)
		{
			if (M.Key.IsGamepadKey() == bGamepad && M.Key.IsDigital() && M.Scale * B.Scale > 0.f) Input->RemoveAxisMapping(M, false);
		}
		if (Key.IsValid()) Input->AddAxisMapping(FInputAxisKeyMapping(B.Name, Key, B.Scale), false);
	}

	static void ApplySticks(UInputSettings* Input)
	{
		const bool bSwap = GetFlag(TEXT("SwapSticks"));
		const TPair<FName, FKey> Sticks[] = {
			{ TEXT("MoveForward"), bSwap ? EKeys::Gamepad_RightY : EKeys::Gamepad_LeftY }, { TEXT("MoveRight"), bSwap ? EKeys::Gamepad_RightX : EKeys::Gamepad_LeftX },
			{ TEXT("Turn"), bSwap ? EKeys::Gamepad_LeftX : EKeys::Gamepad_RightX }, { TEXT("LookUp"), bSwap ? EKeys::Gamepad_LeftY : EKeys::Gamepad_RightY } };
		for (const TPair<FName, FKey>& Stick : Sticks)
		{
			TArray<FInputAxisKeyMapping> Maps;
			Input->GetAxisMappingByName(Stick.Key, Maps);
			float Scale = 1.f;
			for (const FInputAxisKeyMapping& M : Maps)
			{
				if (!M.Key.IsGamepadKey() || M.Key.IsDigital()) continue;
				Scale = M.Scale;
				Input->RemoveAxisMapping(M, false);
			}
			Input->AddAxisMapping(FInputAxisKeyMapping(Stick.Key, Stick.Value, Scale), false);
		}
	}

	static void LayOver()
	{
		UInputSettings* Input = UInputSettings::GetInputSettings();
		if (Input == nullptr) return;
		for (const FBinding& B : GetAll())
		{
			for (const bool bPad : { false, true })
			{
				FString Saved;
				if (!GConfig || !GConfig->GetString(BindSection, *SaveName(B, bPad), Saved, GGameUserSettingsIni)) continue;
				const bool bCleared = Saved == TEXT("None");
				const FKey Key = bCleared ? FKey() : FKey(*Saved);
				if (bCleared || Key.IsValid()) Put(Input, B, bPad, Key);
			}
		}
		ApplySticks(Input);
		Input->ForceRebuildKeymaps();
	}

	/** Somebody's own Input.ini from an old version replaces the whole default list: give it the actions that came later */
	static void AddMissing(UInputSettings* Input)
	{
		auto Has = [Input](const TCHAR* Name)
		{
			TArray<FInputActionKeyMapping> Maps;
			Input->GetActionMappingByName(Name, Maps);
			return Maps.ContainsByPredicate([](const FInputActionKeyMapping& M) { return !M.Key.IsGamepadKey(); });
		};
		auto Add = [Input](const TCHAR* Name, const FKey& Key) { Input->AddActionMapping(FInputActionKeyMapping(Name, Key), false); };
		if (!Has(TEXT("FireMode"))) Add(TEXT("FireMode"), EKeys::B);
		if (!Has(TEXT("Laser"))) Add(TEXT("Laser"), EKeys::T);
		if (!Has(TEXT("Map"))) Add(TEXT("Map"), EKeys::M);
		if (!Has(TEXT("Ping"))) Add(TEXT("Ping"), EKeys::MiddleMouseButton);
		if (!Has(TEXT("Talk"))) Add(TEXT("Talk"), EKeys::Z);
		if (!Has(TEXT("Chat"))) Add(TEXT("Chat"), EKeys::Enter);
		if (!Has(TEXT("Knife"))) Add(TEXT("Knife"), EKeys::Three);
		if (!Has(TEXT("DropWeapon"))) Add(TEXT("DropWeapon"), EKeys::N);
		if (!Has(TEXT("Buy"))) Add(TEXT("Buy"), EKeys::B);
		if (!Has(TEXT("CrouchHold"))) Add(TEXT("CrouchHold"), EKeys::C);
		if (!Has(TEXT("NextWeapon"))) { Add(TEXT("NextWeapon"), EKeys::MouseScrollUp); Add(TEXT("NextWeapon"), EKeys::MouseScrollDown); }
		if (!Has(TEXT("LeanLeft")) && !Has(TEXT("LeanRight")))
		{
			const FInputActionKeyMapping OldEquip(TEXT("Equip"), EKeys::E);
			TArray<FInputActionKeyMapping> Equip;
			Input->GetActionMappingByName(TEXT("Equip"), Equip);
			if (Equip.Contains(OldEquip)) { Input->RemoveActionMapping(OldEquip, false); Add(TEXT("Equip"), EKeys::F); }
			Add(TEXT("LeanLeft"), EKeys::Q);
			Add(TEXT("LeanRight"), EKeys::E);
		}
		// The controller's buttons never come from that file: an old one would bring the old layout back
		const TArray<FInputActionKeyMapping> Loaded = Input->GetActionMappings();
		for (const FInputActionKeyMapping& M : Loaded) if (M.Key.IsGamepadKey()) Input->RemoveActionMapping(M, false);
		for (const TPair<FName, FKey>& Button : PadLayout()) Input->AddActionMapping(FInputActionKeyMapping(Button.Key, Button.Value), false);
	}

	/** The controller's layout changed once. Who has buttons of their own keeps the old ones around them, everybody else gets the new layout */
	static void KeepOwnPad()
	{
		static const TCHAR* Known = TEXT("PadLayout");
		int32 Layout = 1;
		if (GConfig == nullptr || (GConfig->GetInt(BindSection, Known, Layout, GGameUserSettingsIni) && Layout >= 2)) return;
		auto Saved = [](const FBinding& B) { FString Key; return GConfig->GetString(BindSection, *SaveName(B, true), Key, GGameUserSettingsIni); };
		if (GetAll().ContainsByPredicate([&](const FBinding& B) { return B.bGamepad && Saved(B); }))
		{
			for (const FBinding& B : GetAll())
			{
				if (!B.bGamepad || Saved(B)) continue;
				const TPair<FName, FKey>* Old = OldPadLayout().FindByPredicate([&](const TPair<FName, FKey>& P) { return P.Key == B.Name; });
				GConfig->SetString(BindSection, *SaveName(B, true), Old ? *Old->Value.ToString() : TEXT("None"), GGameUserSettingsIni);
			}
		}
		GConfig->SetInt(BindSection, Known, 2, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	void Initialize()
	{
		UInputSettings* Input = UInputSettings::GetInputSettings();
		if (Input == nullptr) return;
		if (DefaultActions.Num() == 0)
		{
			AddMissing(Input);
			DefaultActions = Input->GetActionMappings();
			DefaultAxes = Input->GetAxisMappings();
			KeepOwnPad();
		}
		LayOver();
	}

	FKey GetKey(const FBinding& B, bool bGamepad)
	{
		const UInputSettings* Input = UInputSettings::GetInputSettings();
		if (Input == nullptr) return FKey();
		if (B.Scale == 0.f)
		{
			TArray<FInputActionKeyMapping> Maps;
			Input->GetActionMappingByName(B.Name, Maps);
			for (const FInputActionKeyMapping& M : Maps)
			{
				if (M.Key.IsGamepadKey() == bGamepad && !IsReserved(M.Key)) return M.Key;
			}
			return FKey();
		}
		TArray<FInputAxisKeyMapping> Maps;
		Input->GetAxisMappingByName(B.Name, Maps);
		for (const FInputAxisKeyMapping& M : Maps)
		{
			if (M.Key.IsGamepadKey() == bGamepad && M.Key.IsDigital() && M.Scale * B.Scale > 0.f) return M.Key;
		}
		return FKey();
	}

	FKey KeyFor(FName Action, bool bGamepad)
	{
		const FBinding* B = GetAll().FindByPredicate([Action](const FBinding& Other) { return Other.Name == Action && Other.Scale == 0.f; });
		return B ? GetKey(*B, bGamepad) : FKey();
	}

	/** Tapped, held */
	static const TPair<FName, FName>* PairOf(FName Action, bool bGamepad)
	{
		static const TPair<FName, FName> Pairs[] = { { TEXT("Reload"), TEXT("Equip") }, { TEXT("Map"), TEXT("Scoreboard") }, { TEXT("FireMode"), TEXT("Laser") }, { TEXT("Ping"), TEXT("Talk") }, { TEXT("NextWeapon"), TEXT("Knife") } };
		if (!bGamepad) return nullptr;
		for (const TPair<FName, FName>& Pair : Pairs)
		{
			if (Pair.Key != Action && Pair.Value != Action) continue;
			const FKey Key = KeyFor(Pair.Key, true);
			return Key.IsValid() && Key == KeyFor(Pair.Value, true) ? &Pair : nullptr;
		}
		return nullptr;
	}
	bool IsHeld(FName Action, bool bGamepad) { const TPair<FName, FName>* Pair = PairOf(Action, bGamepad); return Pair && Pair->Value == Action; }
	bool IsTapped(FName Action, bool bGamepad) { const TPair<FName, FName>* Pair = PairOf(Action, bGamepad); return Pair && Pair->Key == Action; }

	static void Save(const FBinding& B, bool bGamepad, const FKey& Key)
	{
		if (GConfig) GConfig->SetString(BindSection, *SaveName(B, bGamepad), Key.IsValid() ? *Key.ToString() : TEXT("None"), GGameUserSettingsIni);
	}

	const TCHAR* SetKey(const FBinding& B, bool bGamepad, const FKey& Key)
	{
		UInputSettings* Input = UInputSettings::GetInputSettings();
		if (Input == nullptr || (Key.IsValid() && (IsReserved(Key) || Key.IsGamepadKey() != bGamepad))) return nullptr;
		const FKey Old = GetKey(B, bGamepad);
		if (Old == Key) return nullptr;
		const TCHAR* Traded = nullptr;
		if (Key.IsValid())
		{
			for (const FBinding& Other : GetAll())
			{
				if ((Other.Name == B.Name && Other.Scale == B.Scale) || MayShare(Other.Name, B.Name) || GetKey(Other, bGamepad) != Key) continue;
				Put(Input, Other, bGamepad, Old);
				Save(Other, bGamepad, Old);
				Traded = Other.Label;
			}
		}
		Put(Input, B, bGamepad, Key);
		Save(B, bGamepad, Key);
		Input->ForceRebuildKeymaps();
		if (GConfig) GConfig->Flush(false, GGameUserSettingsIni);
		return Traded;
	}

	void Reset(bool bGamepad)
	{
		UInputSettings* Input = UInputSettings::GetInputSettings();
		if (Input == nullptr || DefaultActions.Num() == 0) return;
		if (GConfig)
		{
			for (const FBinding& B : GetAll()) GConfig->RemoveKey(BindSection, *SaveName(B, bGamepad), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		const TArray<FInputActionKeyMapping> Actions = Input->GetActionMappings();
		const TArray<FInputAxisKeyMapping> Axes = Input->GetAxisMappings();
		for (const FInputActionKeyMapping& M : Actions) Input->RemoveActionMapping(M, false);
		for (const FInputAxisKeyMapping& M : Axes) Input->RemoveAxisMapping(M, false);
		for (const FInputActionKeyMapping& M : DefaultActions) Input->AddActionMapping(M, false);
		for (const FInputAxisKeyMapping& M : DefaultAxes) Input->AddAxisMapping(M, false);
		LayOver();   // the other device keeps its own keys
	}

	FString KeyName(const FKey& Key)
	{
		if (!Key.IsValid()) return TEXT("NOT SET");
		static const TMap<FKey, FString> Short = {
			{ EKeys::LeftMouseButton, TEXT("LMB") }, { EKeys::RightMouseButton, TEXT("RMB") }, { EKeys::MiddleMouseButton, TEXT("MMB") },
			{ EKeys::ThumbMouseButton, TEXT("MOUSE 4") }, { EKeys::ThumbMouseButton2, TEXT("MOUSE 5") },
			{ EKeys::MouseScrollUp, TEXT("WHEEL UP") }, { EKeys::MouseScrollDown, TEXT("WHEEL DOWN") },
			{ EKeys::LeftControl, TEXT("L CTRL") }, { EKeys::RightControl, TEXT("R CTRL") }, { EKeys::LeftShift, TEXT("L SHIFT") }, { EKeys::RightShift, TEXT("R SHIFT") },
			{ EKeys::LeftAlt, TEXT("L ALT") }, { EKeys::RightAlt, TEXT("R ALT") }, { EKeys::SpaceBar, TEXT("SPACE") },
			{ EKeys::Gamepad_FaceButton_Bottom, TEXT("A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("B") }, { EKeys::Gamepad_FaceButton_Left, TEXT("X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Y") },
			{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") }, { EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") },
			{ EKeys::Gamepad_LeftThumbstick, TEXT("L3") }, { EKeys::Gamepad_RightThumbstick, TEXT("R3") },
			{ EKeys::Gamepad_DPad_Up, TEXT("D-PAD UP") }, { EKeys::Gamepad_DPad_Down, TEXT("D-PAD DOWN") }, { EKeys::Gamepad_DPad_Left, TEXT("D-PAD LEFT") }, { EKeys::Gamepad_DPad_Right, TEXT("D-PAD RIGHT") },
			{ EKeys::Gamepad_Special_Left, TEXT("VIEW") }, { EKeys::Gamepad_Special_Right, TEXT("MENU") } };
		if (const TCHAR* Sony = Key.IsGamepadKey() && PadNames::IsPlayStation() ? PadNames::PlayStationName(Key) : nullptr) return Sony;
		if (const FString* Found = Short.Find(Key)) return *Found;
		return Key.GetDisplayName(false).ToString().ToUpper();
	}

	static bool OnPad(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const AShooterCharacter* Char = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		return Char && Char->IsUsingGamepad();
	}

	bool PromptIsHeld(const UObject* WorldContext, FName Action) { return IsHeld(Action, OnPad(WorldContext)); }

	FString PromptFor(const UObject* WorldContext, FName Action)
	{
		const bool bPad = OnPad(WorldContext);
		for (const FBinding& B : GetAll())
		{
			if (B.Name != Action || B.Scale != 0.f) continue;
			const FKey Key = GetKey(B, bPad);
			return KeyName(Key.IsValid() ? Key : GetKey(B, !bPad));
		}
		return FString();
	}

	bool GetFlag(const TCHAR* Key)
	{
		bool bOn = false;
		if (GConfig) GConfig->GetBool(FlagSection, Key, bOn, GGameUserSettingsIni);
		return bOn;
	}

	void SetFlag(const TCHAR* Key, bool bOn)
	{
		if (GConfig)
		{
			GConfig->SetBool(FlagSection, Key, bOn, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		if (UInputSettings* Input = UInputSettings::GetInputSettings())
		{
			ApplySticks(Input);
			Input->ForceRebuildKeymaps();
		}
	}

	float GetValue(const TCHAR* Key, float Default)
	{
		if (GConfig) GConfig->GetFloat(FlagSection, Key, Default, GGameUserSettingsIni);
		return Default;
	}

	void SetValue(const TCHAR* Key, float Value)
	{
		if (GConfig) GConfig->SetFloat(FlagSection, Key, Value, GGameUserSettingsIni);
	}
}
