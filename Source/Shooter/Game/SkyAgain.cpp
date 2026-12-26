#include "SkyAgain.h"
#include "Components/SkyLightComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace SkyAgain
{
	// Seconds after the map has opened: most of them while people still choose their side, the last for slow computers
	constexpr float At[] = { 1.f, 3.f, 7.f, 14.f, 30.f };
	constexpr float Big = 10000.f;   // centimetres: a mesh of that size is the sky itself

	/** Is what the sky is made of still on its way to the graphics card? */
	bool IsComing(const UWorld* World)
	{
		for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
			if (It->GetWorld() == World && It->IsRegistered() && It->Bounds.SphereRadius > Big && It->IsPSOPrecaching()) return true;
		return false;
	}
}

void USkyAgain::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_DedicatedServer) return;
	InWorld.GetTimerManager().SetTimer(Timer, this, &USkyAgain::Again, SkyAgain::At[0], false);
}

void USkyAgain::Again()
{
	TArray<USkyLightComponent*> Skies;
	float Seen = 0.f;   // the light of the pictures before this one
	// Any actor: the sky of the older maps is a blueprint with a sky light of its own
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		USkyLightComponent* Sky = It->FindComponentByClass<USkyLightComponent>();
		if (Sky == nullptr || Sky->bRealTimeCapture || Sky->SourceType != SLS_CapturedScene) continue;
		Skies.Add(Sky);
		const FSHVectorRGB3 Light = Sky->GetIrradianceEnvironmentMap();
		Seen += Light.R.V[0] + Light.G.V[0] + Light.B.V[0];
	}
	// Every picture holds the game up for 40 ms, so there are no more of them than it takes: two in a row that show the same light, and nothing of the sky is missing
	const bool bSame = Times > 1 && Seen > 1.e-4f && FMath::Abs(Seen - Before) < 0.02f * Seen;
	const bool bComing = SkyAgain::IsComing(GetWorld());
	UE_LOG(LogTemp, Verbose, TEXT("[Sky] %d: light %.5f, before %.5f, %s"), Times, Seen, Before, bComing ? TEXT("still coming") : bSame ? TEXT("done") : TEXT("again"));
	if (Skies.IsEmpty() || (bSame && !bComing)) return;
	Before = Seen;
	for (USkyLightComponent* Sky : Skies) Sky->RecaptureSky();
	if (++Times < UE_ARRAY_COUNT(SkyAgain::At)) GetWorld()->GetTimerManager().SetTimer(Timer, this, &USkyAgain::Again, SkyAgain::At[Times] - SkyAgain::At[Times - 1], false);
}
