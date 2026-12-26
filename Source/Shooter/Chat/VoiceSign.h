// The small speaker beside the name of somebody who is talking, crossed out for somebody who is muted.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/HUD/HudPaint.h"

namespace VoiceSign
{
	/** Left edge and middle height; as wide as it is high */
	inline void Draw(const FHudPaint& P, int32 L, FVector2f LeftMid, float H, const FLinearColor& C, bool bMuted = false)
	{
		const FVector2f O = LeftMid - FVector2f(0.f, H * 0.5f);
		auto At = [&O, H](float X, float Y) { return O + FVector2f(X, Y) * H; };
		P.Quad(L, { At(0.f, 0.32f), At(0.24f, 0.32f), At(0.f, 0.68f), At(0.24f, 0.68f) }, { C, C, C, C });
		P.Quad(L, { At(0.24f, 0.32f), At(0.52f, 0.08f), At(0.24f, 0.68f), At(0.52f, 0.92f) }, { C, C, C, C });
		if (bMuted)
		{
			P.Line(L, { At(0.66f, 0.34f), At(0.98f, 0.66f) }, C, 1.4f);
			P.Line(L, { At(0.98f, 0.34f), At(0.66f, 0.66f) }, C, 1.4f);
			return;
		}
		for (const float Radius : { 0.2f, 0.42f })
		{
			TArray<FVector2f> Wave;
			for (int32 i = -4; i <= 4; ++i) Wave.Add(At(0.56f + FMath::Cos(i * 0.21f) * Radius, 0.5f + FMath::Sin(i * 0.21f) * Radius));
			P.Line(L, Wave, C, 1.3f);
		}
	}
}
