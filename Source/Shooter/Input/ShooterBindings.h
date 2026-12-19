// The player's own keys. The defaults stay in DefaultInput.ini; only what the player changed is saved (GameUserSettings.ini,
// section Shooter.Bindings) and laid over the defaults when the game starts, so updates can still bring new actions and defaults.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

namespace ShooterBindings
{
	struct FBinding
	{
		FName Name;              // action or axis
		float Scale = 0.f;       // 0 = action; otherwise the direction of the axis
		const TCHAR* Label = TEXT("");
		bool bKeyboard = true;   // can be put on a key
		bool bGamepad = true;    // can be put on a controller button
	};
	const TArray<FBinding>& GetAll();

	/** Reads the defaults once, then lays the saved keys over them */
	void Initialize();
	FKey GetKey(const FBinding& Binding, bool bGamepad);
	/** Puts Key on the binding. If another one had it, the two trade places; its label comes back. Invalid key = clear. */
	const TCHAR* SetKey(const FBinding& Binding, bool bGamepad, const FKey& Key);
	void Reset(bool bGamepad);
	/** Keys the menu needs */
	bool IsReserved(const FKey& Key);
	/** Short, readable name: "LMB", "L CTRL", "RT", "D-PAD UP" */
	FString KeyName(const FKey& Key);
	/** Name of the key on an action, on the device the player is using now */
	FString PromptFor(const UObject* WorldContext, FName Action);

	bool GetFlag(const TCHAR* Key);              // InvertMouseY, InvertPadY, SwapSticks
	void SetFlag(const TCHAR* Key, bool bOn);
	float GetValue(const TCHAR* Key, float Default);
	void SetValue(const TCHAR* Key, float Value);
}
