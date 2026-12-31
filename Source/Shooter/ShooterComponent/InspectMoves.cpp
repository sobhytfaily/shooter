#include "InspectMoves.h"
#include "Animation/AnimSequence.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ReferenceSkeleton.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/ShooterComponent/HandShapes.h"
#include "Shooter/Weapon.h"
#include "Sound/SoundBase.h"

namespace InspectBook
{
	const ANSICHAR* const Compiled =
#include "InspectMoves.inl"
	;

	struct FBook
	{
		TMap<FName, TArray<FInspectLook>> Guns;   // by class
		TMap<FName, FInspectLook> Racks;
		TArray<FString> Shapes;
		FDateTime Stamp = FDateTime::MinValue();
		bool bRead = false;

		void Read(const FString& Text);
	};

	FBook& Get()
	{
		static FBook Book;
		if (!Book.bRead) Book.Read(ANSI_TO_TCHAR(Compiled));
		return Book;
	}

	void FBook::Read(const FString& Text)
	{
		bRead = true;
		Guns.Reset();
		Racks.Reset();
		Shapes.Reset();
		TMap<FName, TArray<FVector>> Fingers;
		struct FMoving { FName Bone; FVector Axis, Held; double Share; };
		struct FHanging { FName Bone; double Keep[2]; };
		TMap<FName, FMoving> Parts;
		TMap<FName, TPair<FName, FVector4>> Holds;
		TMap<FName, FHanging> Slings;
		FInspectLook* Look = nullptr;
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines);
		for (FString& Line : Lines)
		{
			if (int32 Note; Line.FindChar('#', Note)) Line.LeftInline(Note);
			TArray<FString> W;
			Line.ParseIntoArrayWS(W);
			if (W.Num() < 2 || W[0].StartsWith(TEXT("R\"")) || W[0].StartsWith(TEXT(")"))) continue;
			auto N = [&W](int32 i) { return W.IsValidIndex(i) ? FCString::Atod(*W[i]) : 0.; };
			auto Class = [&W] { return FName(*(W[1] + TEXT("_C"))); };
			if (W[0] == TEXT("shape")) Shapes.Add(Line);
			else if (W[0] == TEXT("look")) { Look = &Guns.FindOrAdd(Class()).AddDefaulted_GetRef(); if (N(3) > 0.) Look->Live = N(3); }
			else if (W[0] == TEXT("rack")) Look = &Racks.Add(Class());
			else if (W[0] == TEXT("trigger")) { TArray<FVector>& Ways = Fingers.Add(Class()); for (int32 j = 0; j < 3; ++j) Ways.Add(FVector(N(2 + j * 3), N(3 + j * 3), N(4 + j * 3)).GetSafeNormal()); }
			else if (W[0] == TEXT("close") && W.Num() > 2) Holds.Add(Class(), { FName(*W[2]), FVector4(N(3), N(4), N(5), N(6)) });
			else if (W[0] == TEXT("part") && W.Num() > 2) Parts.Add(Class(), { *W[2], FVector(N(3), 0., N(4)), FVector(N(5), N(6), N(7)), W.Num() > 8 ? N(8) : 1. });
			else if (W[0] == TEXT("hangs") && W.Num() > 2) Slings.Add(Class(), { *W[2], { N(3), W.Num() > 4 ? N(4) : N(3) } });
			else if (Look == nullptr) continue;
			else if (W[0] == TEXT("b")) { FInspectLook::FBeat& B = Look->Beats.AddDefaulted_GetRef(); B.At = N(1); for (int32 i = 0; i < 6; ++i) B.Is[i] = N(2 + i); }
			else if (W[0] == TEXT("m")) { Look->UpFrom = N(1); Look->UpTo = N(2); }
			else if (W[0] == TEXT("p")) Look->Steps.Add({ N(1), N(2), N(3) });
			else if (W[0] == TEXT("g")) { FInspectLook::FGrip& G = Look->Grips.AddDefaulted_GetRef(); G.At = N(1); G.Open = N(2); G.Is[0] = N(3); G.Is[1] = N(4); }
			else if (W[0] == TEXT("l")) { FInspectLook::FGrip& G = Look->Eases.AddDefaulted_GetRef(); G.At = N(1); G.Open = N(2); }
			else if (W[0] == TEXT("s") && W.Num() > 2) Look->Cues.Add({ float(N(1)), W[2] == TEXT("-") ? FName() : FName(*W[2]), float(N(3)), float(N(4)), float(N(5)), float(N(6)) });
			else if ((W[0] == TEXT("h") || W[0] == TEXT("r")) && W.Num() > 3)
			{
				FInspectLook::FKey& K = Look->Keys[W[0] == TEXT("h") ? 1 : 0].AddDefaulted_GetRef();
				K.At = N(1);
				K.Shape = *W[2];
				K.On = W[3] == TEXT("gun") ? FInspectLook::EOn::Gun : W[3] == TEXT("part") ? FInspectLook::EOn::Part : W[3] == TEXT("eye") ? FInspectLook::EOn::Eye : FInspectLook::EOn::Grip;
				if (K.On == FInspectLook::EOn::Grip) continue;
				K.Palm = FVector(N(4), N(5), N(6));
				K.Fingers = FVector(N(7), N(8), N(9)).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
				K.Thumb = FVector(N(10), N(11), N(12)).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
			}
		}
		for (TPair<FName, FInspectLook>& Rack : Racks) if (Rack.Value.Keys[0].Num()) Rack.Value.End = Rack.Value.Keys[0].Last().At;
		for (TPair<FName, TArray<FInspectLook>>& Gun : Guns)
		{
			Gun.Value.RemoveAll([](const FInspectLook& One) { return One.Beats.Num() < 2; });
			for (FInspectLook& One : Gun.Value)
			{
				One.Beats.StableSort([](const FInspectLook::FBeat& A, const FInspectLook::FBeat& B) { return A.At < B.At; });
				for (TArray<FInspectLook::FKey>& Keys : One.Keys) Keys.StableSort([](const FInspectLook::FKey& A, const FInspectLook::FKey& B) { return A.At < B.At; });
				One.Steps.StableSort([](const FInspectLook::FStep& A, const FInspectLook::FStep& B) { return A.At < B.At; });
				One.Grips.StableSort([](const FInspectLook::FGrip& A, const FInspectLook::FGrip& B) { return A.At < B.At; });
				if (One.Grips.Num()) { FInspectLook::FGrip Usual; Usual.At = One.Grips[0].At - 0.4; One.Grips.Insert(Usual, 0); }
				One.End = One.Beats.Last().At;
				for (const TArray<FInspectLook::FKey>& Keys : One.Keys) if (Keys.Num()) One.End = FMath::Max(One.End, Keys.Last().At);
				if (const TPair<FName, FVector4>* Hold = Holds.Find(Gun.Key)) { One.Closed = Hold->Key; One.Nearer = Hold->Value; }
				if (const FHanging* Hanging = Slings.Find(Gun.Key)) { One.Part = One.Sling = Hanging->Bone; for (int32 k = 0; k < 2; ++k) One.SlingKeep[k] = Hanging->Keep[k]; }
				if (One.Steps.Num())
				{
					const FMoving* Moving = Parts.Find(Gun.Key);
					One.Part = Moving ? Moving->Bone : FName(TEXT("Slide_Bone"));
					if (Moving) { One.PartAxis = Moving->Axis; One.PartHeld = Moving->Held; One.PartShare = Moving->Share; }
				}
				if (const TArray<FVector>* Ways = Fingers.Find(Gun.Key)) { One.bTrigger = true; for (int32 j = 0; j < 3; ++j) One.Trigger[j] = (*Ways)[j]; }
			}
		}
	}

	/** From one key to the next: it leaves and arrives without a push, and goes through the keys in between without a stop */
	struct FWay
	{
		double P0, M0, P1, M1;
		explicit FWay(double U)
		{
			const double C = U * U * U;
			P1 = C * (10. - 15. * U + 6. * U * U);
			P0 = 1. - P1;
			M0 = U - C * (6. - 8. * U + 3. * U * U);
			M1 = -C * (4. - 7. * U + 3. * U * U);
		}
	};
	/** The speed at a key between two ways: none where it turns round, or it would swing past */
	double Through(double Before, double After) { return Before * After <= 0. ? 0. : 2. * Before * After / (Before + After); }
	FVector Through(const FVector& Before, const FVector& After)
	{
		const double A = Before.Size(), B = After.Size();
		if (A < 1e-6 || B < 1e-6) return FVector::ZeroVector;
		const double Same = (Before | After) / (A * B);
		return (Before / A + After / B) * (A * B / (A + B) * (Same > 0. ? 1. : FMath::Max(0., 1. + Same)));
	}
	/** The key this moment comes after; there is always one behind it */
	template<typename T> int32 KeyAt(const TArray<T>& Keys, double Time)
	{
		int32 i = 0;
		while (i + 2 < Keys.Num() && Keys[i + 1].At <= Time) ++i;
		return i;
	}
	/** One number through its keys */
	template<typename T, typename F> double Along(const TArray<T>& Keys, double Time, F&& Is)
	{
		if (Time <= Keys[0].At) return Is(Keys[0]);
		if (Time >= Keys.Last().At) return Is(Keys.Last());
		const int32 i = KeyAt(Keys, Time);
		auto Speed = [&](int32 k) { return (Is(Keys[k + 1]) - Is(Keys[k])) / FMath::Max(Keys[k + 1].At - Keys[k].At, 0.001); };
		const double Long = FMath::Max(Keys[i + 1].At - Keys[i].At, 0.001), Here = Speed(i);
		const FWay Way((Time - Keys[i].At) / Long);
		return Is(Keys[i]) * Way.P0 + Is(Keys[i + 1]) * Way.P1 + (Through(i > 0 ? Speed(i - 1) : 0., Here) * Way.M0 + Through(Here, i + 2 < Keys.Num() ? Speed(i + 1) : 0.) * Way.M1) * Long;
	}

	/** A bone as the gun was drawn, in the axes of all of it */
	FTransform RestOf(const FReferenceSkeleton& Bones, int32 Bone)
	{
		FTransform Is = FTransform::Identity;
		for (; Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone)) Is = Is * Bones.GetRefBonePose()[Bone];
		return Is;
	}

	/** A bone and all behind it */
	void Carry(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, int32 Root, const FTransform& By)
	{
		for (int32 Bone = Root; Bone < Pose.Num(); ++Bone)
			if (Bone == Root || Own.BoneIsChildOf(Bone, Root)) Pose[Bone] = FTransform(By.GetRotation() * Pose[Bone].GetRotation(), By.TransformPositionNoScale(Pose[Bone].GetLocation()), Pose[Bone].GetScale3D());
	}
	void Bend(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, int32 Bone, const FVector& Axis, double Degrees)
	{
		const FQuat By(Axis, FMath::DegreesToRadians(Degrees));
		const FVector Pivot = Pose[Bone].GetLocation();
		Carry(Pose, Own, Bone, FTransform(By, Pivot - By.RotateVector(Pivot)));
	}
}

const FInspectLook* FInspectMoves::Find(const AWeapon& Gun, bool bFirst)
{
	const TArray<FInspectLook>* Looks = InspectBook::Get().Guns.Find(Gun.GetClass()->GetFName());
	if (Looks == nullptr || Looks->Num() == 0) return nullptr;
	const int32 Other = Looks->Num() - 1;
	const FInspectLook* Look = &(*Looks)[bFirst ? 0 : Other];
	// Its slide stands open on an empty magazine: rather the look that pulls nothing
	if (const FInspectLook* Else = &(*Looks)[bFirst ? Other : 0]; Look->Steps.Num() && Else->Steps.Num() == 0 && Gun.LastFireAnimation && Gun.IsEmpty()) Look = Else;
	return Look;
}

const FInspectLook* FInspectMoves::FindRack(const AWeapon& Gun) { return InspectBook::Get().Racks.Find(Gun.GetClass()->GetFName()); }

void FInspectMoves::Refresh()
{
#if !UE_BUILD_SHIPPING
	static double Next = 0.;
	const double Now = FPlatformTime::Seconds();
	if (Now < Next) return;
	Next = Now + 0.5;
	InspectBook::FBook& Book = InspectBook::Get();
	const FString File = FPaths::ProjectDir() / TEXT("Source/Shooter/ShooterComponent/InspectMoves.inl");
	const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*File);
	FString Text;
	if (Stamp != FDateTime::MinValue() && Stamp != Book.Stamp && FFileHelper::LoadFileToString(Text, *File)) { Book.Read(Text); Book.Stamp = Stamp; }
#endif
}

void FInspectMoves::GunAt(const FInspectLook& Look, double Time, double Size, FVector& Move, FVector& Turn)
{
	// No two of its ways begin and end together: the arm lifts it, the wrist turns it after that
	static const double Late[6] = { 0.01, 0.035, -0.02, 0., 0.05, 0.025 };
	const double Whole = FMath::SmoothStep(0., 0.3, Time) * (1. - FMath::SmoothStep(Look.End - 0.4, Look.End - 0.05, Time));
	double Is[6];
	for (int32 k = 0; k < 6; ++k) Is[k] = InspectBook::Along(Look.Beats, Time - Late[k] * Whole, [k](const FInspectLook::FBeat& B) { return B.Is[k]; });
	// Held out before the eyes nothing is dead still
	const double On = Look.Live * FMath::SmoothStep(0.25, 0.8, Time) * (1. - FMath::SmoothStep(Look.End - 0.8, Look.End - 0.15, Time)), Seed = (Size - 1.) * 40.;
	auto Wave = [Time, Seed](double Speed, double Start) { return FMath::Sin(UE_DOUBLE_TWO_PI * Speed * Time + Start + Seed); };
	Move = FVector(Is[0], Is[1], Is[2]) + FVector(0.14 * Wave(0.37, 1.) + 0.08 * Wave(0.83, 2.), 0.22 * Wave(0.31, 4.) + 0.11 * Wave(0.71, 0.5), 0.22 * Wave(0.43, 2.2) + 0.10 * Wave(0.93, 5.)) * On;
	Turn = FVector(Is[3], Is[4], Is[5]) * Size + FVector(1.0 * Wave(0.33, 0.3) + 0.45 * Wave(0.79, 3.), 1.3 * Wave(0.29, 5.1) + 0.55 * Wave(0.67, 1.2), 1.7 * Wave(0.36, 2.7) + 0.7 * Wave(0.88, 4.4)) * On;
}

FVector2D FInspectMoves::PartAt(const FInspectLook& Look, double Time)
{
	if (Look.Steps.Num() == 0) return FVector2D::ZeroVector;
	return FVector2D(InspectBook::Along(Look.Steps, Time, [](const FInspectLook::FStep& S) { return S.Back; }), InspectBook::Along(Look.Steps, Time, [](const FInspectLook::FStep& S) { return S.Turn; }));
}

USoundBase* FInspectMoves::FindSound(const AWeapon& Gun, FName Name)
{
	if (Name.IsNone()) return nullptr;
	UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(&Gun);
	if (Audio) if (USoundBase* Sound = Audio->Hand(Name, &Gun)) return Sound;
	for (const TArray<FReloadCue>* List : { &Gun.InspectCues, &Gun.InspectCuesOver, &Gun.ReloadSounds, &Gun.ReloadCues })
		for (const FReloadCue& Cue : *List) if (Cue.Sound && Cue.Sound->GetFName() == Name) return Cue.Sound;
	return Gun.LandRattle && Gun.LandRattle->GetFName() == Name ? Gun.LandRattle.Get() : nullptr;
}

void FInspectMoves::AddShapes(TArray<FString>& Lines) { Lines.Append(InspectBook::Get().Shapes); }

FDateTime FInspectMoves::Changed() { return InspectBook::Get().Stamp; }

void FInspectHands::PoseHands(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FInspectLook* Look, double Time, const FTransform& GunInView, const FTransform& BodyInView,
	double Ahead, double GunSize, const FVector& Sway, float DeltaTime)
{
	using namespace InspectBook;
	const bool bLook = Look && Time >= 0. && Time < Look->End;
	Left = bLook ? 1.f : FMath::Max(Left - DeltaTime / 0.16f, 0.f);
	if (Left <= 0.f || Pose.Num() != Own.GetNum()) { Part = Sling = NAME_None; bGunKnown = false; Lead = FVector::ZeroVector; Rope.Reset(); return; }
	const float Soft = FMath::SmoothStep(0.f, 1.f, Left);
	GunNow = GunInView;
	Size = GunSize;
	Passed = DeltaTime;
	const FVector2D Moved = bLook ? FInspectMoves::PartAt(*Look, Time) : FVector2D::ZeroVector;   // broken off, the slide jumps shut by itself
	Back = FMath::Max(Moved.X - Stands, 0.);
	Turned = Moved.Y;
	if (bLook)
	{
		if (Part != Look->Part) Stands = 0.;
		Part = Look->Part;
		PartAxis = Look->PartAxis;
		PartHeld = Look->PartHeld;
		PartShare = Look->PartShare;
		Sling = Look->Sling;
		for (int32 k = 0; k < 2; ++k) SlingKeep[k] = Look->SlingKeep[k];
		SlingShare = 1. - FMath::SmoothStep(Look->End - 0.35, Look->End - 0.02, Time);
	}
	else if (Sling.IsNone()) Part = NAME_None;
	else SlingShare = FMath::Min(SlingShare, (double)Soft);
	if (DeltaTime > 0.0005f)
	{
		// The hand turns the gun, not the gun the hand: in every quick turn it is a hundredth of a second ahead
		FQuat Turn = GunInView.GetRotation() * GunWas.Inverse();
		Turn.EnforceShortestArcWith(FQuat::Identity);
		const FVector Wanted = bGunKnown ? (Turn.ToRotationVector() * (0.012 / DeltaTime)).GetClampedToMaxSize(FMath::DegreesToRadians(3.5)) : FVector::ZeroVector;
		Lead = FMath::Lerp(Lead, Wanted, 1. - FMath::Exp(-DeltaTime / 0.05));
		GunWas = GunInView.GetRotation();
		bGunKnown = true;
	}
	if (bLook)
	{
		Straight = Look->bTrigger ? float(FMath::SmoothStep(0.14, 0.42, Time) * (1. - FMath::SmoothStep(Look->End - 0.5, Look->End - 0.2, Time))) : 0.f;
		for (int32 j = 0; j < 3; ++j) Trigger[j] = Look->Trigger[j];
		Beside = float(FMath::SmoothStep(0.1, 0.5, Time) * (1. - FMath::SmoothStep(Look->End - 0.55, Look->End - 0.15, Time)));
		Closed = Look->Closed;
		Nearer = Look->Nearer;
		Lies = FQuat::Identity;
		if (Look->Grips.Num())
		{
			auto Tipped = [&](int32 k) { return FMath::DegreesToRadians(Along(Look->Grips, Time - 0.3, [k](const FInspectLook::FGrip& G) { return G.Is[k]; })); };
			Lies = FQuat(FVector::YAxisVector, Tipped(0)) * FQuat(FVector::XAxisVector, Tipped(1));
		}
		auto Once = [](double X) { return X <= 0. || X >= 1. ? 0. : 16. * X * X * (1. - X) * (1. - X); };   // open and closed again
		for (int32 Side = 0; Side < 2; ++Side)
		{
			for (double& Of : Open[Side]) Of = 0.;
			for (const FInspectLook::FGrip& G : Side == 0 ? Look->Grips : Look->Eases)
			{
				for (int32 f = 0; f < 3 + Side; ++f) Open[Side][f] += G.Open * (Side == 0 && !Closed.IsNone() ? 0.6 : 1.) * Once((Time - G.At - f * 0.085) / 0.34);   // the right first finger lies beside the trigger
				Open[Side][4] += G.Open * 0.6 * Once((Time - G.At - 0.2) / 0.42);
			}
		}
	}
	for (int32 Side = 1; Side >= 0; --Side) PoseHand(Side, Pose, Own, Shapes, bLook ? Look : nullptr, Time, BodyInView, Ahead, Sway, Soft);
	Settle(1, Pose, Own, Soft * float(1. - Hands[1].Off));
	PoseGrip(Pose, Own, Shapes, GunInView.GetRotation(), BodyInView.GetRotation(), Soft * float(1. - Hands[0].Off));   // away from the grip there is nothing to settle
}

FTransform FInspectHands::Reach(int32 Side, const FInspectLook& Look, double Time, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FTransform& Grip, double BodySize, double Ahead, const FVector& Sway)
{
	using namespace InspectBook;
	using EOn = FInspectLook::EOn;
	const TArray<FInspectLook::FKey>& Keys = Look.Keys[Side];
	FHand& Hand = Hands[Side];
	// Every key where it is now: on a gun that turns meanwhile, or before the eyes. Middle of the palm, the way of the fingers, the way of the thumb side
	struct FSpot { FVector Is[3]; };
	const double Out = Side == 1 ? 1. : -1.;   // from the palm to the back of the hand
	const FQuat Axes = Shapes.Turn(Own, Side, FVector::XAxisVector, FVector::YAxisVector).Inverse();
	const FVector Palm = Axes.RotateVector(FVector(8., 0., -1.6 * Out)) * BodySize;   // from the wrist, along the hand's bone
	const FQuat Held = Grip.GetRotation() * Axes, Round(FVector::YAxisVector, FMath::DegreesToRadians(Turned)), With(FVector::YAxisVector, FMath::DegreesToRadians(Turned * PartShare));
	auto Spot = [&](const FInspectLook::FKey& Key) -> FSpot
	{
		if (Key.On == EOn::Eye) return { { Key.Palm - FVector(Ahead, 0., 0.), Key.Fingers, Key.Thumb } };
		if (Key.On == EOn::Grip) return { { Grip.GetLocation() + Grip.GetRotation().RotateVector(Palm), Held.GetAxisX(), Held.GetAxisY() } };
		const FQuat& Gun = GunNow.GetRotation();
		if (Key.On == EOn::Gun) return { { GunNow.TransformPositionNoScale(Key.Palm), Gun.RotateVector(Key.Fingers), Gun.RotateVector(Key.Thumb) } };
		const FVector Knob = PartAxis + Round.RotateVector(PartHeld - PartAxis) - FVector(0., (Stands + Back) * Size, 0.);
		return { { GunNow.TransformPositionNoScale(Knob + With.RotateVector(Key.Palm - PartHeld)), Gun.RotateVector(With.RotateVector(Key.Fingers)), Gun.RotateVector(With.RotateVector(Key.Thumb)) } };
	};
	auto Where = [&](double At)
	{
		const int32 i = KeyAt(Keys, At);
		const double Long = FMath::Max(Keys[i + 1].At - Keys[i].At, 0.001);
		const FWay Way(FMath::Clamp((At - Keys[i].At) / Long, 0., 1.));
		const FSpot A = Spot(Keys[i]), B = Spot(Keys[i + 1]);
		FSpot Now;
		for (int32 k = 0; k < 3; ++k)
		{
			const FVector Here = (B.Is[k] - A.Is[k]) / Long;
			const FVector Before = i > 0 ? Through((A.Is[k] - Spot(Keys[i - 1]).Is[k]) / FMath::Max(Keys[i].At - Keys[i - 1].At, 0.001), Here) : FVector::ZeroVector;
			const FVector After = i + 2 < Keys.Num() ? Through(Here, (Spot(Keys[i + 2]).Is[k] - B.Is[k]) / FMath::Max(Keys[i + 2].At - Keys[i + 1].At, 0.001)) : FVector::ZeroVector;
			Now.Is[k] = A.Is[k] * Way.P0 + B.Is[k] * Way.P1 + (Before * Way.M0 + After * Way.M1) * Long;
		}
		return Now;
	};
	const int32 i = KeyAt(Keys, Time);
	const EOn A = Keys[i].On, B = Keys[i + 1].On;
	const double U = FMath::Clamp((Time - Keys[i].At) / FMath::Max(Keys[i + 1].At - Keys[i].At, 0.001), 0., 1.), Share = FWay(U).P1;
	FSpot Now = Where(Time);
	// With nothing to hold on to it gives to every step and is never quite still, and the fingers trail behind the wrist
	const double Free = FMath::Lerp(A == EOn::Eye ? 1. : 0., B == EOn::Eye ? 1. : 0., Share);
	if (Free > 0.)
	{
		const FSpot Behind = Where(FMath::Max(Time - 0.05 * Free, Keys[0].At));
		Now.Is[1] = Behind.Is[1];
		Now.Is[2] = Behind.Is[2];
	}
	// Off its grip the fingers open first and the palm goes straight away from it, or they are dragged through what they held. Onto it the other way round
	double Fingers = U, Apart = 0.4;
	if ((A == EOn::Grip) != (B == EOn::Grip))
	{
		const double V = A == EOn::Grip ? U : 1. - U;
		Now.Is[0] += Held.GetAxisZ() * (Out * 2.8 * 119.2 * FMath::Cube(V) * FMath::Square(FMath::Square(1. - V)));   // 2.8 cm at the most
		Fingers = FMath::Min(V * 2.6, 1.);
		if (A != EOn::Grip) Fingers = 1. - Fingers;
		Apart = 0.2;
	}
	const FVector Shake(FMath::Sin(Time * 3.1 + 5.) * 0.5 + FMath::Sin(Time * 5.3 + 1.) * 0.25, FMath::Sin(Time * 2.7 + 3.) * 0.5 + FMath::Sin(Time * 4.9) * 0.25, FMath::Sin(Time * 3.4 + 6.) * 0.5 + FMath::Sin(Time * 6.1 + 2.) * 0.25);
	const FQuat Turn = Shapes.Turn(Own, Side, Now.Is[1], Now.Is[2]);
	Hand.From = Keys[i].Shape;
	Hand.To = Keys[i + 1].Shape;
	Hand.Off = FMath::Lerp(A == EOn::Grip ? 0. : 1., B == EOn::Grip ? 0. : 1., Share);
	// One finger after the other, the index finger first; the thumb has its own time
	static const double After[5] = { 0., 0.35, 0.7, 1., 0.15 };
	for (int32 f = 0; f < 5; ++f) Hand.Share[f] = float(FWay(FMath::Clamp((f == 4 ? U : Fingers) * (1. + Apart) - Apart * After[f], 0., 1.)).P1);
	return FTransform(Turn, Now.Is[0] + (Shake * 0.22 + Sway) * Free - Turn.RotateVector(Palm));
}

void FInspectHands::PoseHand(int32 Side, TArray<FTransform>& Pose, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FInspectLook* Look, double Time, const FTransform& BodyInView, double Ahead, const FVector& Sway, float Soft)
{
	static const FName Bones[2] = { TEXT("hand_r"), TEXT("hand_l") };
	const int32 Root = Own.FindBoneIndex(Bones[Side]);
	if (Root == INDEX_NONE) return;
	FHand& Hand = Hands[Side];
	const FTransform Old = Pose[Root];
	const FTransform Grip(BodyInView.TransformRotation(Old.GetRotation()), BodyInView.TransformPosition(Old.GetLocation()));   // where it is without all this
	FTransform New = Grip;
	if (Look)
	{
		Hand.From = Hand.To = TEXT("grip");
		Hand.Off = 0.;
		for (float& Of : Hand.Share) Of = 0.f;
		if (const TArray<FInspectLook::FKey>& Keys = Look->Keys[Side]; Keys.Num() > 1 && Time > Keys[0].At && Time < Keys.Last().At)
			New = Reach(Side, *Look, Time, Own, Shapes, Grip, BodyInView.GetScale3D().X, Ahead, Sway);
		Hand.Last = New.GetRelativeTransform(GunNow);
	}
	else New.Blend(Grip, Hand.Last * GunNow, Soft);
	if (Side == 0 && Hand.Off <= 0. && Hand.From == Hand.To) return;   // it has the gun

	const FTransform Is(BodyInView.InverseTransformRotation(New.GetRotation()), BodyInView.InverseTransformPosition(New.GetLocation()));
	InspectBook::Carry(Pose, Own, Root, FTransform(Old.GetRotation(), Old.GetLocation()).Inverse() * Is);
	if (Hand.From == Hand.To) { Shapes.Lay(Pose, Own, Side, Hand.From, Hand.To, 0.f, Soft); return; }
	static const FName Roots[2][5] = { { TEXT("index_01_r"), TEXT("middle_01_r"), TEXT("ring_01_r"), TEXT("pinky_01_r"), TEXT("thumb_01_r") }, { TEXT("index_01_l"), TEXT("middle_01_l"), TEXT("ring_01_l"), TEXT("pinky_01_l"), TEXT("thumb_01_l") } };
	const TArray<FTransform> Before = Pose;
	TArray<FTransform> One;
	for (int32 f = 0; f < 5; ++f)
	{
		One = Before;
		Shapes.Lay(One, Own, Side, Hand.From, Hand.To, Hand.Share[f], Soft);
		const int32 First = Own.FindBoneIndex(Roots[Side][f]);
		for (int32 Bone = First; First != INDEX_NONE && Bone < Pose.Num(); ++Bone) if (Bone == First || Own.BoneIsChildOf(Bone, First)) Pose[Bone] = One[Bone];
	}
}

void FInspectHands::Settle(int32 Side, TArray<FTransform>& Pose, const FReferenceSkeleton& Own, float Soft) const
{
	using namespace InspectBook;
	if (Soft <= 0.f) return;
	static const FName Fingers[2][5][3] = {
		{ { TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r") }, { TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r") }, { TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r") }, { TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r") }, { TEXT("thumb_01_r"), TEXT("thumb_02_r"), TEXT("thumb_03_r") } },
		{ { TEXT("pinky_01_l"), TEXT("pinky_02_l"), TEXT("pinky_03_l") }, { TEXT("ring_01_l"), TEXT("ring_02_l"), TEXT("ring_03_l") }, { TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l") }, { TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l") }, { TEXT("thumb_01_l"), TEXT("thumb_02_l"), TEXT("thumb_03_l") } } };
	for (int32 f = 0; f < 5; ++f)
	{
		const double Much = Open[Side][f] * Soft;
		if (Much < 0.01) continue;
		int32 Joint[3];
		bool bAll = true;
		for (int32 j = 0; j < 3; ++j) bAll &= (Joint[j] = Own.FindBoneIndex(Fingers[Side][f][j])) != INDEX_NONE;
		if (!bAll) continue;
		if (f == 4)
		{
			// The thumb away from the middle of what is held
			const int32 Finger = Own.FindBoneIndex(Fingers[Side][2][1]);
			if (Finger == INDEX_NONE) continue;
			const FVector Tip = Pose[Joint[2]].GetLocation(), Middle = (Pose[Finger].GetLocation() + Pose[Joint[1]].GetLocation()) * 0.5, Axis = FVector::CrossProduct((Tip - Pose[Joint[0]].GetLocation()).GetSafeNormal(), Tip - Middle);
			if (Axis.Size() >= 0.05) Bend(Pose, Own, Joint[0], Axis.GetSafeNormal(), Much);
			continue;
		}
		const FVector Axis = FVector::CrossProduct((Pose[Joint[1]].GetLocation() - Pose[Joint[0]].GetLocation()).GetSafeNormal(), (Pose[Joint[2]].GetLocation() - Pose[Joint[1]].GetLocation()).GetSafeNormal());
		if (Axis.Size() < 0.05) continue;
		static const double Of[3] = { 0.5, 0.8, 0.5 };
		for (int32 j = 0; j < 3; ++j) Bend(Pose, Own, Joint[j], Axis.GetSafeNormal(), -Much * Of[j]);
	}
}

void FInspectHands::Close(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FQuat& Gun, float Much) const
{
	const int32 Hand = Own.FindBoneIndex(TEXT("hand_r"));
	if (Much <= 0.f || Closed.IsNone() || Hand == INDEX_NONE) return;
	InspectBook::Carry(Pose, Own, Hand, FTransform(Gun.RotateVector(FVector(0., -0.33, -0.944) * Nearer.X + FVector(Nearer.Y, Nearer.W, 0.)) * Much));
	TArray<FTransform> One = Pose;
	Shapes.Lay(One, Own, 0, Closed, Much);
	for (const TCHAR* Name : { TEXT("middle_01_r"), TEXT("ring_01_r"), TEXT("pinky_01_r") })
	{
		const int32 First = Own.FindBoneIndex(Name);
		for (int32 Bone = First; First != INDEX_NONE && Bone < Pose.Num(); ++Bone) if (Bone == First || Own.BoneIsChildOf(Bone, First)) Pose[Bone] = One[Bone];
	}
	const int32 Root = Own.FindBoneIndex(TEXT("thumb_01_r")), Next = Own.FindBoneIndex(TEXT("thumb_02_r")), Last = Own.FindBoneIndex(TEXT("thumb_03_r")), Finger = Own.FindBoneIndex(TEXT("middle_02_r"));
	if (Root == INDEX_NONE || Next == INDEX_NONE || Last == INDEX_NONE || Finger == INDEX_NONE) return;
	const FVector Tip = Pose[Last].GetLocation(), Middle = (Pose[Finger].GetLocation() + Pose[Next].GetLocation()) * 0.5, Axis = FVector::CrossProduct((Tip - Pose[Root].GetLocation()).GetSafeNormal(), Tip - Middle);
	if (Axis.Size() >= 0.05) InspectBook::Bend(Pose, Own, Root, Axis.GetSafeNormal(), -Nearer.Z * Much);
}

void FInspectHands::PoseGrip(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, FHandShapes& Shapes, const FQuat& Gun, const FQuat& Body, float Soft) const
{
	using namespace InspectBook;
	if (Soft <= 0.f) return;
	const int32 Hand = Own.FindBoneIndex(TEXT("hand_r")), Thumb = Own.FindBoneIndex(TEXT("thumb_02_r")), Finger = Own.FindBoneIndex(TEXT("middle_02_r"));
	if (Hand == INDEX_NONE || Thumb == INDEX_NONE || Finger == INDEX_NONE) return;
	// The whole hand about the middle of what it holds
	const FQuat GunTurn = Body.Inverse() * Gun;
	const FQuat Whole = FQuat::Slerp(FQuat::Identity, FQuat::MakeFromRotationVector(Body.UnrotateVector(Lead)) * (GunTurn * Lies * GunTurn.Inverse()), Soft);
	const FVector About = (Pose[Finger].GetLocation() + Pose[Thumb].GetLocation()) * 0.5;
	Carry(Pose, Own, Hand, FTransform(Whole, About - Whole.RotateVector(About)));
	Close(Pose, Own, Shapes, GunTurn, Soft * Beside);
	Settle(0, Pose, Own, Soft);

	if (Straight <= 0.f) return;
	static const FName Joints[3] = { TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r") };
	int32 Joint[3];
	for (int32 j = 0; j < 3; ++j) if ((Joint[j] = Own.FindBoneIndex(Joints[j])) == INDEX_NONE) return;
	for (int32 j = 0; j < 3; ++j)
	{
		const FVector Pivot = Pose[Joint[j]].GetLocation();
		// The last joint has nothing after it: along its own bone, away from the one before
		const FVector Bone = Pose[Joint[j]].GetUnitAxis(EAxis::X);
		const FVector Was = j < 2 ? Pose[Joint[j + 1]].GetLocation() - Pivot : Bone * ((Bone | (Pivot - Pose[Joint[1]].GetLocation())) < 0. ? -1. : 1.);
		const FQuat By = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Was, GunTurn.RotateVector(Trigger[j])), Straight * Soft);
		Carry(Pose, Own, Joint[j], FTransform(By, Pivot - By.RotateVector(Pivot)));
	}
}

bool FInspectHands::PosePart(const USkeletalMeshComponent& Gun, UPoseableMeshComponent& Copy)
{
	const USkeletalMesh* Asset = Gun.GetSkeletalMeshAsset();
	if (Asset == nullptr || Part.IsNone()) return false;
	const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
	const int32 Root = Bones.FindBoneIndex(Part);
	TArray<FTransform> Pose = Gun.GetComponentSpaceTransforms();
	if (Root == INDEX_NONE || Pose.Num() != Bones.GetNum() || Copy.BoneSpaceTransforms.Num() != Pose.Num()) return false;
	const AWeapon* Weapon = Cast<AWeapon>(Gun.GetOwner());
	Stands = Weapon && Weapon->LastFireAnimation && Weapon->IsEmpty() && Part != Sling ? FMath::Max(InspectBook::RestOf(Bones, Root).GetLocation().Y - Pose[Root].GetLocation().Y, 0.) : 0.;   // the barrel is along Y
	const bool bMoved = Part != Sling && (Back >= 0.01 || FMath::Abs(Turned) >= 0.05);
	if (!bMoved && Sling.IsNone()) return false;
	if (bMoved)
	{
		const FQuat Round(FVector::YAxisVector, FMath::DegreesToRadians(Turned));
		const FVector Axis = PartAxis / FMath::Max(Size, 0.01);
		InspectBook::Carry(Pose, Bones, Root, FTransform(Round, Axis - Round.RotateVector(Axis) - FVector(0., Back, 0.)));
	}
	if (!Sling.IsNone()) Hang(Gun, Bones, Pose);
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		const int32 Parent = Bones.GetParentIndex(Bone);
		Copy.BoneSpaceTransforms[Bone] = Parent == INDEX_NONE ? Pose[Bone] : Pose[Bone].GetRelativeTransform(Pose[Parent]);
	}
	Copy.RefreshBoneTransforms();
	return true;
}

/** The sling falls while the gun is turned about: a chain of points before the eyes, held at the first one. Physics has it for a gun that is held level, and that stood out stiffly from one on its side */
void FInspectHands::Hang(const USkeletalMeshComponent& Gun, const FReferenceSkeleton& Bones, TArray<FTransform>& Pose)
{
	const double Big = FMath::Max(Size, 0.01);
	if (Rope.Num() == 0)
	{
		Chain.Reset();
		const FString First = Sling.ToString().LeftChop(1);   // ...01, ...02
		for (int32 i = 1; i < 10; ++i)
		{
			const int32 Bone = Bones.FindBoneIndex(*FString::Printf(TEXT("%s%d"), *First, i));
			if (Bone == INDEX_NONE) break;
			Chain.Add(Bone);
		}
		for (const int32 Bone : Chain) Rope.Add(GunNow.TransformPositionNoScale(Pose[Bone].GetLocation() * Big));   // from where it hangs now
		RopeWas = Rope;
		RopeStep = 1. / 120.;
	}
	const int32 Num = Chain.Num();
	if (Num < 2 || Rope.Num() != Num || Chain.Last() >= Pose.Num()) return;
	TArray<FTransform, TInlineAllocator<10>> Rest;
	for (const int32 Bone : Chain) Rest.Add(InspectBook::RestOf(Bones, Bone));
	if (Passed > 0.0005)
	{
		const AWeapon* Weapon = Cast<AWeapon>(Gun.GetOwner());
		const APawn* Holder = Weapon ? Cast<APawn>(Weapon->GetAttachParentActor()) : nullptr;
		const FVector Down = (Holder ? Holder->GetViewRotation() : FRotator::ZeroRotator).UnrotateVector(-FVector::UpVector);
		const double Before = SlingKeep[Weapon && !Weapon->HoldKind.IsNone() ? 1 : 0], Time = FMath::Min(Passed, 0.2);
		const int32 Steps = FMath::Max(FMath::CeilToInt(Time * 120. - 0.01), 1);
		const double Step = Time / Steps;
		const FVector Was = Rope[0], Is = GunNow.TransformPositionNoScale(Rest[0].GetLocation() * Big);
		for (int32 s = 1; s <= Steps; ++s)
		{
			const double Keeps = FMath::Exp(-2.2 * Step) * Step / RopeStep;
			RopeStep = Step;
			for (int32 i = 1; i < Num; ++i)
			{
				const FVector At = Rope[i];
				Rope[i] += (At - RopeWas[i]) * Keeps + Down * (981. * Step * Step);
				RopeWas[i] = At;
			}
			Rope[0] = RopeWas[0] = FMath::Lerp(Was, Is, double(s) / Steps);
			for (int32 Round = 0; Round < 8; ++Round)
			{
				for (int32 i = 0; i + 1 < Num; ++i)
				{
					const FVector Between = Rope[i + 1] - Rope[i];
					const double Long = FMath::Max(Between.Size(), 0.01), Own = FVector::Dist(Rest[i].GetLocation(), Rest[i + 1].GetLocation()) * Big;
					const FVector Much = Between * ((Long - Own) / Long);
					Rope[i + 1] -= i == 0 ? Much : Much * 0.5;
					if (i > 0) Rope[i] += Much * 0.5;
				}
				for (int32 i = 1; i < Num; ++i)
				{
					FVector At = GunNow.InverseTransformPositionNoScale(Rope[i]);
					At.Y = FMath::Max(At.Y, Before);
					At.Z = FMath::Min(At.Z, Rest[0].GetLocation().Z * Big - 0.25 * i);   // under the gun
					Rope[i] = GunNow.TransformPositionNoScale(At);
				}
			}
		}
	}
	FQuat Turn = FQuat::Identity;
	for (int32 i = 0; i < Num; ++i)
	{
		const FVector At = GunNow.InverseTransformPositionNoScale(Rope[i]);
		if (i + 1 < Num) Turn = FQuat::FindBetweenVectors(Rest[i + 1].GetLocation() - Rest[i].GetLocation(), GunNow.InverseTransformPositionNoScale(Rope[i + 1]) - At);
		const FTransform Own = Pose[Chain[i]];
		Pose[Chain[i]].Blend(Own, FTransform(Turn * Rest[i].GetRotation(), At / Big, Own.GetScale3D()), (float)SlingShare);
	}
}
