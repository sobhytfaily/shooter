// Console commands for the hidden test matches ("con Shooter.Test.Chat...." in a playtest script): chat and voice without a second player.
// Players are counted as on the leaderboard, from 1, without oneself. Not in the shipping build.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/Chat/ChatBox.h"
#include "Shooter/Chat/MatchChat.h"
#include "Shooter/Chat/SteamVoice.h"
#include "Shooter/HUD/MatchBoardWidget.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"

namespace ChatTest
{
	static UMatchChat* Mine(UWorld* World) { return World ? UMatchChat::Of(World->GetFirstPlayerController()) : nullptr; }

	static AShooterPlayerState* Other(UWorld* World, const TArray<FString>& Args)
	{
		TArray<const AShooterPlayerState*> All = UMatchBoardWidget::Sorted(World);
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		All.RemoveAll([PC](const AShooterPlayerState* Each) { return PC && Each == PC->PlayerState.Get(); });
		const int32 Which = Args.Num() ? FCString::Atoi(*Args[0]) - 1 : 0;
		return All.IsValidIndex(Which) ? const_cast<AShooterPlayerState*>(All[Which]) : nullptr;
	}

	static FString Rest(const TArray<FString>& Args, int32 From)
	{
		FString All;
		for (int32 i = From; i < Args.Num(); ++i) All += (i > From ? TEXT(" ") : TEXT("")) + Args[i];
		return All;
	}

	static void From(const TArray<FString>& Args, UWorld* World)
	{
		UMatchChat* Chat = Mine(World);
		if (Chat == nullptr || Chat->GetBox() == nullptr || Args.Num() < 3) return;
		Chat->GetBox()->Add(Other(World, Args), Rest(Args, 2), Args[1] == TEXT("team") ? EChatTo::Team : Args[1] == TEXT("dead") ? EChatTo::Dead : EChatTo::All);
	}

	static void Box(const TArray<FString>& Args, UWorld* World)
	{
		UMatchChat* Chat = Mine(World);
		UChatBox* Box = Chat ? Chat->GetBox() : nullptr;
		if (Box == nullptr || Args.Num() == 0) return;
		if (Args[0] == TEXT("open")) Chat->OpenBox();
		else if (Args[0] == TEXT("type")) Box->TestType(Rest(Args, 1));
		else if (Args[0] == TEXT("send")) Box->TestSend();
		else if (Args[0] == TEXT("close")) Box->Close();
		else if (Args[0] == TEXT("channel")) Box->TestChannel();
	}

	static void State(const TArray<FString>& Args, UWorld* World)
	{
		const UMatchChat* Chat = Mine(World);
		const UChatBox* Box = Chat ? Chat->GetBox() : nullptr;
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		UGameViewportClient* View = World ? World->GetGameViewport() : nullptr;
		UE_LOG(LogTemp, Display, TEXT("[CHAT] %s: box=%d open=%d holdsInput=%d gameIgnoresInput=%d cursor=%d lines=%d teams=%d talking=%d steam=%d voiceOn=%d choosing=%d chosen=%d chosenMuted=%d"),
			*FString::Join(Args, TEXT(" ")), Box != nullptr, Box && Box->IsOpen(), Box && Box->HasInput(), View && View->IgnoreInput(), PC && PC->bShowMouseCursor, Box ? Box->GetNumLines() : 0, UMatchChat::HasTeams(World),
			Chat ? Chat->GetTalking().Num() : 0, SteamVoice::IsThere(), UMatchChat::IsVoiceOn(), Chat && Chat->IsChoosing(), Chat && Chat->GetChosen() != nullptr, Chat && UMatchChat::IsMuted(Chat->GetChosen()));
	}

	/** A soft tone instead of a voice, in packets that come as unevenly as over the net */
	static void Tone(const TArray<FString>& Args, UWorld* World)
	{
		TWeakObjectPtr<UMatchChat> Chat = Mine(World);
		TWeakObjectPtr<AShooterPlayerState> Who = Other(World, Args);
		if (!Chat.IsValid() || !Who.IsValid()) return;
		const double Until = FPlatformTime::Seconds() + (Args.Num() > 1 ? FCString::Atof(*Args[1]) : 3.0);
		TSharedRef<double> Last = MakeShared<double>(FPlatformTime::Seconds());
		TSharedRef<double> Phase = MakeShared<double>(0.0);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Chat, Who, Until, Last, Phase](float)
		{
			const double Now = FPlatformTime::Seconds();
			if (!Chat.IsValid() || !Who.IsValid() || Now > Until) return false;
			if (Now - *Last < FMath::FRandRange(0.03, 0.08)) return true;
			TArray<int16> Sound;
			Sound.SetNumUninitialized(FMath::Clamp(FMath::RoundToInt32((Now - *Last) * SteamVoice::Rate), 0, SteamVoice::Rate / 2));
			*Last = Now;
			for (int16& Each : Sound)
			{
				*Phase = FMath::Fmod(*Phase + UE_DOUBLE_TWO_PI * 220.0 / SteamVoice::Rate, UE_DOUBLE_TWO_PI);
				Each = (int16)(FMath::Sin(*Phase) * 6000.0);
			}
			Chat->Hear(Who.Get(), Sound);
			return true;
		}));
	}

	static void Mute(const TArray<FString>& Args, UWorld* World)
	{
		if (const AShooterPlayerState* Who = Other(World, Args)) UMatchChat::SetMuted(Who, !UMatchChat::IsMuted(Who));
	}

	static void Flag(bool& Which, const TArray<FString>& Args) { Which = Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0; }

	/** The rules on paper: who may hear whom, and what is left of a dirty line */
	static void Rules()
	{
		int32 Wrong = 0;
		auto Is = [&Wrong](const TCHAR* What, bool bGot, bool bShould)
		{
			if (bGot == bShould) return;
			++Wrong;
			UE_LOG(LogTemp, Error, TEXT("[CHAT] rule broken: %s"), What);
		};
		// teams, round, mates, from out, to out, voice, team only
		using C = UMatchChat;
		Is(TEXT("free for all, voice"), C::MayReach(false, false, false, false, false, true, false), true);
		Is(TEXT("mates hear each other"), C::MayReach(true, false, true, false, false, true, true), true);
		Is(TEXT("enemies never get a voice"), C::MayReach(true, false, false, false, false, true, false), false);
		Is(TEXT("enemies get what is said to all"), C::MayReach(true, false, false, false, false, false, false), true);
		Is(TEXT("enemies do not get team lines"), C::MayReach(true, false, false, false, false, false, true), false);
		Is(TEXT("the living hear their living mates"), C::MayReach(true, true, true, false, false, true, true), true);
		Is(TEXT("the living do not hear the dead"), C::MayReach(true, true, true, true, false, true, true), false);
		Is(TEXT("the dead do not hear the living"), C::MayReach(true, true, true, false, true, true, true), false);
		Is(TEXT("the dead hear their dead"), C::MayReach(true, true, true, true, true, true, true), true);
		Is(TEXT("the dead do not hear the other dead"), C::MayReach(true, true, false, true, true, true, true), false);
		Is(TEXT("the living do not read the dead"), C::MayReach(true, true, true, true, false, false, false), false);
		Is(TEXT("enemies do not read the dead"), C::MayReach(true, true, false, true, false, false, false), false);
		Is(TEXT("breaks and tags"), C::Clean(TEXT("  a\r\nb\t<b>c</>  ")) == FString(TEXT("a b [b]c[/]")).Replace(TEXT("["), *FString::ChrN(1, 0x2039)).Replace(TEXT("]"), *FString::ChrN(1, 0x203A)), true);
		Is(TEXT("length"), C::Clean(FString::ChrN(500, TEXT('x'))).Len() == C::Longest, true);
		Is(TEXT("nothing left"), C::Clean(TEXT(" \n\t ")).IsEmpty(), true);
		UE_LOG(LogTemp, Display, TEXT("[CHAT] rules: %d wrong"), Wrong);
	}

	using FArgs = FConsoleCommandWithWorldAndArgsDelegate;
	static FAutoConsoleCommandWithWorldAndArgs CmdFrom(TEXT("Shooter.Test.ChatFrom"), TEXT("<number> <all|team|dead> <words>: a line as if that player had said it"), FArgs::CreateStatic(&From));
	static FAutoConsoleCommandWithWorldAndArgs CmdBox(TEXT("Shooter.Test.ChatBox"), TEXT("open, type <words>, channel, send, close"), FArgs::CreateStatic(&Box));
	static FAutoConsoleCommandWithWorldAndArgs CmdState(TEXT("Shooter.Test.ChatState"), TEXT("Logs whether the box is open and who has the input. Never what was said"), FArgs::CreateStatic(&State));
	static FAutoConsoleCommandWithWorldAndArgs CmdTone(TEXT("Shooter.Test.VoiceTone"), TEXT("<number> <seconds>: that player talks, as a tone"), FArgs::CreateStatic(&Tone));
	static FAutoConsoleCommandWithWorldAndArgs CmdMute(TEXT("Shooter.Test.ChatMute"), TEXT("<number>: mutes that player, or not any more"), FArgs::CreateStatic(&Mute));
	static FAutoConsoleCommandWithWorldAndArgs CmdAlone(TEXT("Shooter.Test.ChatAlone"), TEXT("1: chat, microphone and muting also with nobody but bots"), FArgs::CreateLambda([](const TArray<FString>& Args, UWorld*) { Flag(UMatchChat::bTestAlone, Args); }));
	static FAutoConsoleCommandWithWorldAndArgs CmdLoop(TEXT("Shooter.Test.VoiceLoop"), TEXT("1: the server sends your voice back to you, all the way through Steam's packing. Needs Steam"), FArgs::CreateLambda([](const TArray<FString>& Args, UWorld*) { Flag(UMatchChat::bTestLoop, Args); }));
	static FAutoConsoleCommandWithWorldAndArgs CmdTalk(TEXT("Shooter.Test.Talk"), TEXT("1: as if the talk key were held. Opens the microphone"), FArgs::CreateLambda([](const TArray<FString>& Args, UWorld*) { Flag(UMatchChat::bTestTalk, Args); }));
	static FAutoConsoleCommand CmdRules(TEXT("Shooter.Test.ChatRules"), TEXT("Checks who may hear whom, and the cleaning of lines"), FConsoleCommandDelegate::CreateStatic(&Rules));
}
#endif
