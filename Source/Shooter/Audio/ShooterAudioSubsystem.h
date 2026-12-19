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
	static bool GetMuteInBackground();
	static void SetMuteInBackground(bool bMute);

	/** A step of somebody: the faster the pace, the louder and the further it carries. Own steps are centred and quiet, team mates' quieter than enemies'. */
	void PlayStep(class AShooterCharacter* Who, EStepPace Pace);
	/** Distance model for clothes, jumps, grenade pins: everything on a body that brings none of its own */
	USoundAttenuation* GetBodyAttenuation() const { return BodyAttenuation; }
	USoundAttenuation* GetStepAttenuation(EStepPace Pace) const { return StepAttenuation[(uint8)Pace]; }
	static EStepPace PaceOf(const class AShooterCharacter* Who);
	/** 1 for enemies, less for team mates */
	static float Importance(const class AShooterCharacter* Who);
	/** Plays a sound of the interface, always centred */
	void PlayInterface(const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f);
	/** Ears after a flashbang: 0 fine, 1 hears next to nothing but the interface */
	void SetDeaf(float Share);

private:
	void Apply(UWorld* World);
	float Deaf = 0.f;
	USoundAttenuation* MakeAttenuation(float Near, float Range);
	enum class ESurface : uint8 { Soft, Hard, Metal, Num };
	static ESurface SurfaceUnder(const class AShooterCharacter* Who);

	UPROPERTY() TArray<TObjectPtr<USoundClass>> Classes;
	UPROPERTY() TObjectPtr<USoundMix> Mix;
	UPROPERTY() TObjectPtr<USoundAttenuation> StepAttenuation[(uint8)EStepPace::Num];
	UPROPERTY() TObjectPtr<USoundAttenuation> BodyAttenuation;
	UPROPERTY() TObjectPtr<USoundConcurrency> StepConcurrency;
	UPROPERTY() TArray<TObjectPtr<USoundBase>> StepSounds;
	UPROPERTY() TMap<FName, TObjectPtr<USoundBase>> Interface;
	FDelegateHandle MapLoaded;
};
