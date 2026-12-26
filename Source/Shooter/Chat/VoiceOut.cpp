#include "VoiceOut.h"
#include "AudioDeviceManager.h"
#include "Engine/Engine.h"
#include "HAL/CriticalSection.h"
#include "Misc/ScopeLock.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundGenerator.h"
#include "SteamVoice.h"

/** A moment of the voice is held back, so that packets may come unevenly */
struct FVoiceStore
{
	static constexpr int32 Lead = SteamVoice::Rate / 10;
	static constexpr int32 Most = SteamVoice::Rate * 6 / 10;

	void Push(const TArray<int16>& Sound)
	{
		FScopeLock Guard(&Lock);
		if (Next > 0) { Waiting.RemoveAt(0, Next, EAllowShrinking::No); Next = 0; }
		Waiting.Append(Sound);
		// Too far behind after a hitch: skip to the present
		if (Waiting.Num() > Most) Waiting.RemoveAt(0, Waiting.Num() - Lead, EAllowShrinking::No);
		if (Waiting.Num() >= Lead) bRuns = true;
	}
	void PlayRest()
	{
		FScopeLock Guard(&Lock);
		if (Waiting.Num() > Next) bRuns = true;
	}
	void Pull(float* Out, int32 Num)
	{
		FScopeLock Guard(&Lock);
		for (int32 i = 0; i < Num; ++i)
		{
			if (bRuns && Next < Waiting.Num()) Last = Waiting[Next++] / 32768.f;
			else { bRuns = false; Last *= 0.995f; }   // runs out softly, no click
			Out[i] = Last;
		}
	}

private:
	FCriticalSection Lock;
	TArray<int16> Waiting;
	int32 Next = 0;
	bool bRuns = false;
	float Last = 0.f;
};

namespace VoiceOut
{
	class FGenerator : public ISoundGenerator
	{
	public:
		explicit FGenerator(const TSharedPtr<FVoiceStore, ESPMode::ThreadSafe>& InStore) : Store(InStore) {}
		virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override { Store->Pull(OutAudio, NumSamples); return NumSamples; }
		virtual int32 GetDesiredNumSamplesToRenderPerCallback() const override { return 512; }
	private:
		TSharedPtr<FVoiceStore, ESPMode::ThreadSafe> Store;
	};

	/** A class of its own: without one a voice would count as an effect, follow that slider and sound like the room */
	static USoundClass* Class()
	{
		static USoundClass* Voices = nullptr;
		if (Voices == nullptr)
		{
			Voices = NewObject<USoundClass>(GetTransientPackage(), TEXT("SCL_Voices"));
			Voices->AddToRoot();
			Voices->Properties.bReverb = false;
			if (FAudioDeviceManager* Devices = GEngine ? GEngine->GetAudioDeviceManager() : nullptr) Devices->RegisterSoundClass(Voices);
		}
		return Voices;
	}
}

UVoiceOut::UVoiceOut(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NumChannels = 1;
	PreferredBufferLength = 512;
	bAllowSpatialization = false;
	bIsUISound = true;
	Store = MakeShared<FVoiceStore, ESPMode::ThreadSafe>();
}

bool UVoiceOut::Init(int32& SampleRate)
{
	SampleRate = SteamVoice::Rate;
	NumChannels = 1;
	SoundClass = VoiceOut::Class();
	return true;
}

ISoundGeneratorPtr UVoiceOut::CreateSoundGenerator(const FSoundGeneratorInitParams& InParams)
{
	return MakeShared<VoiceOut::FGenerator, ESPMode::ThreadSafe>(Store);
}

void UVoiceOut::Push(const TArray<int16>& Sound) { Store->Push(Sound); }
void UVoiceOut::PlayRest() { Store->PlayRest(); }
