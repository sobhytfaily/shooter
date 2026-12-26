// What glows in the window of a sight: each sight has its own. Set by docs/weapons/attachment_stats.py

#pragma once

#include "CoreMinimal.h"

struct FHudPaint;

struct FSightReticle
{
	/** Round Mid, which is where the shot goes. Unit: how big a pixel of the drawing is. The designs called Scope... are for zoomed glass,
	 *  whose opening is 150 of them. No name, or one that is not known: a plain dot */
	static void Paint(const FHudPaint& P, int32 Layer, const FVector2f& Mid, float Unit, FName Style, const FLinearColor& Tone, float Roll = 0.f);
	/** The dark lines etched into the glass of a tube sight, in from its rim R: each design has its own, or all tubes would look the same. Zoom: only the middle of the glass is shown */
	static void PaintPosts(const FHudPaint& P, int32 Layer, const FVector2f& Mid, float R, float Thin, FName Style, float Roll = 0.f, float Zoom = 1.f);
	/** What the eye will see, as a round picture with the radius R */
	enum class EGlass : uint8 { Window, Tube, Scope };
	static void PaintGlass(const FHudPaint& P, int32 Layer, const FVector2f& Mid, float R, EGlass Glass, FName Style, const FLinearColor& Tone);
};
