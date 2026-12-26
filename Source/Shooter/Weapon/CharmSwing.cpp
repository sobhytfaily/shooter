#include "CharmSwing.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"

namespace CharmSwing
{
	constexpr double Gravity = 980.;
	constexpr double Slower = 1.7;     // a real one of this size trembles more than it swings: as if it hung on a longer chain
	constexpr double Damping = 2.1;    // at rest after a second and a half
	constexpr double Most = 1250.;     // however hard the gun is thrown about, the charm feels no more than this (cm/s2)
	constexpr double Bounce = 0.3;     // off the side of the gun
	constexpr double TwistSpring = 150., TwistDamping = 7., MostTwist = 0.42;
	constexpr double RingOut = 0.42;   // the ring stands this far off the gun, in the charm's own size (UA_Charm_Eye)
}

FQuat FCharmSwing::Step(const FTransform& Rest, const UStaticMeshComponent& Charm, float DeltaTime)
{
	using namespace CharmSwing;
	const FQuat Turn = Rest.GetRotation();
	if (Charm.GetStaticMesh() == nullptr) return Turn;
	const FBox Box = Charm.GetStaticMesh()->GetBoundingBox();
	const double Size = Rest.GetScale3D().Z, Middle = FMath::Max(0.8, Box.Min.Z * -0.6);
	const double Length = Middle * Size * Slower;
	const FVector Out = Turn.GetAxisX(), Here = Rest.GetLocation();
	// A thick one leans on the side of the gun and hangs a little away from it
	const double Least = FMath::Clamp((-Box.Min.X - RingOut) / Middle, 0., 0.24);

	auto OffTheGun = [&](bool bBounce)
	{
		const double Deep = Least - (Way | Out);
		if (Deep <= 0.) return;
		// On the edge of the cone it may not go into, the nearest place
		const FVector Along = (Way - Out * (Way | Out)).GetSafeNormal(UE_SMALL_NUMBER, Turn.GetAxisZ() * -1.);
		Way = Out * Least + Along * FMath::Sqrt(1. - Least * Least);
		if (const double In = Speed | Out; bBounce && In < 0.) Speed -= Out * (In * (1. + Bounce));
		Speed -= Way * (Speed | Way);
	};

	const double Dt = FMath::Clamp(double(DeltaTime), 0., 0.1);
	if (!bLive || DeltaTime > 0.4f || FVector::DistSquared(Here, At) > FMath::Square(180.))
	{
		// Just seen, or carried off to another place: it hangs still
		bLive = true;
		Way = FVector::DownVector;
		Speed = Moving = Pull = FVector::ZeroVector;
		Twist = 0.;
		OffTheGun(false);
		Face = Out;
		At = Here;
	}
	else if (Dt > UE_SMALL_NUMBER)
	{
		const FVector Now = (Here - At) / Dt;
		Pull = FMath::Lerp(Pull, (Now - Moving) / Dt, 1. - FMath::Exp(-Dt / 0.03));
		Moving = Now;
		At = Here;
	}
	const FVector Force = FVector(0., 0., -Gravity) - Pull / (1. + Pull.Size() / Most);

	for (double Left = Dt; Left > UE_SMALL_NUMBER; Left -= 1. / 240.)
	{
		const double H = FMath::Min(Left, 1. / 240.);
		Speed += (Force - Way * (Force | Way)) * (H / Length);
		Speed = (Speed * FMath::Exp(-Damping * H)).GetClampedToMaxSize(22.);
		Way = (Way + Speed * H).GetSafeNormal();
		Speed -= Way * (Speed | Way);
		OffTheGun(true);

		// Its outer side goes back to looking away from the gun, a little late. Hanging straight out from the side it has no such side
		Face = (Face - Way * (Face | Way)).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(Way, Turn.GetAxisY()).GetSafeNormal());
		const FVector Want = Out - Way * (Out | Way);
		const double Much = Want.Size();
		if (Much > 0.05)
		{
			const double Off = FMath::Atan2(FVector::CrossProduct(Face, Want) | Way, Face | Want);
			Twist += (Off * TwistSpring * Much - Twist * TwistDamping) * H;
			double Go = Twist * H;
			if (Much > 0.35 && FMath::Abs(Off - Go) > MostTwist)
			{
				Go = Off - FMath::Sign(Off - Go) * MostTwist;
				Twist *= 0.5;
			}
			Face = FQuat(Way, Go).RotateVector(Face);
		}
	}
	Face = (Face - Way * (Face | Way)).GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(Way, Turn.GetAxisY()).GetSafeNormal());
	return FRotationMatrix::MakeFromZX(-Way, Face).ToQuat();
}

const FName UCharmSwing::Tag(TEXT("Swings"));

UCharmSwing::UCharmSwing()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;   // the hand that holds the gun is where it will be drawn
}

void UCharmSwing::Hang(UStaticMeshComponent* Charm)
{
	Hung = Charm;
	Swing.Reset();
	if (Charm) Fixed = Charm->GetRelativeRotation().Quaternion();
	SetComponentTickEnabled(Charm != nullptr);
}

FTransform UCharmSwing::RestOf(const UStaticMeshComponent& Charm)
{
	const UCharmSwing* Mine = Charm.GetOwner() ? Charm.GetOwner()->FindComponentByClass<UCharmSwing>() : nullptr;
	if (Mine == nullptr || Mine->Hung.Get() != &Charm || Charm.GetAttachParent() == nullptr) return Charm.GetComponentTransform();
	return FTransform(Mine->Fixed, Charm.GetRelativeLocation(), Charm.GetRelativeScale3D()) * Charm.GetAttachParent()->GetSocketTransform(Charm.GetAttachSocketName());
}

void UCharmSwing::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function)
{
	Super::TickComponent(DeltaTime, TickType, Function);
	UStaticMeshComponent* Charm = Hung.Get();
	if (Charm == nullptr || Charm->GetAttachParent() == nullptr) { SetComponentTickEnabled(false); return; }
	// Nobody looks: it waits. Its holder has the other one
	if (!Charm->IsVisible() || !Charm->WasRecentlyRendered(0.5f)) { Swing.Reset(); return; }
	const FTransform Rest = RestOf(*Charm);
	const FQuat Now = Swing.Step(Rest, *Charm, DeltaTime);
	Charm->SetWorldRotation(Now);
}
