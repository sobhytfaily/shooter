// The voice of one other player: packets go in as they come, an even stream comes out, the same in both ears.

#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "VoiceOut.generated.h"

struct FVoiceStore;

UCLASS()
class SHOOTER_API UVoiceOut : public USynthComponent
{
	GENERATED_BODY()
public:
	UVoiceOut(const FObjectInitializer& ObjectInitializer);
	void Push(const TArray<int16>& Sound);
	/** Nothing more is coming for now: play what is there, however little */
	void PlayRest();

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& InParams) override;

private:
	TSharedPtr<FVoiceStore, ESPMode::ThreadSafe> Store;   // shared with the sound thread
};
