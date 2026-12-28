#include "ShooterAudioSubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/PlayerCameraManager.h"
#include "Algo/AnyOf.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundMix.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogHeard, Log, All);   // log LogHeard Verbose: every sound of the sets as it plays

namespace ShooterAudio
{
	const TCHAR* Section = TEXT("Shooter.Settings");
	const TCHAR* Keys[] = { TEXT("VolumeMaster"), TEXT("VolumeEffects"), TEXT("VolumeFootsteps"), TEXT("VolumeMusic"), TEXT("VolumeInterface"), TEXT("VolumeAmbience") };
	// Master has no class of its own: it scales the others
	const TCHAR* ClassNames[] = { nullptr, TEXT("SCL_Effects"), TEXT("SCL_Footsteps"), TEXT("SCL_Music"), TEXT("SCL_Interface"), TEXT("SCL_Ambience") };
	// Crouch, aim, jog, sprint
	constexpr float StepRange[] = { 550.f, 1000.f, 2100.f, 3000.f };
	constexpr float StepVolume[] = { 0.35f, 0.6f, 1.3f, 1.8f };
	constexpr float StepLevel = 0.42f;   // the sets are cut louder than the old steps were
	constexpr float SoundSpeed = 34300.f;   // cm a second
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
	struct { float Near, Range; bool bThroughWalls; int32 Most; } const Kinds[] = {
		{ 60.f, 900.f, false, 4 },        // cases, small things
		{ 150.f, 2200.f, false, 6 },      // props that fall and break, slides
		{ 200.f, 2600.f, false, 4 },      // voices
		{ 220.f, 4200.f, false, 12 },     // bullets landing
		{ 260.f, 900.f, true, 3 },        // bullets passing
		{ 900.f, 5500.f, false, 3 },      // stones after an explosion
		{ 9000.f, 26000.f, true, 3 },     // explosions far away
		{ 3000.f, 20000.f, true, 10 },    // shots far away
		{ 700.f, 6000.f, false, 6 },      // what the houses answer to somebody else's shot
		{ 900.f, 15000.f, false, 5 },     // explosions
		{ 2600.f, 42000.f, true, 4 } };   // the bomb: all over the town
	for (int32 i = 0; i < (int32)ECarry::Num; ++i)
	{
		Carries[i] = MakeAttenuation(Kinds[i].Near, Kinds[i].Range, Kinds[i].bThroughWalls);
		if (i == (int32)ECarry::Bomb) Carries[i]->Attenuation.StereoSpread = 2600.f;   // as wide as it is, not a point
		Crowd[i] = NewObject<USoundConcurrency>(this);
		Crowd[i]->Concurrency.MaxCount = Kinds[i].Most;
		Crowd[i]->Concurrency.bLimitToOwner = false;
		Crowd[i]->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopFarthestThenOldest;
	}
	Carries[(uint8)ECarry::Echo]->Attenuation.StereoSpread = 900.f;   // comes from all around
	Carries[(uint8)ECarry::Blast]->Attenuation.StereoSpread = 400.f;
	Carries[(uint8)ECarry::Blast]->Attenuation.OcclusionVolumeAttenuation = 0.8f;
	Carries[(uint8)ECarry::Report]->Attenuation.LPFRadiusMin = 6000.f;
	// Steps, shots, reloads and voices ring a little in the place the listener stands in; menus and music never do
	for (int32 i = 1; i < Classes.Num(); ++i)
	{
		if (Classes[i] == nullptr) continue;
		const bool bWorld = i == (int32)EShooterVolume::Effects || i == (int32)EShooterVolume::Footsteps;
		Classes[i]->Properties.bReverb = bWorld;
		Classes[i]->Properties.Default2DReverbSendAmount = bWorld ? 0.5f : 0.f;
	}
	struct { float Decay, HF, Density, Gain, Early, EarlyDelay, Late, LateDelay; } const Places[] = {
		{ 0.7f, 0.45f, 0.5f, 0.02f, 0.02f, 0.02f, 0.2f, 0.03f },        // open ground: dry
		{ 1.2f, 0.4f, 0.6f, 0.05f, 0.05f, 0.06f, 0.5f, 0.08f },         // between houses: hardly more, it is still under the sky
		{ 0.45f, 0.7f, 1.f, 0.28f, 0.5f, 0.004f, 1.f, 0.008f },         // a room
		{ 1.9f, 0.6f, 1.f, 0.42f, 0.3f, 0.018f, 1.2f, 0.028f } };       // a hall
	for (int32 i = 0; i < NumRooms; ++i)
	{
		UReverbEffect* Made = Rooms[i] = NewObject<UReverbEffect>(this);
		Made->DecayTime = Places[i].Decay;
		Made->DecayHFRatio = Places[i].HF;
		Made->Density = Places[i].Density;
		Made->Diffusion = 0.9f;
		Made->Gain = Places[i].Gain;
		Made->GainHF = 0.75f;
		Made->ReflectionsGain = Places[i].Early;
		Made->ReflectionsDelay = Places[i].EarlyDelay;
		Made->LateGain = Places[i].Late;
		Made->LateDelay = Places[i].LateDelay;
	}
	// Holds everything together: a blast presses the rest down for a moment, and nothing ever breaks up
	Glue = NewObject<USubmixEffectDynamicsProcessorPreset>(this);
	FSubmixEffectDynamicsProcessorSettings Press;
	Press.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Compressor;
	Press.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
	Press.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak;
	Press.ThresholdDb = -7.f;
	Press.Ratio = 6.f;
	Press.KneeBandwidthDb = 8.f;
	Press.LookAheadMsec = 4.f;
	Press.AttackTimeMsec = 4.f;
	Press.ReleaseTimeMsec = 140.f;
	Glue->SetSettings(Press);
	LoadSets();
	SetMuteInBackground(GetMuteInBackground());
	ShooterBindings::Initialize();   // the earliest place with the settings loaded
	MapLoaded = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UShooterAudioSubsystem::Apply);
}

void UShooterAudioSubsystem::LoadSets()
{
	if (IsRunningDedicatedServer()) return;
	// Whatever lies in the folder is a take: adding one needs no code
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
#if WITH_EDITOR
	Registry.ScanPathsSynchronous({ TEXT("/Game/Sound/Pro"), TEXT("/Game/Sound/Knife"), TEXT("/Game/Sound/Hands") });
#endif
	TArray<FAssetData> Found;
	Registry.GetAssetsByPath(TEXT("/Game/Sound/Pro"), Found);
	Registry.GetAssetsByPath(TEXT("/Game/Sound/Knife"), Found);   // Knife_Draw_1, Knife_Swing_1..4, Knife_Stab_1..2, Knife_HitBody_1..3, Knife_HitWall_1..3, Knife_Away_1
	Registry.GetAssetsByPath(TEXT("/Game/Sound/Hands"), Found);   // what the hands do with each gun: docs/sound/make_hands.py
	TArray<FSoftObjectPath> Paths;
	for (const FAssetData& Each : Found) Paths.Add(Each.ToSoftObjectPath());
	if (Paths.Num() == 0) { UE_LOG(LogHeard, Warning, TEXT("No sounds in /Game/Sound/Pro")); return; }
	// In the background: they are there long before the first match
	Loading = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, FStreamableDelegate::CreateWeakLambda(this, [this, Paths]
	{
		for (const FSoftObjectPath& Path : Paths)
		{
			USoundBase* Sound = Cast<USoundBase>(Path.ResolveObject());
			FString Name = Path.GetAssetName(), Number;
			if (Sound == nullptr || !(Name.RemoveFromStart(TEXT("SW_")) || Name.StartsWith(TEXT("Knife_"))) || !Name.Split(TEXT("_"), &Name, &Number, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) continue;
			Sets.FindOrAdd(*Name).Takes.Add(Sound);
		}
		UE_LOG(LogHeard, Log, TEXT("%d sounds in %d sets"), Paths.Num(), Sets.Num());
		Loading.Reset();
	}));
}

void UShooterAudioSubsystem::Deinitialize()
{
	if (Loading) Loading->CancelHandle();
	Loading.Reset();
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoaded);
	Super::Deinitialize();
}

UShooterAudioSubsystem* UShooterAudioSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UShooterAudioSubsystem>() : nullptr;
}

USoundAttenuation* UShooterAudioSubsystem::MakeAttenuation(float Near, float Range, bool bThroughWalls)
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
	A.bEnableOcclusion = !bThroughWalls;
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
	auto Heard = [this, World](EShooterVolume Group) { return Quiet != World || Group == EShooterVolume::Music || Group == EShooterVolume::Interface ? 1.f : 0.f; };
	for (int32 i = 1; i < Classes.Num(); ++i)
	{
		if (Classes[i]) UGameplayStatics::SetSoundMixClassOverride(World, Mix, Classes[i], Master * FMath::Square(GetVolume((EShooterVolume)i)) * ((EShooterVolume)i == EShooterVolume::Interface ? 1.f : 1.f - 0.9f * Deaf) * Heard((EShooterVolume)i) * ((EShooterVolume)i == EShooterVolume::Music ? Ducked : 1.f), 1.f, 0.05f, false);
	}
	UGameplayStatics::PushSoundMixModifier(World, Mix);
	if (Glue && World->GetNetMode() != NM_DedicatedServer)
	{
		UAudioMixerBlueprintLibrary::RemoveMasterSubmixEffect(World, Glue);
		UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(World, Glue);
		if (!World->GetTimerManager().IsTimerActive(RoomTimer))
		{
			Room = NumRooms;
			World->GetTimerManager().SetTimer(RoomTimer, this, &UShooterAudioSubsystem::FeelRoom, 0.3f, true);
		}
	}
}

void UShooterAudioSubsystem::SetQuiet(UWorld* World, bool bQuiet)
{
	Quiet = bQuiet ? World : nullptr;
	Apply(World);
}

bool UShooterAudioSubsystem::IsRoofed(const FVector& At, const AActor* Ignored) const
{
	const UWorld* World = GetWorld();
	if (World == nullptr) return false;
	// Straight up and leaning four ways: a ceiling is above all of it. Branches, wires and a balcony's edge are not a ceiling
	int32 Num = 0;
	for (int32 i = 0; i < 5; ++i)
	{
		const FVector Up = i == 0 ? FVector::UpVector : FRotator(48.f, i * 90.f + 20.f, 0.f).Vector();
		FHitResult Hit;
		if (!World->LineTraceSingleByObjectType(Hit, At, At + Up * 1400.f, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(Roof), false, Ignored))) continue;
		const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Hit.GetComponent());
		const FString Name = Part ? GetNameSafe(Part->GetStaticMesh()) : FString();
		if (Name.Contains(TEXT("Tree")) || Name.Contains(TEXT("Bush")) || Name.Contains(TEXT("Plant")) || Name.Contains(TEXT("Wire")) || Name.Contains(TEXT("Tent")) || Name.Contains(TEXT("SM_Veh_")) || Name.Contains(TEXT("Net_"))) continue;
		UE_LOG(LogHeard, VeryVerbose, TEXT("above %d: %s"), i, *Name);
		++Num;
	}
	return Num >= 4;
}

int32 UShooterAudioSubsystem::CountWalls(const FVector& At, const AActor* Ignored, int32 Looks, float& Mean) const
{
	constexpr float Reach = 2200.f;
	int32 Num = 0;
	float Sum = 0.f;
	for (int32 i = 0; i < Looks; ++i)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, At, At + FRotator(4.f, i * 360.f / Looks, 0.f).Vector() * Reach, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(Room), false, Ignored))) continue;
		++Num;
		Sum += Hit.Distance;
	}
	Mean = Num > 0 ? Sum / Num : Reach;
	return Num;
}

void UShooterAudioSubsystem::FeelRoom()
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC == nullptr || PC->PlayerCameraManager == nullptr) return;
	const FVector Ear = PC->PlayerCameraManager->GetCameraLocation();
	const bool bRoof = IsRoofed(Ear, PC->GetPawn());
	// Eight looks around: how many walls, and how far they are
	float Mean = 0.f;
	const int32 Num = CountWalls(Ear, PC->GetPawn(), 8, Mean);
	// A hangar's walls are out of reach and its door stands open: below a real ceiling a few of them are enough
	const uint8 Now = bRoof && Num >= 3 ? (Num >= 6 && Mean < 650.f ? Small : Hall) : Num >= 6 ? Street : Open;
	if (Now == Room) return;
	Room = Now;
	static const TCHAR* Names[] = { TEXT("open"), TEXT("street"), TEXT("room"), TEXT("hall") };
	UE_LOG(LogHeard, Verbose, TEXT("place %s: %d walls, %.0f cm, roof %d"), Names[Room], Num, Mean, bRoof);
	UGameplayStatics::ActivateReverbEffect(World, Rooms[Room], TEXT("Room"), 1.f, 1.f, 0.35f);
}

FName UShooterAudioSubsystem::SetOf(const TCHAR* What, const AWeapon* Gun) const
{
	if (Gun == nullptr) return NAME_None;
	const FName Own = *FString::Printf(TEXT("%s_%s"), What, *Gun->GetVoice().ToString());
	if (Sets.Contains(Own)) return Own;
	const FName Shared = *FString::Printf(TEXT("%s_%s"), What, Gun->GetVoiceFamily());
	return Sets.Contains(Shared) ? Shared : NAME_None;
}

bool UShooterAudioSubsystem::PlayGun(AShooterCharacter* Who, const AWeapon* Gun, const TCHAR* What, float Volume, float OwnVolume, float Pitch)
{
	const FName Set = SetOf(What, Gun);
	if (Set.IsNone()) return false;
	PlayBody(Who, Set, Volume, OwnVolume, ECarry::Close, Pitch);
	return true;
}

void UShooterAudioSubsystem::PlayShot(AWeapon* Gun, USoundBase* Shot, float Volume, float Pitch)
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (Gun == nullptr || Shot == nullptr || PC == nullptr || PC->PlayerCameraManager == nullptr || Gun->GetNetMode() == NM_DedicatedServer) return;
	const APawn* Shooter = Cast<APawn>(Gun->GetOwner());
	// Bots are locally controlled on the host and must stay in 3D
	const bool bOwn = Shooter && Shooter->IsLocallyControlled() && Shooter->IsPlayerControlled();
	const FVector Ear = PC->PlayerCameraManager->GetCameraLocation(), Muzzle = Gun->GetMuzzleLocation();
	const float Away = bOwn ? 0.f : FVector::Dist(Ear, Muzzle);
	// Out of the shooter's own body, or it stands in the way of its own sound
	const FVector At = Muzzle + (Ear - Muzzle).GetSafeNormal() * FMath::Min(60.f, Away * 0.3f);
	if (bOwn) UGameplayStatics::PlaySound2D(World, Shot, Volume, Pitch);
	else UGameplayStatics::PlaySoundAtLocation(World, Shot, At, FRotator::ZeroRotator, Volume * FMath::Lerp(1.f, 0.5f, FMath::SmoothStep(2500.f, 7000.f, Away)), Pitch);

	// Far away the crack is gone; what is left is a dull report, and it takes its time
	const float Far = FMath::SmoothStep(1600.f, 5200.f, Away);
	const FName Report = Far > 0.03f ? SetOf(TEXT("Far"), Gun) : NAME_None;
	if (!Report.IsNone())
	{
		FTimerHandle Later;
		World->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, Report, At, Far, Volume = Volume * (Gun->IsSilenced() ? 0.3f : 1.f)] { PlayWorld(Report, At, Far * Volume, ECarry::Report); }), FMath::Clamp(Away / ShooterAudio::SoundSpeed, 0.01f, 0.45f), false);
	}

	// What the place answers. Each shot takes over from the one before: a burst is one long roll that rings out at its end
	if (Gun->BurstTail) return;   // brings its own
	const float Share = (Gun->IsSilenced() ? 0.35f : 1.f) * (bOwn ? 1.f : 0.9f * (1.f - FMath::SmoothStep(1800.f, 5000.f, Away)));
	if (Share < 0.05f) return;
	float Mean = 0.f;
	const bool bIn = bOwn ? Room == Small || Room == Hall : IsRoofed(Muzzle, Shooter) && CountWalls(Muzzle, Shooter, 4, Mean) >= 2;
	if (!bIn && Shot->GetDuration() > 2.f) return;   // recorded outside, with its own long tail
	// Outside only one soft breath, a little more between houses. Never single repeats: they were heard as a second, strange shot
	const float Answer = Share * (bIn ? 0.28f : Room == Street ? 0.5f : 0.38f);
	const FName Big = Answer > 0.03f && bIn && Room == Hall && Away < 3500.f ? SetOf(TEXT("Hall"), Gun) : NAME_None;
	const FName Set = !Big.IsNone() ? Big : Answer > 0.03f ? SetOf(bIn ? TEXT("In") : TEXT("Out"), Gun) : NAME_None;
	USoundBase* Sound = Set.IsNone() ? nullptr : Take(Set);
	if (Sound == nullptr) return;
	if (UAudioComponent* Before = Gun->Echo.Get(); Before && Before->IsPlaying()) Before->FadeOut(0.1f, 0.f);
	const float Loud = Answer * Volume * FMath::FRandRange(0.88f, 1.f), Tone = FMath::FRandRange(0.96f, 1.04f);
	Gun->Echo = bOwn ? UGameplayStatics::SpawnSound2D(World, Sound, Loud, Tone) : UGameplayStatics::SpawnSoundAtLocation(World, Sound, At, FRotator::ZeroRotator, Loud, Tone, 0.f, Carries[(uint8)ECarry::Echo], Crowd[(uint8)ECarry::Echo]);
	UE_LOG(LogHeard, Verbose, TEXT("%s %.2f at %.0f%s"), *Sound->GetName(), Loud, Away, bOwn ? TEXT(" own") : TEXT(""));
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

const TCHAR* UShooterAudioSubsystem::FloorUnder(const AShooterCharacter* Who)
{
	if (Who->IsClimbing()) return TEXT("Metal");
	FHitResult Hit;
	const FVector Start = Who->GetActorLocation();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(StepSurface), true, Who);
	if (!Who->GetWorld()->LineTraceSingleByChannel(Hit, Start, Start - FVector(0.f, 0.f, 160.f), ECC_Visibility, Params)) return TEXT("Stone");
	const UPrimitiveComponent* Part = Hit.GetComponent();
	if (Part == nullptr) return TEXT("Stone");
	// The maps have no physical surfaces: the names of the mesh and its material say what it is. The green middle of the maps is one
	// SM_FloatingIsland with grass on top; its first material is the rock below
	FString Name = Part->GetClass()->GetName() + TEXT(" ") + Part->GetName();
	if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Part)) Name += TEXT(" ") + GetNameSafe(Static->GetStaticMesh());
	if (Part->GetNumMaterials() > 0) Name += TEXT(" ") + GetNameSafe(Part->GetMaterial(0));
	// The first line that fits wins
	struct FWords { const TCHAR* Floor; std::initializer_list<const TCHAR*> Words; };
	static const FWords Floors[] = {
		{ TEXT("Wood"), { TEXT("Wood"), TEXT("Plank"), TEXT("Pallet"), TEXT("Crate"), TEXT("Shack"), TEXT("Table"), TEXT("Desk"), TEXT("Bench"), TEXT("Shelf"), TEXT("Log_") } },
		{ TEXT("Metal"), { TEXT("Metal"), TEXT("Steel"), TEXT("Container"), TEXT("Tank"), TEXT("Vehicle"), TEXT("Truck"), TEXT("Veh_"), TEXT("Grate"), TEXT("Ladder"), TEXT("Corrugated"), TEXT("Catwalk"), TEXT("Hangar_Stairs"), TEXT("Locker") } },
		{ TEXT("Gravel"), { TEXT("Gravel"), TEXT("Rubble"), TEXT("Debris"), TEXT("Crater") } },
		{ TEXT("Grass"), { TEXT("Grass"), TEXT("Moss"), TEXT("FloatingIsland"), TEXT("Forest"), TEXT("Leaves"), TEXT("Bush") } },
		{ TEXT("Dirt"), { TEXT("Dirt"), TEXT("Mud"), TEXT("Trench") } },
		{ TEXT("Stone"), { TEXT("Runway"), TEXT("Road"), TEXT("Asphalt"), TEXT("Concrete"), TEXT("Pavement"), TEXT("Sidewalk"), TEXT("Tarmac") } },
		{ TEXT("Sand"), { TEXT("Landscape"), TEXT("Sand"), TEXT("Dune"), TEXT("Desert"), TEXT("Ground"), TEXT("Terrain"), TEXT("Env_") } } };
	const TCHAR* Floor = TEXT("Stone");
	for (const FWords& Each : Floors)
	{
		if (!Algo::AnyOf(Each.Words, [&Name](const TCHAR* Word) { return Name.Contains(Word); })) continue;
		Floor = Each.Floor;
		break;
	}
	UE_LOG(LogHeard, Verbose, TEXT("floor %s: %s"), Floor, *Name);
	return Floor;
}

USoundBase* UShooterAudioSubsystem::Another(USoundBase* Sound)
{
	if (Sound == nullptr) return nullptr;
	FString Name = Sound->GetName(), Number;
	if (!Name.RemoveFromStart(TEXT("SW_"))) return Sound;
	if (HasSet(*Name)) return Take(*Name);
	return Name.Split(TEXT("_"), &Name, &Number, ESearchCase::CaseSensitive, ESearchDir::FromEnd) && Number.IsNumeric() && HasSet(*Name) ? Take(*Name) : Sound;
}

USoundBase* UShooterAudioSubsystem::Take(FName Set)
{
	FSoundTakes* Found = Sets.Find(Set);
	if (Found == nullptr || Found->Takes.Num() == 0) return nullptr;
	int32 Next = FMath::RandHelper(Found->Takes.Num());
	if (Next == Found->Last) Next = (Next + 1) % Found->Takes.Num();
	Found->Last = Next;
	return Found->Takes[Next];
}

void UShooterAudioSubsystem::PlayWorld(FName Set, const FVector& At, float Volume, ECarry Carry, float Pitch, UAudioComponent** Held)
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC == nullptr || PC->PlayerCameraManager == nullptr || Volume <= 0.f) return;
	const FSoundAttenuationSettings& Reach = Carries[(uint8)Carry]->Attenuation;
	const float Away = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At);
	if (Away > Reach.AttenuationShapeExtents.X + Reach.FalloffDistance) return;
	USoundBase* Sound = Take(Set);
	if (Sound == nullptr) return;
	UE_LOG(LogHeard, Verbose, TEXT("%s %.2f at %.0f"), *Sound->GetName(), Volume, Away);
	const float Loud = Volume * FMath::FRandRange(0.88f, 1.f), Tone = Pitch * FMath::FRandRange(0.96f, 1.04f);
	if (Held) *Held = UGameplayStatics::SpawnSoundAtLocation(World, Sound, At, FRotator::ZeroRotator, Loud, Tone, 0.f, Carries[(uint8)Carry], Crowd[(uint8)Carry]);
	else UGameplayStatics::PlaySoundAtLocation(World, Sound, At, FRotator::ZeroRotator, Loud, Tone, 0.f, Carries[(uint8)Carry], Crowd[(uint8)Carry]);
}

void UShooterAudioSubsystem::PlayBody(AShooterCharacter* Who, FName Set, float Volume, float OwnVolume, ECarry Carry, float Pitch, UAudioComponent** Held)
{
	if (Who == nullptr || Who->GetNetMode() == NM_DedicatedServer) return;
	if (!Who->IsLocallyControlled() || !Who->IsPlayerControlled())
	{
		PlayWorld(Set, Who->GetActorLocation(), Volume * Importance(Who), Carry, Pitch, Held);
		return;
	}
	USoundBase* Sound = Take(Set);
	if (Sound == nullptr || OwnVolume <= 0.f) return;
	UE_LOG(LogHeard, Verbose, TEXT("%s %.2f own"), *Sound->GetName(), OwnVolume);
	const float Loud = OwnVolume * FMath::FRandRange(0.88f, 1.f), Tone = Pitch * FMath::FRandRange(0.97f, 1.03f);
	if (Held) *Held = UGameplayStatics::SpawnSound2D(Who, Sound, Loud, Tone);
	else UGameplayStatics::PlaySound2D(Who, Sound, Loud, Tone);
}

void UShooterAudioSubsystem::PlayFall(const AWeapon* Gun, float Volume)
{
	if (Gun) PlayWorld(SetOf(TEXT("Fall"), Gun), Gun->GetActorLocation(), Volume, ECarry::Close);
}

bool UShooterAudioSubsystem::PlayBlast(const FVector& At, const TCHAR* Kind)
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC == nullptr || PC->PlayerCameraManager == nullptr) return false;
	const float Away = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At);
	const FName Set = *FString::Printf(TEXT("Blast_%s"), Kind);
	const bool bBig = Set == TEXT("Blast_Bomb");
	if (bBig && Sets.Contains(TEXT("Bomb_Blast")))
	{
		// Light first, then the bang, the front rushing past, and what comes down again
		const float Way = FMath::Min(Away / ShooterAudio::SoundSpeed, 0.5f), Front = Away / 4000.f;
		auto After = [this, World, At](float Seconds, const TCHAR* What, float Volume, ECarry Carry)
		{
			if (Seconds < 0.03f) { PlayWorld(What, At, Volume, Carry); return; }
			FTimerHandle Later;
			World->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, At, Volume, Carry, Name = FName(What)] { PlayWorld(Name, At, Volume, Carry); }), Seconds, false);
		};
		After(Way, TEXT("Bomb_Blast"), 1.35f, ECarry::Bomb);
		After(Way + 0.55f, TEXT("Bomb_Debris"), 0.9f, ECarry::Debris);
		if (Away > 900.f && Away < 4500.f) After(FMath::Max(0.f, Front - 0.45f), TEXT("Bomb_Wave"), 0.8f, ECarry::Bomb);
		return true;
	}
	const bool bHas = Sets.Contains(Set);
	// The ground takes some of it away: heard from a little above
	if (bHas) PlayWorld(Set, At + FVector(0.f, 0.f, 90.f), 1.7f, bBig ? ECarry::Far : ECarry::Blast);
	// Sound takes its time: the roll of a far one comes a moment after its flash
	const bool bFar = Away > 3500.f;
	FTimerHandle Later;
	World->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, At, Away, bFar]
	{
		if (bFar) PlayWorld(TEXT("Boom_Far"), At, FMath::GetMappedRangeValueClamped(FVector2D(3500.f, 7000.f), FVector2D(0.25f, 0.6f), Away), ECarry::Far);
		else PlayWorld(TEXT("Boom_Debris"), At, 0.75f, ECarry::Debris);
	}), bFar ? FMath::Clamp(Away / ShooterAudio::SoundSpeed, 0.05f, 0.4f) : 0.35f, false);
	return bHas;
}

void UShooterAudioSubsystem::PlayFlyby(const FVector& Passed, float Close)
{
	// A burst is a few snaps, not a wall of them
	const double Now = FPlatformTime::Seconds();
	if (Now - LastFlyby < 0.045) return;
	LastFlyby = Now;
	const bool bNear = Close > 0.55f;
	PlayWorld(bNear ? TEXT("Fly_Near") : TEXT("Fly_By"), Passed, bNear ? FMath::Lerp(0.6f, 1.f, (Close - 0.55f) / 0.45f) : FMath::Lerp(0.35f, 0.9f, Close / 0.55f), ECarry::Flyby, FMath::FRandRange(0.94f, 1.08f));
}

UAudioComponent* UShooterAudioSubsystem::PlayStep(AShooterCharacter* Who, EStepPace Pace)
{
	if (Who == nullptr || Who->GetWorld() == nullptr || Who->GetNetMode() == NM_DedicatedServer) return nullptr;
	const TCHAR* Floor = FloorUnder(Who);
	USoundBase* Sound = Take(*FString::Printf(TEXT("Step_%s_%s"), Floor, Pace == EStepPace::Crouch || Pace == EStepPace::Aim ? TEXT("Walk") : TEXT("Run")));
	if (Sound == nullptr) return nullptr;
	const bool bOwn = Who->IsLocallyControlled() && Who->IsPlayerControlled();
	const float Volume = ShooterAudio::StepLevel * ShooterAudio::StepVolume[(uint8)Pace] * FMath::FRandRange(0.88f, 1.f);
	const float Pitch = FMath::FRandRange(0.95f, 1.05f);
	if (bOwn) return UGameplayStatics::SpawnSound2D(Who, Sound, Volume * ShooterAudio::OwnSteps, Pitch, 0.f, StepConcurrency);
	else
	{
		const FVector Feet = Who->GetActorLocation() - FVector(0.f, 0.f, 60.f);
		return UGameplayStatics::SpawnSoundAtLocation(Who, Sound, Feet, FRotator::ZeroRotator, Volume * Importance(Who), Pitch, 0.f, StepAttenuation[(uint8)Pace], StepConcurrency);
	}
}

void UShooterAudioSubsystem::PlayLanding(AShooterCharacter* Who, float Hard)
{
	if (Who == nullptr || Who->GetWorld() == nullptr || Who->GetNetMode() == NM_DedicatedServer) return;
	USoundBase* Sound = Take(*FString::Printf(TEXT("Step_%s_Land"), FloorUnder(Who)));
	if (Sound == nullptr) return;
	const float Volume = ShooterAudio::StepLevel * FMath::Lerp(0.7f, 1.5f, Hard) * FMath::FRandRange(0.9f, 1.f), Pitch = FMath::Lerp(1.05f, 0.94f, Hard);
	if (Who->IsLocallyControlled() && Who->IsPlayerControlled()) UGameplayStatics::PlaySound2D(Who, Sound, Volume * ShooterAudio::OwnSteps, Pitch, 0.f, StepConcurrency);
	else UGameplayStatics::PlaySoundAtLocation(Who, Sound, Who->GetActorLocation() - FVector(0.f, 0.f, 60.f), FRotator::ZeroRotator, Volume * Importance(Who), Pitch, 0.f, StepAttenuation[(uint8)EStepPace::Jog], StepConcurrency);
}

UAudioComponent* UShooterAudioSubsystem::PlaySlide(AShooterCharacter* Who, float& Level)
{
	Level = 1.f;
	if (Who == nullptr || Who->GetWorld() == nullptr || Who->GetNetMode() == NM_DedicatedServer) return nullptr;
	const FString Floor = FloorUnder(Who);
	USoundBase* Sound = Take(Floor == TEXT("Grass") ? TEXT("Slide_Grass") : Floor == TEXT("Dirt") || Floor == TEXT("Sand") || Floor == TEXT("Gravel") ? TEXT("Slide_Dirt") : TEXT("Slide_Stone"));
	if (Sound == nullptr) return nullptr;
	const bool bOwn = Who->IsLocallyControlled() && Who->IsPlayerControlled();
	Level = bOwn ? 0.55f : 0.9f * Importance(Who);
	const float Tone = FMath::FRandRange(0.96f, 1.04f);
	UE_LOG(LogHeard, Verbose, TEXT("%s %.2f %s"), *Sound->GetName(), Level, bOwn ? TEXT("own") : TEXT("somebody"));
	if (bOwn) return UGameplayStatics::SpawnSound2D(Who, Sound, Level, Tone);
	// It goes along with the body: a slide is ten metres long
	return UGameplayStatics::SpawnSoundAttached(Sound, Who->GetRootComponent(), NAME_None, FVector(0.f, 0.f, -60.f), EAttachLocation::KeepRelativeOffset, true, Level, Tone, 0.f,
		Carries[(uint8)ECarry::Close], Crowd[(uint8)ECarry::Close]);
}

void UShooterAudioSubsystem::SetDeaf(float Share)
{
	Share = FMath::Clamp(Share, 0.f, 1.f);
	if (FMath::Abs(Share - Deaf) < 0.04f && !(Share == 0.f && Deaf > 0.f)) return;
	Deaf = Share;
	Apply(GetWorld());
}

void UShooterAudioSubsystem::DuckMusic(float Share, float Seconds)
{
	constexpr int32 Music = (int32)EShooterVolume::Music;
	Ducked = FMath::Clamp(Share, 0.f, 1.f);
	if (Mix && Classes[Music]) UGameplayStatics::SetSoundMixClassOverride(GetWorld(), Mix, Classes[Music], GetVolume(EShooterVolume::Master) * GetVolume(EShooterVolume::Master) * FMath::Square(GetVolume(EShooterVolume::Music)) * (1.f - 0.9f * Deaf) * Ducked, 1.f, Seconds, false);
}

void UShooterAudioSubsystem::PlayInterface(const TCHAR* Name, float Volume, float Pitch)
{
	TObjectPtr<USoundBase>& Sound = Interface.FindOrAdd(Name);
	if (Sound == nullptr) Sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Sound/Interface/%s.%s"), Name, Name));
	if (Sound) UGameplayStatics::PlaySound2D(GetWorld(), Sound, Volume, Pitch);
}
