#include "ShooterAudioSubsystem.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundMix.h"

namespace ShooterAudio
{
	const TCHAR* Section = TEXT("Shooter.Settings");
	const TCHAR* Keys[] = { TEXT("VolumeMaster"), TEXT("VolumeEffects"), TEXT("VolumeFootsteps"), TEXT("VolumeMusic"), TEXT("VolumeInterface"), TEXT("VolumeAmbience") };
	// Master has no class of its own: it scales the others
	const TCHAR* ClassNames[] = { nullptr, TEXT("SCL_Effects"), TEXT("SCL_Footsteps"), TEXT("SCL_Music"), TEXT("SCL_Interface"), TEXT("SCL_Ambience") };
	// Crouch, aim, jog, sprint
	constexpr float StepRange[] = { 550.f, 1000.f, 2100.f, 3000.f };
	constexpr float StepVolume[] = { 0.35f, 0.6f, 1.3f, 1.8f };
	constexpr float OwnSteps = 0.45f;
	constexpr float TeamSteps = 0.4f;
}

void UShooterAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	using namespace ShooterAudio;
	Classes.SetNum((int32)EShooterVolume::Num);
	for (int32 i = 1; i < (int32)EShooterVolume::Num; ++i)
	{
		Classes[i] = LoadObject<USoundClass>(nullptr, *FString::Printf(TEXT("/Game/Sound/Mix/%s.%s"), ClassNames[i], ClassNames[i]));
	}
	Mix = NewObject<USoundMix>(this);
	Mix->FadeInTime = 0.f;
	Mix->FadeOutTime = 0.f;
	for (int32 i = 0; i < (int32)EStepPace::Num; ++i) StepAttenuation[i] = MakeAttenuation(120.f, StepRange[i]);
	BodyAttenuation = MakeAttenuation(150.f, 1800.f);
	StepConcurrency = NewObject<USoundConcurrency>(this);
	StepConcurrency->Concurrency.MaxCount = 10;
	StepConcurrency->Concurrency.bLimitToOwner = false;
	StepConcurrency->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopFarthestThenOldest;
	for (const TCHAR* Path : { TEXT("/Game/Sound/Footsteps/SCue_FS_Grass.SCue_FS_Grass"), TEXT("/Game/Sound/Footsteps/SCue_FS_Tile.SCue_FS_Tile"), TEXT("/Game/Sound/Footsteps/SCue_FS_Metal.SCue_FS_Metal") })
	{
		StepSounds.Add(LoadObject<USoundBase>(nullptr, Path));
	}
	SetMuteInBackground(GetMuteInBackground());
	ShooterBindings::Initialize();   // the earliest place with the settings loaded
	MapLoaded = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UShooterAudioSubsystem::Apply);
}

void UShooterAudioSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoaded);
	Super::Deinitialize();
}

UShooterAudioSubsystem* UShooterAudioSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UShooterAudioSubsystem>() : nullptr;
}

USoundAttenuation* UShooterAudioSubsystem::MakeAttenuation(float Near, float Range)
{
	USoundAttenuation* Made = NewObject<USoundAttenuation>(this);
	FSoundAttenuationSettings& A = Made->Attenuation;
	A.bAttenuate = true;
	A.bSpatialize = true;
	// Even steps in loudness for even steps in distance: near and far are easy to tell apart
	A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
	A.dBAttenuationAtMax = -38.f;
	A.AttenuationShape = EAttenuationShape::Sphere;
	A.AttenuationShapeExtents = FVector(Near, 0.f, 0.f);
	A.FalloffDistance = Range;
	A.StereoSpread = 20.f;   // a clear direction
	// Duller with distance
	A.bAttenuateWithLPF = true;
	A.LPFRadiusMin = Range * 0.3f;
	A.LPFRadiusMax = Range;
	A.LPFFrequencyAtMin = 20000.f;
	A.LPFFrequencyAtMax = 2600.f;
	// Muffled through walls and floors
	A.bEnableOcclusion = true;
	A.OcclusionTraceChannel = ECC_Visibility;
	A.OcclusionLowPassFilterFrequency = 1500.f;
	A.OcclusionVolumeAttenuation = 0.55f;
	A.OcclusionInterpolationTime = 0.1f;
	A.bUseComplexCollisionForOcclusion = false;
	return Made;
}

float UShooterAudioSubsystem::GetVolume(EShooterVolume Group)
{
	float Volume = Group == EShooterVolume::Music ? 0.8f : 1.f;
	if (GConfig) GConfig->GetFloat(ShooterAudio::Section, ShooterAudio::Keys[(uint8)Group], Volume, GGameUserSettingsIni);
	return FMath::Clamp(Volume, 0.f, 1.f);
}

void UShooterAudioSubsystem::SetVolume(EShooterVolume Group, float Volume)
{
	if (GConfig) GConfig->SetFloat(ShooterAudio::Section, ShooterAudio::Keys[(uint8)Group], FMath::Clamp(Volume, 0.f, 1.f), GGameUserSettingsIni);
	Apply(GetWorld());
}

bool UShooterAudioSubsystem::GetMuteInBackground()
{
	bool bMute = false;
	if (GConfig) GConfig->GetBool(ShooterAudio::Section, TEXT("MuteInBackground"), bMute, GGameUserSettingsIni);
	return bMute;
}

void UShooterAudioSubsystem::SetMuteInBackground(bool bMute)
{
	if (GConfig) GConfig->SetBool(ShooterAudio::Section, TEXT("MuteInBackground"), bMute, GGameUserSettingsIni);
	FApp::SetUnfocusedVolumeMultiplier(bMute ? 0.f : 1.f);
}

void UShooterAudioSubsystem::Apply(UWorld* World)
{
	if (World == nullptr || !World->IsGameWorld() || Mix == nullptr) return;
	// Squared: a slider at half sounds about half as loud
	const float Master = FMath::Square(GetVolume(EShooterVolume::Master));
	for (int32 i = 1; i < Classes.Num(); ++i)
	{
		if (Classes[i]) UGameplayStatics::SetSoundMixClassOverride(World, Mix, Classes[i], Master * FMath::Square(GetVolume((EShooterVolume)i)) * ((EShooterVolume)i == EShooterVolume::Interface ? 1.f : 1.f - 0.9f * Deaf), 1.f, 0.05f, false);
	}
	UGameplayStatics::PushSoundMixModifier(World, Mix);
}

EStepPace UShooterAudioSubsystem::PaceOf(const AShooterCharacter* Who)
{
	if (Who->IsSprinting()) return EStepPace::Sprint;
	if (Who->bIsCrouched) return EStepPace::Crouch;
	return Who->IsAimingConst() ? EStepPace::Aim : EStepPace::Jog;
}

float UShooterAudioSubsystem::Importance(const AShooterCharacter* Who)
{
	const APlayerController* PC = Who->GetWorld() ? Who->GetWorld()->GetFirstPlayerController() : nullptr;
	const AShooterPlayerState* Mine = PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr;
	const AShooterPlayerState* Theirs = Who->GetPlayerState<AShooterPlayerState>();
	const bool bTeam = Mine && Theirs && Mine != Theirs && Mine->GetTeam() != ETeam::ET_NoTeam && Mine->GetTeam() == Theirs->GetTeam();
	return bTeam ? ShooterAudio::TeamSteps : 1.f;
}

UShooterAudioSubsystem::ESurface UShooterAudioSubsystem::SurfaceUnder(const AShooterCharacter* Who)
{
	if (Who->IsClimbing()) return ESurface::Metal;
	FHitResult Hit;
	const FVector Start = Who->GetActorLocation();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(StepSurface), false, Who);
	if (!Who->GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0.f, 0.f, 160.f), ECC_Visibility, Params)) return ESurface::Hard;
	const UPrimitiveComponent* Part = Hit.GetComponent();
	if (Part == nullptr) return ESurface::Hard;
	// The maps have no physical surfaces: the names of the mesh and its material say what it is
	FString Name = Part->GetClass()->GetName() + TEXT(" ") + Part->GetName();
	if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Part)) Name += TEXT(" ") + GetNameSafe(Static->GetStaticMesh());
	if (Part->GetNumMaterials() > 0) Name += TEXT(" ") + GetNameSafe(Part->GetMaterial(0));
	for (const TCHAR* Word : { TEXT("Metal"), TEXT("Steel"), TEXT("Container"), TEXT("Tank"), TEXT("Vehicle"), TEXT("Truck"), TEXT("Veh_"), TEXT("Grate"), TEXT("Ladder"), TEXT("Corrugated"), TEXT("Catwalk") })
	{
		if (Name.Contains(Word)) return ESurface::Metal;
	}
	for (const TCHAR* Word : { TEXT("Landscape"), TEXT("Sand"), TEXT("Dirt"), TEXT("Ground"), TEXT("Terrain"), TEXT("Grass"), TEXT("Dune"), TEXT("Rubble"), TEXT("Env_") })
	{
		if (Name.Contains(Word)) return ESurface::Soft;
	}
	return ESurface::Hard;
}

void UShooterAudioSubsystem::PlayStep(AShooterCharacter* Who, EStepPace Pace)
{
	if (Who == nullptr || Who->GetWorld() == nullptr || Who->GetNetMode() == NM_DedicatedServer) return;
	const int32 Surface = (int32)SurfaceUnder(Who);
	USoundBase* Sound = StepSounds.IsValidIndex(Surface) ? StepSounds[Surface].Get() : nullptr;
	if (Sound == nullptr) return;
	const bool bOwn = Who->IsLocallyControlled() && Who->IsPlayerControlled();
	// The three sets are recorded at different levels
	static const float Level[] = { 1.25f, 1.f, 0.85f };
	const float Volume = ShooterAudio::StepVolume[(uint8)Pace] * Level[Surface] * FMath::FRandRange(0.88f, 1.f);
	const float Pitch = FMath::FRandRange(0.95f, 1.05f);
	if (bOwn) UGameplayStatics::PlaySound2D(Who, Sound, Volume * ShooterAudio::OwnSteps, Pitch, 0.f, StepConcurrency);
	else
	{
		const FVector Feet = Who->GetActorLocation() - FVector(0.f, 0.f, 60.f);
		UGameplayStatics::PlaySoundAtLocation(Who, Sound, Feet, FRotator::ZeroRotator, Volume * Importance(Who), Pitch, 0.f, StepAttenuation[(uint8)Pace], StepConcurrency);
	}
}

void UShooterAudioSubsystem::SetDeaf(float Share)
{
	Share = FMath::Clamp(Share, 0.f, 1.f);
	if (FMath::Abs(Share - Deaf) < 0.04f && !(Share == 0.f && Deaf > 0.f)) return;
	Deaf = Share;
	Apply(GetWorld());
}

void UShooterAudioSubsystem::PlayInterface(const TCHAR* Name, float Volume, float Pitch)
{
	TObjectPtr<USoundBase>& Sound = Interface.FindOrAdd(Name);
	if (Sound == nullptr) Sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Sound/Interface/%s.%s"), Name, Name));
	if (Sound) UGameplayStatics::PlaySound2D(GetWorld(), Sound, Volume, Pitch);
}
