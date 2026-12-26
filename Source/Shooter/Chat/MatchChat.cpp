#include "MatchChat.h"
#include "ChatBox.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/HUD/MatchBoardWidget.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/TeamsGameMode.h"
#include "SteamVoice.h"
#include "VoiceOut.h"

#if !UE_BUILD_SHIPPING
bool UMatchChat::bTestAlone = false;
bool UMatchChat::bTestLoop = false;
bool UMatchChat::bTestTalk = false;
#endif

namespace MatchChat
{
	// Four lines in six seconds. The server looks at a little less time: on the way there they can bunch up
	constexpr int32 MostLines = 4;
	constexpr double Within = 6.0;
	constexpr double WithinOnServer = 5.0;
	// Steam packs a second of voice into 2 to 5 KB
	constexpr int32 BiggestPacket = 1800;
	constexpr int32 MostBytes = 12000;
	constexpr int32 MostPackets = 40;
	constexpr double ReadEvery = 0.05;
	constexpr double TalksFor = 0.45;   // after the last packet

	static TSet<FString> Muted;

	static bool TakeTurn(TArray<double>& Times, double Now, double Span)
	{
		Times.RemoveAll([Now, Span](double Each) { return Now - Each > Span; });
		if (Times.Num() >= MostLines) return false;
		Times.Add(Now);
		return true;
	}

	static FString KeyOf(const APlayerState* Who)
	{
		return Who->GetUniqueId().IsValid() ? Who->GetUniqueId().ToString() : Who->GetPlayerName() + FString::FromInt(Who->GetPlayerId());
	}

	/** Out for this round. Also who has no soldier: joined late, or not there yet */
	static bool IsOut(const AShooterPlayerState& Who)
	{
		const AShooterCharacter* Body = Cast<AShooterCharacter>(Who.GetPawn());
		return Who.IsDown() || Body == nullptr || Body->IsElimed();
	}

	static bool IsRound(const UWorld* World)
	{
		const AShooterGameState* GS = World->GetGameState<AShooterGameState>();
		return GS && (GS->Search.Phase == ESearchPhase::Live || GS->Search.Phase == ESearchPhase::Planted);
	}

	/** Server: may this one hear that one? */
	static bool MayReach(const UWorld* World, const AShooterPlayerState& From, const AShooterPlayerState& To, bool bVoice, bool bTeam)
	{
		const bool bMates = From.GetTeam() != ETeam::ET_NoTeam && From.GetTeam() == To.GetTeam();
		return UMatchChat::MayReach(UMatchChat::HasTeams(World), IsRound(World), bMates, IsOut(From), IsOut(To), bVoice, bTeam);
	}
}

bool UMatchChat::MayReach(bool bTeams, bool bRound, bool bMates, bool bFromOut, bool bToOut, bool bVoice, bool bTeamOnly)
{
	if (!bTeams) return true;
	// One life a round: the dead see more than the living may know
	if (bRound && bFromOut) return bMates && bToOut;
	if (bVoice) return bMates && !(bRound && bToOut);
	return !bTeamOnly || bMates;
}

FString UMatchChat::Clean(const FString& Text)
{
	FString Out;
	int32 Marks = 0;
	for (int32 i = 0; i < Text.Len() && Out.Len() < Longest; ++i)
	{
		TCHAR C = Text[i];
		if (C == TEXT('\t') || C == TEXT('\n') || C == TEXT('\r') || C == 0x00A0 || C == 0x2028 || C == 0x2029 || C == 0x3000) C = TEXT(' ');
		const bool bHidden = C < 0x20 || (C >= 0x7F && C < 0xA0) || C == 0x00AD || C == 0x200B || C == 0x200E || C == 0x200F || (C >= 0x202A && C <= 0x202E) || (C >= 0x2060 && C <= 0x206F) || C == 0xFEFF || (C >= 0xE000 && C <= 0xF8FF) || C >= 0xFFF0;
		if (bHidden || (C == TEXT(' ') && (Out.IsEmpty() || Out[Out.Len() - 1] == TEXT(' ')))) continue;
		// Towers of accents
		Marks = C >= 0x0300 && C <= 0x036F ? Marks + 1 : 0;
		if (Marks > 2) continue;
		// Look the same and mean nothing to any text box
		if (C == TEXT('<')) C = 0x2039;
		else if (C == TEXT('>')) C = 0x203A;
		Out.AppendChar(C);
	}
	// Not half of a pair at the end
	if (!Out.IsEmpty() && Out[Out.Len() - 1] >= 0xD800 && Out[Out.Len() - 1] <= 0xDBFF) Out.LeftChopInline(1);
	Out.TrimEndInline();
	return Out;
}

UMatchChat::UMatchChat()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

UMatchChat* UMatchChat::Of(const APlayerController* Who) { return Who ? Who->FindComponentByClass<UMatchChat>() : nullptr; }
AShooterPlayerController* UMatchChat::Player() const { return Cast<AShooterPlayerController>(GetOwner()); }

bool UMatchChat::HasTeams(const UWorld* World)
{
	const AGameStateBase* GS = World ? World->GetGameState() : nullptr;
	return GS && GS->GetDefaultGameMode<ATeamsGameMode>() != nullptr;
}

bool UMatchChat::HasCompany() const
{
#if !UE_BUILD_SHIPPING
	if (bTestAlone) return true;
#endif
	const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	const APlayerController* PC = Player();
	return GS && PC && GS->PlayerArray.ContainsByPredicate([PC](const APlayerState* Each) { return Each && Each != PC->PlayerState.Get() && !Each->IsABot(); });
}

void UMatchChat::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AShooterPlayerController* PC = Player();
	if (PC == nullptr || !PC->IsLocalController() || PC->GetLocalPlayer() == nullptr) return;
	if (Box == nullptr)
	{
		Box = CreateWidget<UChatBox>(PC, UChatBox::StaticClass());
		if (Box) Box->AddToViewport(40);   // over the leaderboard, under the menus
	}
	if (Box) Box->Watch();
	UpdateMicrophone();
	UpdateVoices();
	UpdateBoard();
}

void UMatchChat::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bOpenMic) SteamVoice::Stop();
	bOpenMic = bLastWords = bTalkKey = false;
	if (Box) Box->RemoveFromParent();
	Box = nullptr;
	Super::EndPlay(Reason);
}

// ---- text ----

void UMatchChat::OpenBox()
{
	if (Box && HasCompany()) Box->Open();
}

bool UMatchChat::Say(const FString& Text, bool bTeam)
{
	const FString Line = Clean(Text);
	if (Line.IsEmpty()) return true;
	if (!MatchChat::TakeTurn(Said, FPlatformTime::Seconds(), MatchChat::Within)) return false;
	ServerSay(Line, bTeam);
	return true;
}

void UMatchChat::ServerSay_Implementation(const FString& Text, bool bTeam)
{
	const AShooterPlayerController* PC = Player();
	AShooterPlayerState* From = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (From == nullptr || Text.Len() > Longest * 2 || !MatchChat::TakeTurn(SaidHere, FPlatformTime::Seconds(), MatchChat::WithinOnServer)) return;
	const FString Line = Clean(Text);
	if (Line.IsEmpty()) return;
	const UWorld* World = GetWorld();
	const EChatTo To = MatchChat::IsRound(World) && MatchChat::IsOut(*From) ? EChatTo::Dead : bTeam && HasTeams(World) ? EChatTo::Team : EChatTo::All;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		UMatchChat* Each = Of(It->Get());
		const AShooterPlayerState* Theirs = Each ? It->Get()->GetPlayerState<AShooterPlayerState>() : nullptr;
		if (Theirs && (Theirs == From || MatchChat::MayReach(World, *From, *Theirs, false, bTeam))) Each->ClientHear(From, Line, To);
	}
}

void UMatchChat::ClientHear_Implementation(AShooterPlayerState* From, const FString& Text, EChatTo To)
{
	const AShooterPlayerController* PC = Player();
	if (From == nullptr || PC == nullptr || Box == nullptr || IsMuted(From)) return;
	Box->Add(From, From == PC->PlayerState.Get() ? Text : SteamVoice::Filter(Text, From->GetUniqueId()), To);
}

// ---- voice ----

bool UMatchChat::IsVoiceOn() { return ShooterBindings::GetValue(TEXT("VoiceChat"), 1.f) > 0.5f; }
void UMatchChat::SetVoiceOn(bool bOn) { ShooterBindings::SetValue(TEXT("VoiceChat"), bOn ? 1.f : 0.f); }
float UMatchChat::GetVoiceVolume() { return FMath::Clamp(ShooterBindings::GetValue(TEXT("VoiceVolume"), 0.8f), 0.f, 1.f); }
void UMatchChat::SetVoiceVolume(float Volume) { ShooterBindings::SetValue(TEXT("VoiceVolume"), FMath::Clamp(Volume, 0.f, 1.f)); }

void UMatchChat::Talk(bool bDown) { bTalkKey = bDown; }

void UMatchChat::UpdateMicrophone()
{
	const AShooterPlayerController* PC = Player();
	// The release can get lost when a menu opens or the window loses the keyboard: the key itself counts
	if (bTalkKey)
	{
		const FKey Key = ShooterBindings::KeyFor(TEXT("Talk"), false), Pad = ShooterBindings::KeyFor(TEXT("Talk"), true);
		bTalkKey = (Key.IsValid() && PC->IsInputKeyDown(Key)) || (Pad.IsValid() && PC->IsInputKeyDown(Pad));
	}
	bool bKey = bTalkKey;
#if !UE_BUILD_SHIPPING
	bKey |= bTestTalk;
#endif
	const bool bWant = bKey && IsVoiceOn() && HasCompany() && SteamVoice::IsThere();
	if (bWant && !bOpenMic) SteamVoice::Start();
	if (!bWant && bOpenMic) { SteamVoice::Stop(); bLastWords = true; }
	bOpenMic = bWant;
	const double Now = FPlatformTime::Seconds();
	if ((!bOpenMic && !bLastWords) || Now < NextRead) return;
	NextRead = Now + MatchChat::ReadEvery;
	TArray<uint8> Packed;
	const bool bMore = SteamVoice::Read(Packed);
	if (!bOpenMic) bLastWords = bMore;
	if (Packed.Num() > 0 && Packed.Num() <= MatchChat::BiggestPacket) ServerVoice(Packed);
}

void UMatchChat::ServerVoice_Implementation(const TArray<uint8>& Packed)
{
	const AShooterPlayerController* PC = Player();
	AShooterPlayerState* From = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (From == nullptr || Packed.Num() == 0 || Packed.Num() > MatchChat::BiggestPacket) return;
	const double Now = FPlatformTime::Seconds();
	if (Now - VoiceSecond > 1.0) { VoiceSecond = Now; VoiceBytes = VoicePackets = 0; }
	VoiceBytes += Packed.Num();
	if (++VoicePackets > MatchChat::MostPackets || VoiceBytes > MatchChat::MostBytes) return;
	const UWorld* World = GetWorld();
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		UMatchChat* Each = Of(It->Get());
		const AShooterPlayerState* Theirs = Each ? It->Get()->GetPlayerState<AShooterPlayerState>() : nullptr;
		if (Theirs == nullptr) continue;
		bool bGets = Theirs != From && MatchChat::MayReach(World, *From, *Theirs, true, true);
#if !UE_BUILD_SHIPPING
		bGets |= bTestLoop && Theirs == From;
#endif
		if (bGets) Each->ClientVoice(From, Packed);
	}
}

void UMatchChat::ClientVoice_Implementation(AShooterPlayerState* From, const TArray<uint8>& Packed)
{
	if (From == nullptr || Packed.Num() > MatchChat::BiggestPacket || !IsVoiceOn() || IsMuted(From)) return;
	TArray<int16> Sound;
	if (SteamVoice::Unpack(Packed, Sound)) Hear(From, Sound);
}

void UMatchChat::Hear(AShooterPlayerState* From, const TArray<int16>& Sound)
{
	FVoice* Voice = Voices.FindByPredicate([From](const FVoice& Each) { return Each.Who == From; });
	if (Voice == nullptr)
	{
		Voice = &Voices.AddDefaulted_GetRef();
		Voice->Who = From;
	}
	Voice->At = FPlatformTime::Seconds();
	UVoiceOut* Out = Voice->Out.Get();
	if (Out == nullptr)
	{
		Out = NewObject<UVoiceOut>(GetOwner());
		Out->RegisterComponent();
		Outs.Add(Out);
		Voice->Out = Out;
	}
	Out->Push(Sound);
	if (!Out->IsActive()) Out->Start();
}

void UMatchChat::UpdateVoices()
{
	const double Now = FPlatformTime::Seconds();
	// Squared like the other sliders; at four fifths a voice is as loud as Steam delivers it
	const float Volume = Voices.Num() == 0 ? 0.f : 1.56f * FMath::Square(GetVoiceVolume()) * FMath::Square(UShooterAudioSubsystem::GetVolume(EShooterVolume::Master));
	for (int32 i = Voices.Num() - 1; i >= 0; --i)
	{
		FVoice& Voice = Voices[i];
		UVoiceOut* Out = Voice.Out.Get();
		const double Quiet = Now - Voice.At;
		const bool bGone = !Voice.Who.IsValid();
		if (Out)
		{
			if (bGone || IsMuted(Voice.Who.Get()) || !IsVoiceOn()) Out->Stop();
			else if (Quiet > 1.5) { if (Out->IsActive()) Out->Stop(); }
			else if (Quiet > 0.15) Out->PlayRest();
			Out->SetVolumeMultiplier(Volume);
		}
		if (!bGone && Quiet < 30.0) continue;
		if (Out)
		{
			Outs.Remove(Out);
			Out->DestroyComponent();
		}
		Voices.RemoveAt(i);
	}
}

bool UMatchChat::IsTalking(const APlayerState* Who) const
{
	if (Who == nullptr) return false;
	const APlayerController* PC = Player();
	if (PC && Who == PC->PlayerState.Get() && bOpenMic) return true;
	const FVoice* Voice = Voices.FindByPredicate([Who](const FVoice& Each) { return Each.Who.Get() == Who; });
	return Voice && FPlatformTime::Seconds() - Voice->At < MatchChat::TalksFor && !IsMuted(Who) && IsVoiceOn();
}

TArray<const AShooterPlayerState*> UMatchChat::GetTalking() const
{
	TArray<const AShooterPlayerState*> All;
	const AShooterPlayerController* PC = Player();
	const AShooterPlayerState* Mine = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (bOpenMic && Mine) All.Add(Mine);
	for (const FVoice& Each : Voices) if (Each.Who.IsValid() && Each.Who.Get() != Mine && IsTalking(Each.Who.Get())) All.Add(Each.Who.Get());
	return All;
}

// ---- muting, on the open leaderboard ----

bool UMatchChat::IsMuted(const APlayerState* Who) { return Who && MatchChat::Muted.Num() > 0 && MatchChat::Muted.Contains(MatchChat::KeyOf(Who)); }

void UMatchChat::SetMuted(const APlayerState* Who, bool bMute)
{
	if (Who == nullptr) return;
	if (bMute) MatchChat::Muted.Add(MatchChat::KeyOf(Who)); else MatchChat::Muted.Remove(MatchChat::KeyOf(Who));
}

TArray<const AShooterPlayerState*> UMatchChat::OthersOnBoard() const
{
	const AShooterPlayerController* PC = Player();
	const AShooterPlayerState* Mine = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
	TArray<const AShooterPlayerState*> All = UMatchBoardWidget::Sorted(GetWorld());
	All.RemoveAll([Mine](const AShooterPlayerState* Each)
	{
#if !UE_BUILD_SHIPPING
		if (bTestAlone) return Each == Mine;
#endif
		return Each == Mine || Each->IsABot();
	});
	if (GS && PC && PC->IsTeamMatch())
	{
		// The left table first
		const bool bGreyLeft = GS->ShowsGreyFirst(Mine ? Mine->GetTeam() : ETeam::ET_NoTeam);
		TArray<const AShooterPlayerState*> Left = All.FilterByPredicate([bGreyLeft](const AShooterPlayerState* Each) { return (Each->GetTeam() == ETeam::ET_GreenTeam) != bGreyLeft; });
		All.RemoveAll([&Left](const AShooterPlayerState* Each) { return Left.Contains(Each); });
		Left.Append(All);
		return Left;
	}
	return All;
}

void UMatchChat::UpdateBoard()
{
	AShooterPlayerController* PC = Player();
	const bool bWant = PC->IsBoardOpen() && HasCompany() && OthersOnBoard().Num() > 0;
	if (bWant == bChoosing) return;
	bChoosing = bWant;
	Chosen = nullptr;
	if (BoardKeys == nullptr)
	{
		// Before the keys of the soldier, and what is pressed here goes no further: the wheel does not change the gun meanwhile
		BoardKeys = NewObject<UInputComponent>(PC, UInputComponent::StaticClass(), TEXT("BoardKeys"), RF_Transient);
		BoardKeys->RegisterComponent();
		BoardKeys->Priority = 10;
		BoardKeys->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &UMatchChat::ChooseNext);
		BoardKeys->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &UMatchChat::ChooseLast);
		BoardKeys->BindKey(EKeys::MiddleMouseButton, IE_Pressed, this, &UMatchChat::MuteChosen);
		BoardKeys->BindKey(EKeys::Gamepad_FaceButton_Top, IE_Pressed, this, &UMatchChat::ChooseNext);
		BoardKeys->BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, this, &UMatchChat::MuteChosen);
	}
	if (bWant) PC->PushInputComponent(BoardKeys); else PC->PopInputComponent(BoardKeys);
}

const AShooterPlayerState* UMatchChat::GetChosen() const { return Chosen.Get(); }

void UMatchChat::Choose(int32 Way)
{
	const TArray<const AShooterPlayerState*> All = OthersOnBoard();
	if (All.Num() == 0) return;
	const int32 Now = All.IndexOfByKey(Chosen.Get());
	Chosen = All[Now == INDEX_NONE ? (Way > 0 ? 0 : All.Num() - 1) : (Now + Way + All.Num()) % All.Num()];
}

void UMatchChat::MuteChosen()
{
	if (Chosen.IsValid()) SetMuted(Chosen.Get(), !IsMuted(Chosen.Get()));
}
