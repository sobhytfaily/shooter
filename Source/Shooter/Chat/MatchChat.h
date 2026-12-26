// Text and voice between the players of a match. One of these sits on every player controller, so each connection has its own.
// The server alone decides who gets a line or a voice, and says itself who it is from: MayReach is the one place with the rules.
// Nothing said is written down anywhere, neither to the disk nor to the log.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MatchChat.generated.h"

class APlayerController;
class APlayerState;
class AShooterPlayerController;
class AShooterPlayerState;
class UChatBox;
class UInputComponent;
class UVoiceOut;

UENUM()
enum class EChatTo : uint8 { All, Team, Dead };

UCLASS()
class SHOOTER_API UMatchChat : public UActorComponent
{
	GENERATED_BODY()
public:
	UMatchChat();
	static UMatchChat* Of(const APlayerController* Who);
	/** This match has teams, known on every machine from the start */
	static bool HasTeams(const UWorld* World);

	/** Who hears whom. bRound: a round of Search and Destroy is running, where the dead have only each other */
	static bool MayReach(bool bTeams, bool bRound, bool bMates, bool bFromOut, bool bToOut, bool bVoice, bool bTeamOnly);
	/** One plain line: no control characters, no line breaks, nothing that turns the writing round, no markup */
	static FString Clean(const FString& Text);

	// ---- on the player's own machine ----
	/** The chat key */
	void OpenBox();
	/** Somebody real besides this player */
	bool HasCompany() const;
	/** False: too many in a short time, nothing was sent */
	bool Say(const FString& Text, bool bTeam);
	void Talk(bool bDown);
	/** Their voice can be heard now; oneself: the microphone is open */
	bool IsTalking(const APlayerState* Who) const;
	TArray<const AShooterPlayerState*> GetTalking() const;

	/** Muted until the game is closed, through all matches */
	static bool IsMuted(const APlayerState* Who);
	static void SetMuted(const APlayerState* Who, bool bMute);
	/** On the open leaderboard: who the wheel stands on, and whether there is anybody at all */
	const AShooterPlayerState* GetChosen() const;
	bool IsChoosing() const { return bChoosing; }

	static bool IsVoiceOn();
	static void SetVoiceOn(bool bOn);
	static float GetVoiceVolume();
	static void SetVoiceVolume(float Volume);

	static constexpr int32 Longest = 120;   // letters in a line

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** What the sound thread gets for somebody, already unpacked */
	void Hear(AShooterPlayerState* From, const TArray<int16>& Sound);
	UChatBox* GetBox() const { return Box; }
#if !UE_BUILD_SHIPPING
	static bool bTestAlone;   // chat and microphone also without anybody else
	static bool bTestLoop;    // the server sends a voice back to whoever spoke
	static bool bTestTalk;    // as if the key were held
#endif

private:
	UFUNCTION(Server, Reliable)
	void ServerSay(const FString& Text, bool bTeam);
	UFUNCTION(Client, Reliable)
	void ClientHear(AShooterPlayerState* From, const FString& Text, EChatTo To);
	UFUNCTION(Server, Unreliable)
	void ServerVoice(const TArray<uint8>& Packed);
	UFUNCTION(Client, Unreliable)
	void ClientVoice(AShooterPlayerState* From, const TArray<uint8>& Packed);

	AShooterPlayerController* Player() const;
	void UpdateMicrophone();
	void UpdateVoices();
	void UpdateBoard();
	TArray<const AShooterPlayerState*> OthersOnBoard() const;
	void Choose(int32 Way);
	void ChooseNext() { Choose(1); }
	void ChooseLast() { Choose(-1); }
	void MuteChosen();

	UPROPERTY(Transient)
	TObjectPtr<UChatBox> Box;

	struct FVoice { TWeakObjectPtr<AShooterPlayerState> Who; TWeakObjectPtr<UVoiceOut> Out; double At = 0.0; };
	TArray<FVoice> Voices;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UVoiceOut>> Outs;   // keeps them

	bool bTalkKey = false;
	bool bOpenMic = false;
	bool bLastWords = false;   // the key is up, the end of the word still comes
	double NextRead = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<UInputComponent> BoardKeys;
	bool bChoosing = false;
	TWeakObjectPtr<const AShooterPlayerState> Chosen;

	TArray<double> Said;         // when, for the limit
	TArray<double> SaidHere;     // the same on the server
	double VoiceSecond = 0.0;    // server: what came in since then
	int32 VoiceBytes = 0;
	int32 VoicePackets = 0;
};
