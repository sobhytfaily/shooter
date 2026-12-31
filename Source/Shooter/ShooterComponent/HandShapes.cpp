#include "HandShapes.h"
#include "InspectMoves.h"
#include "ReferenceSkeleton.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	const ANSICHAR* const ShapesText =
#include "HandShapes.inl"
	;
	const TCHAR* const FingerNames[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
}

void FHandShapes::Read(const FString& Text)
{
	Shapes.Reset();
	Tracks.Reset();
	Pushes.Reset();
	Mags.Reset();
	Works.Reset();
	Turns.Reset();
	Solved.Reset();
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	FInspectMoves::AddShapes(Lines);   // and those for looking a gun over
	for (FString Line : Lines)
	{
		if (int32 Note; Line.FindChar('#', Note)) Line.LeftInline(Note);
		TArray<FString> W;
		Line.ParseIntoArrayWS(W);
		if (W.Num() < 3 || W[0].StartsWith(TEXT("R\""))) continue;
		auto N = [&](int32 i) { return W.IsValidIndex(i) ? FCString::Atod(*W[i]) : 0.; };
		if (W[0] == TEXT("shape"))
		{
			FShape& S = Shapes.Add(*W[1]);
			for (int32 i = 2; i < W.Num(); ++i)
			{
				if (W[i] == TEXT("box") || W[i] == TEXT("round") || W[i] == TEXT("ball")) { S.Kind = W[i] == TEXT("box") ? 0 : W[i] == TEXT("round") ? 1 : 2; S.Middle = FVector(N(i + 1), N(i + 2), N(i + 3)); S.Half = FVector(N(i + 4), N(i + 5), N(i + 6)); i += 6; }
				else if (W[i] == TEXT("lean")) S.Lean = N(++i);
				else if (W[i] == TEXT("tilt")) S.Tilt = N(++i);
				else if (W[i] == TEXT("roll")) S.Roll = N(++i);
				else if (W[i] == TEXT("spread")) S.Spread = N(++i);
				else if (W[i] == TEXT("thumb")) { S.Thumb = FVector(N(i + 1), N(i + 2), N(i + 3)); i += 3; }
				else if (W[i] == TEXT("fans")) { for (int32 k = 0; k < 4; ++k) S.Fans[k] = N(i + 1 + k); i += 4; }
				else if (W[i] == TEXT("curl")) { S.bFixed = true; for (int32 k = 0; k < 12; ++k) S.Curl[k / 3][k % 3] = N(i + 1 + k); i += 12; }
			}
		}
		else if (W[0] == TEXT("track")) { FTrack& T = Tracks.Add(W[1]); for (int32 i = 2; i + 1 < W.Num(); i += 2) T.Keys.Add({ float(N(i)), FName(*W[i + 1]) }); }
		else if (W[0] == TEXT("turn")) { FTurn& T = Turns.FindOrAdd(W[1]).AddDefaulted_GetRef(); T.At = N(2); T.bOwn = W.Num() < 9; if (!T.bOwn) { T.Fingers = FVector(N(3), N(4), N(5)); T.Thumb = FVector(N(6), N(7), N(8)); T.Move = FVector(N(9), N(10), N(11)); } T.bRides = W.IsValidIndex(12) && W[12] == TEXT("on"); T.bAt = T.bRides || (W.IsValidIndex(12) && W[12] == TEXT("at")); }
		else if (W[0] == TEXT("load")) { FWork& T = Works.FindOrAdd(W[1]); T.Out = N(2); T.In = N(3); T.Take = W.IsValidIndex(4) ? float(N(4)) : -1.f; }
		else if (W[0] == TEXT("push") && W.Num() >= 23)   // gun, change over in the reload from to, after a shot from to, shape, knob, share of its turn, palm, fingers, thumb, moved by once shut
		{
			FPush& T = Pushes.Add(W[1]);
			T.Time = FVector4f(N(2), N(3), N(4), N(5)); T.Shape = FName(*W[6]); T.Knob = FVector(N(7), N(8), N(9)); T.Share = N(10);
			T.Palm = FVector(N(11), N(12), N(13)); T.Fingers = FVector(N(14), N(15), N(16)); T.Thumb = FVector(N(17), N(18), N(19)); T.Shut = FVector(N(20), N(21), N(22));
		}
		else if (W[0].StartsWith(TEXT("rack"))) { FWork& T = Works.FindOrAdd(W[1]); T.RackTime = FVector2f(N(2), N(3)); T.Rack = FVector4(N(4), N(5), N(6), N(7)); T.bRackEmpty = W[0].EndsWith(TEXT("+")); }   // the right hand leaves the grip for the knob: from, to, where the knob is, the hand's roll
		else if (W[0].StartsWith(TEXT("key")) && W.Num() >= 5)
		{
			FKey& K = Works.FindOrAdd(W[1]).Keys.AddDefaulted_GetRef();
			K.Only = W[0].EndsWith(TEXT("+")) ? 1 : W[0].EndsWith(TEXT("-")) ? -1 : 0;   // + with an empty magazine only, - only with one that is not
			K.At = N(2);
			K.Shape = *W[3];
			K.Kind = W[4] == TEXT("mag") ? 1 : W[4] == TEXT("free") ? 2 : 0;
			K.Place = FVector(N(5), N(6), N(7));
			if (K.Kind == 1) K.Turn = FVector(N(8), N(9), N(10));
			else { K.Fingers = FVector(N(8), N(9), N(10)); K.Thumb = FVector(N(11), N(12), N(13)); }
		}
		else if (W[0].StartsWith(TEXT("part"))) { FPart& P = Works.FindOrAdd(W[1]).Parts.AddDefaulted_GetRef(); P.Bone = *W[2]; P.Only = W[0].EndsWith(TEXT("+")) ? 1 : W[0].EndsWith(TEXT("-")) ? -1 : 0; for (int32 i = 3; i + 2 < W.Num(); i += 3) P.Steps.Add(FVector(N(i), N(i + 1), N(i + 2))); }
		else if (W[0].StartsWith(TEXT("beat"))) Works.FindOrAdd(W[1]).Beats.Add({ float(N(2)), W[0].EndsWith(TEXT("+")) ? 1 : W[0].EndsWith(TEXT("-")) ? -1 : 0, FVector(N(3), N(4), N(5)), FVector(N(6), N(7), N(8)) });
		else if (W[0] == TEXT("mag"))
		{
			FMag& M = Mags.Add(W[1]);
			M.At = FVector(N(2), N(3), N(4));
			if (W.IsValidIndex(5)) M.Shape = *W[5];
			if (W.Num() >= 12) { M.Fingers = FVector(N(6), N(7), N(8)); M.Thumb = FVector(N(9), N(10), N(11)); }
		}
	}
	for (TPair<FString, FWork>& Work : Works)
	{
		Work.Value.Keys.StableSort([](const FKey& A, const FKey& B) { return A.At < B.At; });
		Work.Value.Beats.StableSort([](const FBeat& A, const FBeat& B) { return A.At < B.At; });
	}
}

void FHandShapes::Refresh(const FReferenceSkeleton& Own)
{
#if !UE_BUILD_SHIPPING
	static double Next = 0.;
	static FDateTime Last;
	if (const double Now = FPlatformTime::Seconds(); Now > Next)
	{
		Next = Now + 0.5;
		const FString File = FPaths::ProjectDir() / TEXT("Source/Shooter/ShooterComponent/HandShapes.inl");
		const FDateTime Changed = FMath::Max(IFileManager::Get().GetTimeStamp(*File), FInspectMoves::Changed());
		FString Text;
		if (Changed != FDateTime::MinValue() && Changed != Last && FFileHelper::LoadFileToString(Text, *File)) { Read(Text); Last = Changed; bRead = true; }
	}
#endif
	if (!bRead) { Read(ANSI_TO_TCHAR(ShapesText)); bRead = true; }
	if (LearnedFrom == &Own && LearnedBones == Own.GetNum()) return;
	LearnedFrom = &Own;
	LearnedBones = Own.GetNum();
	Solved.Reset();
	const TArray<FTransform>& Local = Own.GetRefBonePose();
	Rest.SetNum(Local.Num());
	for (int32 i = 0; i < Local.Num(); ++i) Rest[i] = Own.GetParentIndex(i) == INDEX_NONE ? Local[i] : Local[i] * Rest[Own.GetParentIndex(i)];
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FHand& H = Hands[Side];
		const TCHAR* End = Side == 0 ? TEXT("r") : TEXT("l");
		H.Hand = Own.FindBoneIndex(*FString::Printf(TEXT("hand_%s"), End));
		bool bAll = H.Hand != INDEX_NONE;
		for (int32 f = 0; f < 5; ++f) for (int32 j = 0; j < 3; ++j) { H.Joints[f][j] = Own.FindBoneIndex(*FString::Printf(TEXT("%s_0%d_%s"), FingerNames[f], j + 1, End)); bAll &= H.Joints[f][j] != INDEX_NONE; }
		if (!bAll) { H.Hand = INDEX_NONE; continue; }
		H.PalmSign = Side == 0 ? 1. : -1.;
		const FVector Wrist = Rest[H.Hand].GetLocation();
		H.Frame = FTransform(FRotationMatrix::MakeFromXY((Rest[H.Joints[1][0]].GetLocation() - Wrist).GetSafeNormal(), Rest[H.Joints[0][0]].GetLocation() - Rest[H.Joints[3][0]].GetLocation()).ToQuat(), Wrist);
		for (int32 f = 0; f < 5; ++f)
			H.Axis[f] = FVector::CrossProduct(H.Frame.InverseTransformVectorNoScale(Rest[H.Joints[f][1]].GetLocation() - Rest[H.Joints[f][0]].GetLocation()).GetSafeNormal(), FVector(0., 0., H.PalmSign)).GetSafeNormal();
	}
}

const FHandShapes::FSolved* FHandShapes::Solve(int32 Side, FName Name)
{
	if (const FSolved* Known = Solved.Find({ Side, Name })) return Known;
	const FShape* S = Shapes.Find(Name);
	const FHand& H = Hands[Side];
	if (S == nullptr || H.Hand == INDEX_NONE) return nullptr;
	// Worked out in axes where the palm looks along +Z for both hands
	auto Flip = [&](const FVector& V) { return FVector(V.X, V.Y, V.Z * H.PalmSign); };
	auto Point = [&](int32 Bone) { return Flip(H.Frame.InverseTransformPosition(Rest[Bone].GetLocation())); };
	const FTransform Body(FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(S->Lean)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(S->Tilt)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(S->Roll)), S->Middle);
	auto Far = [&](const FVector& P)
	{
		const FVector Q = Body.InverseTransformPosition(P);
		if (S->Kind == 2) return Q.Size() - S->Half.X;
		if (S->Kind == 1) { const double R = FVector2D(Q.X, Q.Z).Size() - S->Half.X, A = FMath::Abs(Q.Y) - S->Half.Y; return FMath::Min(FMath::Max(R, A), 0.) + FVector2D(FMath::Max(R, 0.), FMath::Max(A, 0.)).Size(); }
		const FVector D = Q.GetAbs() - S->Half;
		return FMath::Min(D.GetMax(), 0.) + D.ComponentMax(FVector::ZeroVector).Size();
	};
	FSolved Out;
	for (int32 f = 0; f < 4; ++f)
	{
		FVector P[4];
		for (int32 j = 0; j < 3; ++j) P[j] = Point(H.Joints[f][j]);
		P[3] = P[2] + (P[2] - P[1]).GetSafeNormal() * 2.2;
		const FVector Axis = FVector::CrossProduct((P[1] - P[0]).GetSafeNormal(), FVector::ZAxisVector).GetSafeNormal();
		const double Thick = f == 3 ? 0.76 : 0.88;
		const double Most[3] = { 86., 100., 62. };
		double Curl[3];
		for (int32 j = 0; j < 3; ++j)
		{
			auto Turned = [&](double Degrees, FVector (&To)[4]) { const FQuat Q(Axis, FMath::DegreesToRadians(Degrees)); for (int32 k = 0; k < 4; ++k) To[k] = k > j ? P[j] + Q.RotateVector(P[k] - P[j]) : P[k]; };
			FVector Next[4];
			if (S->bFixed) Curl[j] = S->Curl[f][j];
			else
			{
				Curl[j] = 0.;
				for (; Curl[j] < Most[j]; Curl[j] += 1.)
				{
					Turned(Curl[j] + 1., Next);
					bool bTouch = false;
					for (int32 k = 1; k <= 8 && !bTouch; ++k) bTouch = Far(FMath::Lerp(Next[j], Next[j + 1], k / 8.)) < Thick;
					if (bTouch) break;
				}
			}
			Turned(Curl[j], Next);
			for (int32 k = 0; k < 4; ++k) P[k] = Next[k];
		}
		// Bones: the same turns about the axis in the hand's own frame
		const FVector Real = H.Frame.TransformVectorNoScale(H.Axis[f]);
		const FQuat Fan(H.Frame.TransformVectorNoScale(FVector::ZAxisVector), FMath::DegreesToRadians(S->Spread * (1.5 - f) * 0.67 + S->Fans[f]));
		double Sum = 0.;
		for (int32 j = 0; j < 3; ++j) { Sum += Curl[j]; Out.Turn[f][j] = Rest[H.Hand].GetRotation().Inverse() * (Fan * FQuat(Real, FMath::DegreesToRadians(Sum)) * Rest[H.Joints[f][j]].GetRotation()); }
	}
	{
		// The thumb reaches for its place
		FVector P[4], Old[4];
		for (int32 j = 0; j < 3; ++j) Old[j] = Point(H.Joints[4][j]);
		Old[3] = Old[2] + (Old[2] - Old[1]).GetSafeNormal() * 2.6;
		double Long[3];
		for (int32 j = 0; j < 4; ++j) P[j] = Old[j];
		for (int32 j = 0; j < 3; ++j) Long[j] = (Old[j + 1] - Old[j]).Size();
		for (int32 Pass = 0; Pass < 16; ++Pass)
		{
			P[3] = S->Thumb;
			for (int32 j = 2; j > 0; --j) P[j] = P[j + 1] + (P[j] - P[j + 1]).GetSafeNormal() * Long[j];
			for (int32 j = 0; j < 3; ++j) P[j + 1] = P[j] + (P[j + 1] - P[j]).GetSafeNormal() * Long[j];
		}
		FQuat So = FQuat::Identity;
		for (int32 j = 0; j < 3; ++j)
		{
			const FVector Was = H.Frame.TransformVectorNoScale(Flip(Old[j + 1] - Old[j])), Is = H.Frame.TransformVectorNoScale(Flip(P[j + 1] - P[j]));
			So = FQuat::FindBetweenVectors(So.RotateVector(Was), Is) * So;
			Out.Turn[4][j] = Rest[H.Hand].GetRotation().Inverse() * (So * Rest[H.Joints[4][j]].GetRotation());
		}
	}
	return &Solved.Add({ Side, Name }, Out);
}

void FHandShapes::Lay(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, int32 Side, FName Shape, float Alpha)
{
	Lay(Pose, Own, Side, Shape, Shape, 0.f, Alpha);
}

void FHandShapes::Lay(TArray<FTransform>& Pose, const FReferenceSkeleton& Own, int32 Side, FName From, FName To, float Share, float Alpha)
{
	static const FName Grip(TEXT("grip"));   // the fingers as they lie on the gun
	if (From == Grip) { Alpha *= Share; From = To; }
	else if (To == Grip) { Alpha *= 1.f - Share; To = From; }
	if (From == Grip || Alpha <= 0.f || Own.GetNum() != Pose.Num()) return;
	Refresh(Own);
	Solve(Side, From);   // may grow the map
	const FSolved* B = Solve(Side, To);
	const FSolved* A = Solve(Side, From);
	if (A == nullptr || B == nullptr) return;
	const FHand& H = Hands[Side];
	TArray<FTransform, TInlineAllocator<24>> Local;
	TArray<int32, TInlineAllocator<24>> Bones;
	for (int32 Bone = H.Hand + 1; Bone < Pose.Num(); ++Bone)
	{
		if (!Own.BoneIsChildOf(Bone, H.Hand)) continue;
		Bones.Add(Bone);
		Local.Add(Pose[Bone].GetRelativeTransform(Pose[Own.GetParentIndex(Bone)]));
	}
	const FQuat Hand = Pose[H.Hand].GetRotation();
	for (int32 i = 0; i < Bones.Num(); ++i)
	{
		const int32 Bone = Bones[i];
		const FQuat Was = Pose[Bone].GetRotation();
		Pose[Bone] = Local[i] * Pose[Own.GetParentIndex(Bone)];
		for (int32 f = 0; f < 5; ++f) for (int32 j = 0; j < 3; ++j)
			if (H.Joints[f][j] == Bone) Pose[Bone].SetRotation(FQuat::Slerp(Was, Hand * FQuat::Slerp(A->Turn[f][j], B->Turn[f][j], Share), Alpha).GetNormalized());
	}
}

FTransform FHandShapes::Held(const FReferenceSkeleton& Own, int32 Side, FName Shape)
{
	Refresh(Own);
	const FShape* S = Shapes.Find(Shape);
	const FHand& H = Hands[Side];
	if (S == nullptr || H.Hand == INDEX_NONE) return FTransform::Identity;
	const FVector At = H.Frame.TransformPosition(FVector(S->Middle.X, S->Middle.Y, S->Middle.Z * H.PalmSign));
	return FTransform(Rest[H.Hand].GetRotation().Inverse() * H.Frame.GetRotation(), Rest[H.Hand].GetRotation().UnrotateVector(At - Rest[H.Hand].GetLocation()));
}

FTransform FHandShapes::AtPalm(const FReferenceSkeleton& Own, int32 Side, const FVector& Palm, const FVector& Fingers, const FVector& Thumb)
{
	const FQuat Hand = Turn(Own, Side, Fingers, Thumb);
	const FHand& H = Hands[Side];
	const FVector FromWrist = H.Hand == INDEX_NONE ? FVector::ZeroVector : Rest[H.Hand].GetRotation().UnrotateVector(H.Frame.TransformVectorNoScale(FVector(8., 0., 1.6 * H.PalmSign)));
	return FTransform(Hand, Palm - Hand.RotateVector(FromWrist));
}

FQuat FHandShapes::Turn(const FReferenceSkeleton& Own, int32 Side, const FVector& Fingers, const FVector& Thumb)
{
	Refresh(Own);
	const FHand& H = Hands[Side];
	return H.Hand == INDEX_NONE ? FQuat::Identity : FRotationMatrix::MakeFromXY(Fingers, Thumb).ToQuat() * H.Frame.GetRotation().Inverse() * Rest[H.Hand].GetRotation();
}

FTransform FHandShapes::OnMag(const FString& Gun, const FReferenceSkeleton& Own, float Size, const FVector& Seat)
{
	Refresh(Own);
	const FMag* Known = Mags.Find(Gun);
	const FMag Mag = Known ? *Known : FMag();
	const FQuat Hand = Turn(Own, 1, Mag.Fingers, Mag.Thumb);
	return FTransform(Hand, Seat + Mag.At - Hand.RotateVector(Held(Own, 1, Mag.Shape).GetLocation() * Size));
}

bool FHandShapes::WorkAt(const FString& Gun, const FReferenceSkeleton& Own, float Size, const FVector& Seat, const FTransform& Grip, float Time, bool bEmpty, FNow& Now)
{
	Refresh(Own);
	const FWork* Work = Works.Find(Gun);
	if (Work == nullptr) return false;
	TArray<const FKey*, TInlineAllocator<24>> Keys;
	for (const FKey& Key : Work->Keys) if (Key.Only == 0 || (Key.Only > 0) == bEmpty) Keys.Add(&Key);
	if (Keys.Num() < 2) return false;
	const FTransform Mag = OnMag(Gun, Own, Size, Seat);
	const FHand& H = Hands[1];
	const FVector Palm = H.Hand == INDEX_NONE ? FVector::ZeroVector : Rest[H.Hand].GetRotation().UnrotateVector(H.Frame.TransformVectorNoScale(FVector(8., 0., 1.6 * H.PalmSign)));   // from the wrist
	auto Place = [&](const FKey& Key)
	{
		if (Key.Kind == 0) return Grip;
		if (Key.Kind == 1)
		{
			const FQuat Tilt = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Key.Turn.X)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Key.Turn.Y)) * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Key.Turn.Z));
			return Mag * FTransform(Tilt, Seat + Key.Place - Tilt.RotateVector(Seat));
		}
		const FQuat Hand = Turn(Own, 1, Key.Fingers, Key.Thumb);
		return FTransform(Hand, Key.Place - Hand.RotateVector(Palm * Size));
	};
	int32 i = 0;
	while (i + 2 < Keys.Num() && Keys[i + 1]->At <= Time) ++i;
	const FTransform P0 = Place(*Keys[FMath::Max(i - 1, 0)]), P1 = Place(*Keys[i]), P2 = Place(*Keys[i + 1]), P3 = Place(*Keys[FMath::Min(i + 2, Keys.Num() - 1)]);
	const double T0 = i > 0 ? Keys[i - 1]->At : Keys[i]->At - 0.1, T1 = Keys[i]->At, T2 = Keys[i + 1]->At, T3 = i + 2 < Keys.Num() ? Keys[i + 2]->At : Keys[i + 1]->At + 0.1;
	const double Long = FMath::Max(T2 - T1, 0.001), T = FMath::Clamp((Time - T1) / Long, 0., 1.), S = T * T * (3. - 2. * T);
	// Through the places without a stop and without swinging past one; at rest where two keys share a place
	FVector At;
	for (int32 k = 0; k < 3; ++k)
	{
		auto Flow = [](double Before, double After) { return Before * After <= 0. ? 0. : 2. * Before * After / (Before + After); };
		const double V01 = i > 0 ? (P1.GetLocation()[k] - P0.GetLocation()[k]) / FMath::Max(T1 - T0, 0.001) : 0., V12 = (P2.GetLocation()[k] - P1.GetLocation()[k]) / Long;
		const double V23 = i + 2 < Keys.Num() ? (P3.GetLocation()[k] - P2.GetLocation()[k]) / FMath::Max(T3 - T2, 0.001) : 0.;
		At[k] = FMath::CubicInterp(P1.GetLocation()[k], Flow(V01, V12) * Long, P2.GetLocation()[k], Flow(V12, V23) * Long, T);
	}
	Now.Hand = FTransform(FQuat::Slerp(P1.GetRotation(), P2.GetRotation(), S), At);
	Now.From = Keys[i]->Shape;
	Now.To = Keys[i + 1]->Shape;
	Now.Share = S;
	Now.Free = FMath::Lerp(Keys[i]->Kind == 2 ? 1.f : 0.f, Keys[i + 1]->Kind == 2 ? 1.f : 0.f, S);
	return true;
}

FVector2D FHandShapes::PartAt(const FPart& Part, float Time)
{
	for (int32 i = 0; i < Part.Steps.Num(); ++i)
	{
		if (Part.Steps[i].X <= Time) continue;
		if (i == 0) break;
		const FVector& A = Part.Steps[i - 1];
		const FVector& B = Part.Steps[i];
		return FMath::Lerp(FVector2D(A.Y, A.Z), FVector2D(B.Y, B.Z), FMath::SmoothStep(A.X, B.X, (double)Time));
	}
	return Part.Steps.Num() && Part.Steps.Last().X <= Time ? FVector2D(Part.Steps.Last().Y, Part.Steps.Last().Z) : FVector2D::ZeroVector;
}

void FHandShapes::BeatAt(const FWork& Work, float Time, bool bEmpty, FVector& Move, FVector& Turn)
{
	const FBeat* From = nullptr;
	const FBeat* To = nullptr;
	for (const FBeat& Beat : Work.Beats)
	{
		if (Beat.Only != 0 && (Beat.Only > 0) != bEmpty) continue;
		if (Beat.At <= Time) From = &Beat;
		else { To = &Beat; break; }
	}
	const float T = From && To ? FMath::SmoothStep(From->At, To->At, Time) : 0.f;
	Move = From ? FMath::Lerp(From->Move, To ? To->Move : From->Move, (double)T) : FVector::ZeroVector;
	Turn = From ? FMath::Lerp(From->Turn, To ? To->Turn : From->Turn, (double)T) : FVector::ZeroVector;
}

void FHandShapes::TurnHand(const FString& Gun, float Time, FReloadKey& Key, const FVector& Slide) const
{
	const TArray<FTurn>* Steps = Turns.Find(Gun);
	if (Steps == nullptr || Steps->Num() == 0) return;
	int32 i = 0;
	while (i + 1 < Steps->Num() && (*Steps)[i + 1].At <= Time) ++i;
	const FTurn& A = (*Steps)[i];
	const FTurn& B = (*Steps)[FMath::Min(i + 1, Steps->Num() - 1)];
	const FQuat Was = FRotationMatrix::MakeFromXY(Key.Fingers, Key.Thumb).ToQuat();
	auto Of = [&](const FTurn& T) { return T.bOwn ? Was : FRotationMatrix::MakeFromXY(T.Fingers, T.Thumb).ToQuat(); };
	const double Share = B.At > A.At ? FMath::SmoothStep(0., 1., double((Time - A.At) / (B.At - A.At))) : 0.;
	FQuat Is = FQuat::Slerp(Of(A), Of(B), Share);
	const FVector Hold(8.2, 0., -2.9);   // the point the wrist was worked out from, see hold() in docs/weapons/make_lmg.py
	// "at": not moved from where it was made, but this very place on the gun, "on": a place that rides on the slide. From one such place to the next it goes without a stop
	const FVector Own = Key.Wrist + Was.RotateVector(Hold);
	auto Spot = [&](const FTurn& T) { return T.bRides ? T.Move + Slide : T.bAt ? T.Move : Own + T.Move; };
	FVector At = FMath::Lerp(Spot(A), Spot(B), Share);
	if (A.bAt && B.bAt && B.At > A.At)
	{
		const FTurn& Before = (*Steps)[FMath::Max(i - 1, 0)];
		const FTurn& After = (*Steps)[FMath::Min(i + 2, Steps->Num() - 1)];
		const double Long = B.At - A.At, T = FMath::Clamp((Time - A.At) / Long, 0., 1.);
		auto Flow = [](double In, double Out) { return In * Out <= 0. ? 0. : 2. * In * Out / (In + Out); };
		auto Through = [&](const FVector& Was0, const FVector& P, const FVector& Q, const FVector& Next)
		{
			FVector R;
			for (int32 k = 0; k < 3; ++k)
			{
				const double V = (Q[k] - P[k]) / Long;
				const double In = Before.bAt && A.At > Before.At ? (P[k] - Was0[k]) / (A.At - Before.At) : 0., Out = After.bAt && After.At > B.At ? (Next[k] - Q[k]) / (After.At - B.At) : 0.;
				R[k] = FMath::CubicInterp(P[k], Flow(In, V) * Long, Q[k], Flow(V, Out) * Long, T);
			}
			return R;
		};
		At = Through(Spot(Before), Spot(A), Spot(B), Spot(After));
		// The hand turns through these places as evenly as it moves: turned from one to the next by itself, it stood still for a moment at each
		Is = FRotationMatrix::MakeFromXY(Through(Before.Fingers, A.Fingers, B.Fingers, After.Fingers), Through(Before.Thumb, A.Thumb, B.Thumb, After.Thumb)).ToQuat();
	}
	Key.Wrist = At - Is.RotateVector(Hold);
	Key.Fingers = Is.GetAxisX();
	Key.Thumb = Is.GetAxisY();
}

const FHandShapes::FTrack* FHandShapes::FindTrack(const FString& Gun) { return Tracks.Find(Gun); }
const FHandShapes::FMag* FHandShapes::FindMag(const FString& Gun) { return Mags.Find(Gun); }

void FHandShapes::At(const FTrack& Track, float Time, FName& From, FName& To, float& Share)
{
	Share = 0.f;
	From = To = Track.Keys.Num() ? Track.Keys[0].Value : NAME_None;
	for (int32 i = 0; i < Track.Keys.Num(); ++i)
	{
		if (Track.Keys[i].Key > Time) { To = Track.Keys[i].Value; const float Before = i ? Track.Keys[i - 1].Key : 0.f; Share = FMath::SmoothStep(Before, Track.Keys[i].Key, Time); return; }
		From = To = Track.Keys[i].Value;
	}
}
