// The ways to look over one gun while aiming, and going from one to the other: past the magnifier, which folds to the side on its hinge,
// or over to the small sight on the gun's right. WeaponAttachments.cpp makes the list when the gun is put together; the arms follow in
// FirstPersonRigComponent.cpp. The owner changes it at once and tells the server, everybody else hears it from there. docs/systems/attachments.md

#include "Shooter/Weapon.h"
#include "Shooter/ShooterCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace AimViews
{
	/** The pin the magnifier turns on, in its own axes: X left, Z up from the rail. MapTools/guns/att_own.h has the same */
	const FVector Hinge(1.75, 0., 1.75);
	constexpr float FoldTime = 0.24f;
}

FAimView AWeapon::GetView(EAttachSlot Of) const
{
	FAimView V;
	V.Of = Of;
	V.Sight = FirstPersonSight;
	V.Turn = FirstPersonAimRotation;
	V.Distance = FirstPersonAimDistance;
	V.OwnFov = FirstPersonAimFov;
	V.ZoomedFov = ZoomedFov;
	V.ShoulderFov = ShoulderZoomFov;
	V.Opening = OpticOpening;
	V.Back = OpticBack;
	V.Small = ReticleSize;
	V.Label = OpticLabel;
	V.bDot = bOpticReticle;
	V.bScope = bThroughScope;
	V.Reticle = Reticle;
	V.Tone = ReticleTone;
	V.In = ScopeInSound;
	V.Out = ScopeOutSound;
	V.Times = ScopeTimes;
	return V;
}

void AWeapon::UseView(const FAimView& V)
{
	FirstPersonSight = V.Sight;
	FirstPersonAimRotation = V.Turn;
	FirstPersonAimDistance = V.Distance;
	FirstPersonAimFov = V.OwnFov;
	ZoomedFov = V.ZoomedFov;
	ShoulderZoomFov = V.ShoulderFov;
	OpticOpening = V.Opening;
	OpticBack = V.Back;
	ReticleSize = V.Small;
	OpticLabel = V.Label;
	bOpticReticle = V.bDot;
	bThroughScope = V.bScope;
	Reticle = V.Reticle;
	ReticleTone = V.Tone;
	ScopeInSound = V.In;
	ScopeOutSound = V.Out;
	ScopeTimes = V.Times;
}

void AWeapon::SetAimView(uint8 New)
{
	if (AimView == New) return;
	AimView = New;
	if (HasAuthority()) ForceNetUpdate();
	OnRep_AimView();
}

void AWeapon::OnRep_AimView()
{
	if (!AimViews.IsValidIndex(AimView)) return;   // its attachments are still on their way: ApplyAttachments takes it then
	UseView(AimViews[AimView]);
	AimViewAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
	Fold();
}

void AWeapon::Fold()
{
	if (!bFoldTicks) FoldOn(0.f);   // on its way already: it turns round by itself
}

bool AWeapon::PushMagnifierUp(bool bUp)
{
	if (bPushedUp == bUp) return false;
	bPushedUp = bUp;
	if (Folding.Num() == 0 || !AimViews.IsValidIndex(AimView) || AimViews[0].Of != EAttachSlot::Magnifier || AimView == 0) return false;   // it stands up anyway
	Fold();
	return true;
}

void AWeapon::FoldOn(float Dt)
{
	bFoldTicks = false;
	if (GetWorld() == nullptr || Folding.Num() == 0) return;
	const float To = AimViews.IsValidIndex(AimView) && AimViews[0].Of == EAttachSlot::Magnifier && AimView > 0 && !bPushedUp ? 1.f : 0.f;
	Folded = FMath::FInterpConstantTo(Folded, To, Dt, 1.f / AimViews::FoldTime);
	// It leaves slowly and snaps into its catch
	const float Turned = FMath::Pow(To > 0.5f ? Folded : 1.f - Folded, 1.8f);
	const FQuat Turn(FVector::YAxisVector, UE_HALF_PI * (To > 0.5f ? Turned : 1.f - Turned));
	const FTransform Swing = FTransform(-AimViews::Hinge) * FTransform(Turn) * FTransform(AimViews::Hinge);
	for (const FFolding& F : Folding) if (UStaticMeshComponent* Part = F.Part.Get()) Part->SetRelativeTransform((F.At * Swing * F.Place).GetRelativeTransform(F.Rest));
	bFoldTicks = Folded != To;
	if (bFoldTicks) GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this] { FoldOn(GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f); }));
}
