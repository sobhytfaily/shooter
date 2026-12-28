// Volume groups (the AUDIO page of the settings) and how far the sounds of other players carry.
// The sound classes live in /Game/Sound/Mix; anything without a class counts as an effect.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ShooterAudioSubsystem.generated.h"

class USoundAttenuation;
class USoundBase;
class USoundClass;
class USoundConcurrency;
class USoundMix;

enum class EShooterVolume : uint8 { Master, Effects, Footsteps, Music, Interface, Ambience, Num };
enum class EStepPace : uint8 { Crouch, Aim, Jog, Sprint, Num };

/** How far a sound of the world carries */
enum class ECarry : uint8 { Tiny, Close, Voice, Impact, Flyby, Debris, Far, Report, Echo, Blast, Bomb, Num };

/** One kind of sound in several takes: /Game/Sound/Pro/SW_<name>_<number> */
USTRUCT()
struct FSoundTakes
{
	GENERATED_BODY()
	UPROPERTY() TArray<TObjectPtr<USoundBase>> Takes;
	int32 Last = -1;
};

UCLASS()
class SHOOTER_API UShooterAudioSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	static UShooterAudioSubsystem* Get(const UObject* WorldContext);

	/** 0 to 1, as saved */
	static float GetVolume(EShooterVolume Group);
	void SetVolume(EShooterVolume Group, float Volume);
	/** Only music and menu sounds in this world */
	void SetQuiet(UWorld* World, bool bQuiet);
	static bool GetMuteInBackground();
	static void SetMuteInBackground(bool bMute);

	/** A step of somebody: the faster the pace, the louder and the further it carries. Own steps are centred and quiet, team mates' quieter than enemies'. */
	/** Gives back what plays, so that it can end with the movement */
	class UAudioComponent* PlayStep(class AShooterCharacter* Who, EStepPace Pace);
	/** The feet come down after a jump or a fall. Hard is 0 to 1 */
	void PlayLanding(class AShooterCharacter* Who, float Hard);
	/** A slide over this ground, as long as the longest one. Level: how loud it is at full speed */
	class UAudioComponent* PlaySlide(class AShooterCharacter* Who, float& Level);
	/** A sound of the body: centred for the player's own, in the world and softer for team mates otherwise */
	void PlayBody(class AShooterCharacter* Who, FName Set, float Volume, float OwnVolume, ECarry Carry, float Pitch = 1.f, class UAudioComponent** Held = nullptr);
	/** One take of a set, never the same twice in a row */
	void PlayWorld(FName Set, const FVector& At, float Volume, ECarry Carry, float Pitch = 1.f, class UAudioComponent** Held = nullptr);
	/** An explosion (Kind: Grenade, Rocket or Bomb), then stones coming down close by, or a deep roll from far away. False: the sounds of this kind are missing */
	bool PlayBlast(const FVector& At, const TCHAR* Kind);
	/** A gun goes off: the shot, what the place answers (houses outside, a room inside), and for a listener far away the report that arrives a moment later */
	void PlayShot(class AWeapon* Gun, USoundBase* Shot, float Volume, float Pitch);
	/** Something the hands do with a gun: Draw, Stow, Dry, Low, Reset. False: there is no such sound for it */
	bool PlayGun(class AShooterCharacter* Who, const class AWeapon* Gun, const TCHAR* What, float Volume, float OwnVolume, float Pitch = 1.f);
	/** SW_<What>_<voice of the gun>, or of its family (Rifle, Small, Big), or none */
	FName SetOf(const TCHAR* What, const class AWeapon* Gun) const;
	/** A bullet that missed the listener. Close is 1 at the ear, 0 at the edge of hearing */
	void PlayFlyby(const FVector& Passed, float Close);
	bool HasSet(FName Set) const { return Sets.Contains(Set); }
	/** A gun that was let go meets the ground */
	void PlayFall(const class AWeapon* Gun, float Volume);
	/** A body goes down */
	void PlayDown(const FVector& At, float Volume) { PlayWorld(TEXT("Down"), At, Volume, ECarry::Close); }
	/** The sound of a hand on this gun, by its short name (Lift, Rest, Pull ...): its own, its family's, or one that all share. Null: there is none */
	USoundBase* Hand(FName What, const class AWeapon* Gun) { return Take(HasSet(What) ? What : SetOf(*What.ToString(), Gun)); }
	/** Another take of the same thing, if there are any (SW_AR_MagIn, or SW_Rest_AR_1: one of the set Rest_AR), so that no two reloads sound the same */
	USoundBase* Another(USoundBase* Sound);
	/** Distance model for clothes, jumps, grenade pins: everything on a body that brings none of its own */
	USoundAttenuation* GetBodyAttenuation() const { return BodyAttenuation; }
	USoundAttenuation* GetStepAttenuation(EStepPace Pace) const { return StepAttenuation[(uint8)Pace]; }
	static EStepPace PaceOf(const class AShooterCharacter* Who);
	/** 1 for enemies, less for team mates */
	static float Importance(const class AShooterCharacter* Who);
	/** Plays a sound of the interface, always centred */
	void PlayInterface(const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);
	// The music steps back while something else has the stage: 0 none of it, 1 all of it. It moves there slowly
	void DuckMusic(float Share, float Seconds);
	/** Ears after a flashbang: 0 fine, 1 hears next to nothing but the interface */
	void SetDeaf(float Share);

private:
	void Apply(UWorld* World);
	float Deaf = 0.f, Ducked = 1.f;
	TWeakObjectPtr<UWorld> Quiet;
	USoundAttenuation* MakeAttenuation(float Near, float Range, bool bThroughWalls = false);
	/** Stone, Dirt, Sand, Grass, Gravel, Metal or Wood, as the step sets are called */
	static const TCHAR* FloorUnder(const class AShooterCharacter* Who);
	void LoadSets();
	/** What is around the listener, a few times a second: a small room, a hall, a street or open ground */
	void FeelRoom();
	bool IsRoofed(const FVector& At, const AActor* Ignored) const;
	int32 CountWalls(const FVector& At, const AActor* Ignored, int32 Looks, float& Mean) const;
	USoundBase* Take(FName Set);

	UPROPERTY() TArray<TObjectPtr<USoundClass>> Classes;
	UPROPERTY() TObjectPtr<USoundMix> Mix;
	UPROPERTY() TObjectPtr<USoundAttenuation> StepAttenuation[(uint8)EStepPace::Num];
	UPROPERTY() TObjectPtr<USoundAttenuation> BodyAttenuation;
	UPROPERTY() TObjectPtr<USoundConcurrency> StepConcurrency;
	UPROPERTY() TMap<FName, FSoundTakes> Sets;
	UPROPERTY() TObjectPtr<USoundAttenuation> Carries[(uint8)ECarry::Num];
	UPROPERTY() TObjectPtr<USoundConcurrency> Crowd[(uint8)ECarry::Num];
	TSharedPtr<struct FStreamableHandle> Loading;
	double LastFlyby = 0.;
	UPROPERTY() TMap<FName, TObjectPtr<USoundBase>> Interface;
	FDelegateHandle MapLoaded;
	enum ERoom : uint8 { Open, Street, Small, Hall, NumRooms };
	UPROPERTY() TObjectPtr<class UReverbEffect> Rooms[4];
	UPROPERTY() TObjectPtr<class USubmixEffectDynamicsProcessorPreset> Glue;
	uint8 Room = NumRooms;
	FTimerHandle RoomTimer;
};
