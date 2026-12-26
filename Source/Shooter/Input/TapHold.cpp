#include "TapHold.h"
#include "Components/InputComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ShooterBindings.h"
#include "TimerManager.h"

namespace TapHolding
{
	struct FState
	{
		FTapHold Set;
		AActor* Owner = nullptr;   // everything here runs from its own weak delegates
		FTimerHandle Timer;
		FKey Button;               // the shared one, while it is down
		bool bTapped = false;
		bool bHeld = false;
	};
	using FStateRef = TSharedRef<FState>;

	static const APlayerController* PlayerOf(const AActor* Owner)
	{
		if (const APawn* Pawn = Cast<APawn>(Owner)) return Cast<APlayerController>(Pawn->GetController());
		return Cast<APlayerController>(Owner);
	}

	/** The button both actions are on, if that is the one just pressed */
	static FKey Shared(const FState& S)
	{
		return ShooterBindings::IsHeld(S.Set.HoldAction, true) && FTapHold::FromPad(*S.Owner, S.Set.HoldAction) ? ShooterBindings::KeyFor(S.Set.HoldAction, true) : FKey();
	}

	static void Forget(FState& S)
	{
		S.Owner->GetWorldTimerManager().ClearTimer(S.Timer);
		S.Button = FKey();
	}

	static void WhileDown(FState& S)
	{
		const APlayerController* PC = PlayerOf(S.Owner);
		// Died, or the window lost the keyboard: the button never comes up
		if (PC == nullptr || !PC->IsInputKeyDown(S.Button)) { Forget(S); return; }
		if (S.Set.CanHold && !S.Set.CanHold()) return;
		S.Owner->GetWorldTimerManager().ClearTimer(S.Timer);
		S.bHeld = true;
		S.Set.Hold();
	}

	static void Pressed(const FStateRef& State)
	{
		FState& S = *State;
		const FKey Button = Shared(S);
		if (!Button.IsValid()) { S.Set.Hold(); return; }
		S.Button = Button;
		S.bHeld = false;
		S.bTapped = S.Set.TapAtOnce && S.Set.TapAtOnce();
		if (S.bTapped) S.Set.Tap();
		S.Owner->GetWorldTimerManager().SetTimer(S.Timer, FTimerDelegate::CreateWeakLambda(S.Owner, [State]
		{
			const FStateRef Mine = State;   // clearing the timer takes this lambda along
			WhileDown(*Mine);
		}), 0.05f, true, S.Set.HoldTime);
	}

	static void Released(const FStateRef& State)
	{
		FState& S = *State;
		const bool bWaited = S.Button.IsValid() && !S.bHeld;
		if (S.Button.IsValid()) Forget(S);
		if (!bWaited) S.Set.HoldEnd();
		else if (!S.bTapped) S.Set.LateTap();
	}

	static void On(UInputComponent& Input, FName Action, EInputEvent Event, AActor& Owner, TFunction<void()> Do)
	{
		FInputActionBinding Binding(Action, Event);
		Binding.ActionDelegate.GetDelegateForManualSet().BindWeakLambda(&Owner, [Do] { Do(); });
		Input.AddActionBinding(MoveTemp(Binding));
	}
}

void FTapHold::Bind(UInputComponent& Input, AActor& Owner, FTapHold&& Setup)
{
	using namespace TapHolding;
	FStateRef State = MakeShared<FState>();
	State->Set = MoveTemp(Setup);
	State->Owner = &Owner;
	if (!State->Set.HoldEnd) State->Set.HoldEnd = [] {};
	if (!State->Set.LateTap) State->Set.LateTap = State->Set.Tap;
	// On a shared button the pressed event of the other action decides for both
	On(Input, State->Set.TapAction, IE_Pressed, Owner, [State] { if (!Shared(*State).IsValid()) State->Set.Tap(); });
	On(Input, State->Set.HoldAction, IE_Pressed, Owner, [State] { Pressed(State); });
	On(Input, State->Set.HoldAction, IE_Released, Owner, [State] { Released(State); });
}

void FTapHold::OnPressed(UInputComponent& Input, AActor& Owner, FName Action, TFunction<void()> Do)
{
	TapHolding::On(Input, Action, IE_Pressed, Owner, MoveTemp(Do));
}

bool FTapHold::FromPad(const AActor& Owner, FName Action)
{
	const APlayerController* PC = TapHolding::PlayerOf(&Owner);
	const FKey Key = ShooterBindings::KeyFor(Action, true);
	return PC && Key.IsValid() && PC->WasInputKeyJustPressed(Key);
}
