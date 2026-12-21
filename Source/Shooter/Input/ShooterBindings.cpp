#include "ShooterBindings.h"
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
			{ TEXT("Fire"), 0.f, TEXT("Fire") }, { TEXT("Aim"), 0.f, TEXT("Aim") }, { TEXT("Reload"), 0.f, TEXT("Reload") }, { TEXT("FireMode"), 0.f, TEXT("Fire Mode (Rifles)") },
			{ TEXT("Gernade"), 0.f, TEXT("Frag Grenade (Hold To Cook)") }, { TEXT("SmokeGernade"), 0.f, TEXT("Smoke / Flashbang") }, { TEXT("SwapTactical"), 0.f, TEXT("Choose Smoke Or Flash") },
			{ TEXT("Equip"), 0.f, TEXT("Pick Up") }, { TEXT("SwapToPrimary"), 0.f, TEXT("Primary Weapon") }, { TEXT("SwapToSecondary"), 0.f, TEXT("Secondary Weapon") }, { TEXT("NextWeapon"), 0.f, TEXT("Next Weapon") },
			{ TEXT("ChangeFOV"), 0.f, TEXT("First / Third Person") }, { TEXT("Map"), 0.f, TEXT("Big Map") }, { TEXT("Scoreboard"), 0.f, TEXT("Scoreboard") }, { TEXT("Quit"), 0.f, TEXT("Menu"), true, false } };
		return All;
	}

	static FString SaveName(const FBinding& B, bool bGamepad)
	{
		return B.Name.ToString() + (B.Scale > 0.f ? TEXT("Plus") : B.Scale < 0.f ? TEXT("Minus") : TEXT("")) + (bGamepad ? TEXT(".Pad") : TEXT(".Key"));
	}

	bool IsReserved(const FKey& Key) { return Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right; }

	/** Takes the binding's keys off one device and puts Key there */
	static void Put(UInputSettings* Input, const FBinding& B, bool bGamepad, const FKey& Key)
	{
		// Next Weapon has both directions of the wheel: it only gives up the one somebody else wants
		if (Key.IsValid() && B.Name != TEXT("NextWeapon")) Input->RemoveActionMapping(FInputActionKeyMapping(TEXT("NextWeapon"), Key), false);
		// The map came later than some players' own keys: whoever had M already keeps it
		if (Key.IsValid() && B.Name != TEXT("Map")) Input->RemoveActionMapping(FInputActionKeyMapping(TEXT("Map"), Key), false);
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
		auto Has = [Input](const TCHAR* Name) { TArray<FInputActionKeyMapping> Maps; Input->GetActionMappingByName(Name, Maps); return Maps.Num() > 0; };
		auto Add = [Input](const TCHAR* Name, const FKey& Key) { Input->AddActionMapping(FInputActionKeyMapping(Name, Key), false); };
		if (!Has(TEXT("FireMode"))) { Add(TEXT("FireMode"), EKeys::B); Add(TEXT("FireMode"), EKeys::Gamepad_DPad_Up); }
		if (!Has(TEXT("Map"))) Add(TEXT("Map"), EKeys::M);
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
			Add(TEXT("LeanLeft"), EKeys::Gamepad_LeftThumbstick);
			Add(TEXT("LeanRight"), EKeys::Gamepad_RightThumbstick);
		}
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
				if ((Other.Name == B.Name && Other.Scale == B.Scale) || GetKey(Other, bGamepad) != Key) continue;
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
		if (const FString* Found = Short.Find(Key)) return *Found;
		return Key.GetDisplayName(false).ToString().ToUpper();
	}

	FString PromptFor(const UObject* WorldContext, FName Action)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const AShooterCharacter* Char = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		const bool bPad = Char && Char->IsUsingGamepad();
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
