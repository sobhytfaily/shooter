// The bomb of Search and Destroy: carried by one attacker, dropped when they fall, planted at a site, defused or not.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Bomb.generated.h"

class AShooterCharacter;
class ABombSite;

UENUM()
enum class EBombState : uint8 { Dropped, Carried, Planted, Defused, Exploded };

/** What holding the use key would do for somebody right now */
enum class EBombUse : uint8 { None, Plant, Defuse };

UCLASS()
class SHOOTER_API ABomb : public AActor
{
	GENERATED_BODY()
public:
	ABomb();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaTime) override;

	/** The bomb of this match, on every machine. Null outside Search and Destroy */
	static ABomb* Get(const UObject* WorldContext);

	EBombState GetState() const { return State; }
	AShooterCharacter* GetCarrier() const { return State == EBombState::Carried ? Carrier : nullptr; }
	/** Who is planting or defusing, and how far (0 to 1) */
	AShooterCharacter* GetUser() const { return User; }
	float GetUseShare() const;
	/** How long the one who is at it needs */
	float GetUseLength() const { return UseLength; }
	ABombSite* GetSite() const { return Site; }
	bool IsPlanted() const { return State == EBombState::Planted; }
	EBombUse WhatCanDo(const AShooterCharacter* Who) const;

	// Server
	void GiveTo(AShooterCharacter* Who);
	/** On the floor under From, for whoever takes it */
	void LayDown(const FVector& From) { PutDown(From); SetState(EBombState::Dropped); }
	/** Until then bots leave it to the players of their team */
	float PlayersFirstUntil = 0.f;
	float PlantSeconds = 4.f;
	float DefuseSeconds = 5.f;
	float KitDefuseSeconds = 3.5f;
	/** Walking over the bomb takes it up; not while a round is being set up */
	bool bCanPickUp = true;

	static constexpr float DefuseReach = 190.f;
	static constexpr float PickUpReach = 150.f;
	/** The front of the blast runs outwards and kills whoever it comes to, until KillReach */
	static constexpr float KillReach = 3000.f;
	static constexpr float WaveSpeed = 4000.f;
	/** Seconds since it went off, below zero before */
	float GetBlastAge() const { return State == EBombState::Exploded ? BlastAge : -1.f; }
	/** Only while the blast deals its damage */
	bool IsStriking() const { return bStriking; }
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
#if !UE_BUILD_SHIPPING
	/** For the tests: planted at this place, by nobody */
	void TestPlant(const FVector& Where);
#endif

private:
	UPROPERTY(ReplicatedUsing = OnRep_State)
	EBombState State = EBombState::Dropped;
	UPROPERTY(ReplicatedUsing = OnRep_State)
	TObjectPtr<AShooterCharacter> Carrier;
	UPROPERTY(ReplicatedUsing = OnRep_State)
	TObjectPtr<AShooterCharacter> User;
	UPROPERTY(Replicated)
	float UseStart = 0.f;   // server clock
	UPROPERTY(Replicated)
	float UseLength = 1.f;
	UPROPERTY(Replicated)
	TObjectPtr<ABombSite> Site;
	UPROPERTY(ReplicatedUsing = OnRep_State)
	FVector_NetQuantize10 Ground = FVector::ZeroVector;

	UFUNCTION()
	void OnRep_State();
	void SetState(EBombState New, AShooterCharacter* NewCarrier = nullptr);
	void UpdateServer();
	void PutDown(const FVector& From);
	void LayForPlanting();
	bool bLaid = false;   // the one being planted is on the ground
	static constexpr float SettleSeconds = 0.6f;
	void Explode();
	/** Server: whoever the front has come to by now */
	void Strike(float Front);
	/** What one sees of it here. There from the start, so that nothing has to be loaded at the bang */
	class ABombBlast* Fx();
	UPROPERTY(Transient)
	TObjectPtr<ABombBlast> BlastFx;
	float BlastAge = -1.f;
	float Smashed = 0.f;    // how far the front has broken things
	bool bStriking = false;
	bool bHushed = false;   // the last second is running
	float ServerTime() const;
	class ASearchGameMode* Mode() const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class UPointLightComponent> Lamp;
	UPROPERTY()
	TObjectPtr<class USoundBase> BeepSound;
	UPROPERTY()
	TObjectPtr<class USoundAttenuation> BeepReach;
	UPROPERTY()
	TObjectPtr<USoundAttenuation> KeyReach;
	FVector LastSeen = FVector::ZeroVector;
	// Away from the keyboard with the bomb: it must not cost the whole team the round
	static constexpr float IdleSeconds = 20.f;
	FVector IdleAt = FVector::ZeroVector;
	FRotator IdleLook = FRotator::ZeroRotator;
	float IdleSince = 0.f;
	TWeakObjectPtr<AShooterCharacter> Sleeper;
	float BeepWait = 0.f;
	float KeyWait = 0.f;   // tones of the keypad while somebody works on it
	class USoundAttenuation* Reach(float Far);
	float LampGlow = 0.f;
	EBombState Shown = EBombState::Dropped;
};
