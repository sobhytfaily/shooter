// How somebody was killed, as the host saw it: for the tasks of the day. The names are those of the server (docs/levels/server/quests.py).

#pragma once

#include "CoreMinimal.h"

namespace KillHow
{
	enum : uint16
	{
		Far = 1 << 0, Close = 1 << 1, Slide = 1 << 2, Air = 1 << 3, Lean = 1 << 4, NoScope = 1 << 5,
		Hurt = 1 << 6,       // the killer was almost dead
		Payback = 1 << 7,    // of the one who had killed them last
		First = 1 << 8,      // nobody had died in this match
		Leader = 1 << 9,     // the one in first place
		Smoke = 1 << 10,     // through a cloud
		Planted = 1 << 11,   // the bomb was ticking
	};
	inline const TCHAR* const Names[] = { TEXT("far"), TEXT("close"), TEXT("slide"), TEXT("air"), TEXT("lean"), TEXT("noscope"), TEXT("hurt"), TEXT("payback"), TEXT("first"), TEXT("leader"), TEXT("smoke"), TEXT("planted") };
	constexpr float FarFrom = 3500.f, CloseTo = 600.f, HurtBelow = 0.3f;
}
