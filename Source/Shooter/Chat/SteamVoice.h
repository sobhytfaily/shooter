// Steam's own voice: the microphone of this machine, packed by Steam, and the voices of others unpacked again. Also Steam's word filter.
// Without Steam (editor, hidden tests) all of it quietly does nothing.

#pragma once

#include "CoreMinimal.h"

struct FUniqueNetIdRepl;

namespace SteamVoice
{
	constexpr int32 Rate = 24000;   // samples a second of an unpacked voice

	bool IsThere();
	/** The microphone is open from here... */
	void Start();
	/** ...to here. Steam keeps the last bit of a word, so read on until Read says it is over */
	void Stop();
	/** What was said since the last time. False: the microphone is shut and nothing is left */
	bool Read(TArray<uint8>& Packed);
	bool Unpack(const TArray<uint8>& Packed, TArray<int16>& Sound);

	/** The words as this player wants to see them, by the filter in their Steam account */
	FString Filter(const FString& Text, const FUniqueNetIdRepl& From);
}
