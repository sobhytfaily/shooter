#include "FillLight.h"
#include "Shooter/Loadout/GunStage.h"
#include "Shooter/ShooterCharacter.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
	// How bright, as a share of the map's own sun
	TAutoConsoleVariable<float> FillShare(TEXT("Shooter.Fill"), 0.20f, TEXT("Light on fighters in the shade, as a share of the sun (0 = none)"));
	constexpr float Least = 1.5f;   // a night map has next to no sun
}

bool UFillLight::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UFillLight::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC == nullptr || PC->PlayerCameraManager == nullptr) return;

	// Everybody who is there now, with whatever they carry
	bool bAnybody = false;
	auto Reach = [](AActor* Who)
	{
		Who->ForEachComponent<UMeshComponent>(false, [](UMeshComponent* Each)
		{
			if (Each->IsRegistered() && Each->LightingChannels.bChannel0 && !Each->LightingChannels.bChannel1) Each->SetLightingChannels(true, true, Each->LightingChannels.bChannel2);
		});
	};
	for (TActorIterator<AShooterCharacter> It(World); It; ++It)
	{
		bAnybody = true;
		Reach(*It);
		It->ForEachAttachedActors([&](AActor* Held) { Reach(Held); return true; });
	}
	if (!bAnybody) return;

	if (Lamp == nullptr)
	{
		Sun = 0.f;
		for (TActorIterator<ADirectionalLight> It(World); It; ++It) if (It->GetLightComponent()->IsVisible()) Sun = FMath::Max(Sun, It->GetLightComponent()->Intensity);
		FActorSpawnParameters Quiet;
		Quiet.ObjectFlags |= RF_Transient;
		Lamp = World->SpawnActor<ADirectionalLight>(Quiet);
		if (Lamp == nullptr) return;
		UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Lamp->GetLightComponent());
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetLightingChannels(false, true, false);
		Light->SetSpecularScale(0.f);
		Light->SetIndirectLightingIntensity(0.f);
		Light->SetAffectGlobalIllumination(false);
		Light->SetVolumetricScatteringIntensity(0.f);
		Light->SetAtmosphereSunLight(false);
		Light->SetForwardShadingPriority(-1);
		Light->SetLightColor(FLinearColor(1.f, 0.97f, 0.93f));
	}
	// The gun on the weapons page has lamps of its own
	const bool bStage = !!TActorIterator<AGunStage>(World);
	Lamp->GetLightComponent()->SetVisibility(!bStage && FillShare.GetValueOnGameThread() > 0.f);
	Lamp->GetLightComponent()->SetIntensity(FMath::Max(Sun, Least) * FillShare.GetValueOnGameThread());
	Lamp->SetActorRotation(PC->PlayerCameraManager->GetCameraRotation() + FRotator(-22.f, 14.f, 0.f));
}
