// Urban Assault UI theme: one place for the look of every menu and HUD widget.
// The Blueprint widgets keep their layout; ApplyToTree restyles their buttons, text, checkboxes, sliders and
// progress bars at runtime, so the whole game shares one tactical look: soft dark gradients that fade into the scene,
// thin amber accent lines, tab-style buttons with an amber edge bar, and outlined text.
// The gradients are small textures generated in code (no assets), so all of it can be edited from any machine.
// Lives in the MultiplayerSessions plugin so the main menu (plugin) and the game module can both use it.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateTypes.h"

class UUserWidget;
class UWidget;
class UBorder;
class UTextBlock;
class UButton;
class UTexture2D;

// Which side of a backing fade is solid; the other side dissolves into the scene
enum class EUIFade : uint8
{
	FromLeft,   // solid at the left (screen-left HUD elements)
	FromRight,  // solid at the right (screen-right HUD elements)
	Center      // solid in the middle, fading out both ways (centred elements)
};

struct MULTIPLAYERSESSIONS_API FShooterUITheme
{
	// Palette
	static const FLinearColor Accent;      // amber
	static const FLinearColor AccentSoft;  // amber, translucent
	static const FLinearColor Glass;       // near-black translucent
	static const FLinearColor GlassLight;  // faint white (separators)
	static const FLinearColor Text;        // warm white
	static const FLinearColor TextMuted;   // grey labels
	static const FLinearColor Danger;      // red
	static const FLinearColor Green;       // green team
	static const FLinearColor Grey;        // grey team

	// Tab button: dark gradient with an amber edge bar; hover fills amber. bPrimary = solid amber call-to-action.
	static FButtonStyle MakeButtonStyle(bool bPrimary = false);
	static FSlateBrush MakePanelBrush(const FLinearColor& Fill, float Radius = 2.f, float OutlineWidth = 0.f, const FLinearColor& Outline = FLinearColor::Transparent);
	// Soft gradient (black → transparent), tinted by Tint (alpha = strength)
	static FSlateBrush MakeFadeBrush(EUIFade Fade, const FLinearColor& Tint);

	// Outline + soft shadow (keeps the designer's font family). Pure-white text becomes warm white.
	static void StyleText(UTextBlock* Text, int32 OutlineSize = 1);
	// Restyle a button. Also how the settings menu marks the selected option (bPrimary = selected).
	static void StyleButton(UButton* Button, bool bPrimary = false);

	// Restyles every button, text, checkbox, slider and progress bar in the widget. Safe to call more than once.
	static void ApplyToTree(UUserWidget* Widget);

	// Soft gradient behind a group of widgets that share one Canvas Panel and one point anchor, with an optional
	// thin amber line under it. Returns null (adds nothing) when the targets aren't laid out that way.
	static UBorder* AddFadeBehind(UUserWidget* Owner, const TArray<UWidget*>& Targets, const FMargin& Padding, EUIFade Fade, bool bAccentLine = true);

	// Full-screen dim layer at the back of the widget's root Canvas Panel
	static UBorder* AddBackdrop(UUserWidget* Owner, const FLinearColor& Color);

private:
	enum class ETex : uint8 { FadeLeft, FadeRight, FadeCenter, TabNormal, TabHover, TabPressed, Num };
	static UTexture2D* GetTexture(ETex Which);
};
