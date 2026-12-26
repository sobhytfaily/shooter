#include "KnifeHands.h"
#include "Shooter/ShooterCharacter.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

using namespace KnifeChannel;

namespace
{
	const ANSICHAR* const MovesText =
#include "KnifeMoves.inl"
	;
	const int16 TrackNumbers[] = {
#include "KnifeTracks.inl"
	};
	constexpr float TrackRate = 60.f;
	int32 MovesVersion = 0;
#if !UE_BUILD_SHIPPING
	FString MovesSet;
#endif

	constexpr double ThumbSize = 1.;
	const TCHAR* const MoveNames[] = { TEXT("hold"), TEXT("draw"), TEXT("slash_left"), TEXT("slash_right"), TEXT("stab"), TEXT("inspect"), TEXT("away"), TEXT("backstab") };

	struct FName2Channel { const TCHAR* Word; Type First; int32 Num; };
	const FName2Channel Words[] = { { TEXT("at"), AtX, 3 }, { TEXT("turn"), TurnP, 3 }, { TEXT("aim"), FingX, 6 }, { TEXT("view"), ViewP, 3 },
		{ TEXT("left"), LeftX, 3 }, { TEXT("left_aim"), LFingX, 6 }, { TEXT("left_curl"), LCurl1, 4 }, { TEXT("left_thumb"), LTipX, 3 }, { TEXT("left_wide"), LWide, 1 } };

	TArray<float> Numbers(const FString& Line)
	{
		TArray<FString> Parts;
		Line.ParseIntoArrayWS(Parts);
		TArray<float> Out;
		for (const FString& Part : Parts) Out.Add(FCString::Atof(*Part));
		return Out;
	}

	/** How fast it goes through every key, at rest at both ends. Smooth: the push never changes with a jump either */
	void Slopes(TArray<FKnifeMoves::FKey>& Keys, bool bSmooth)
	{
		const int32 Last = Keys.Num() - 1;
		auto Long = [&](int32 k) { return FMath::Max(Keys[k + 1].Time - Keys[k].Time, 1.e-4f); };
		auto Slope = [&](int32 k) { return (Keys[k + 1].Value - Keys[k].Value) / Long(k); };
		for (int32 k = 1; k < Last; ++k) Keys[k].Slope = (Slope(k - 1) * Long(k) + Slope(k) * Long(k - 1)) / (Long(k - 1) + Long(k));
		if (!bSmooth || Last < 2) return;
		TArray<double> B, D;
		for (int32 k = 1; k < Last; ++k)
		{
			B.Add(2. * (Long(k - 1) + Long(k)));
			D.Add(3. * (Long(k) * Slope(k - 1) + Long(k - 1) * Slope(k)));
			if (k > 1) { const double W = Long(k) / B[k - 2]; B[k - 1] -= W * Long(k - 2); D[k - 1] -= W * D[k - 2]; }
		}
		for (int32 k = Last - 1; k > 0; --k) Keys[k].Slope = (D[k - 1] - (k < Last - 1 ? Long(k - 1) * Keys[k + 1].Slope : 0.)) / B[k - 1];
	}

	/** Through all keys in one flow: the hand goes round a corner in an arc and does not stop there */
	float Flow(const TArray<FKnifeMoves::FKey>& Keys, float Time)
	{
		if (Keys.Num() == 0) return 0.f;
		if (Time <= Keys[0].Time) return Keys[0].Value;
		if (Time >= Keys.Last().Time) return Keys.Last().Value;
		int32 i = 0;
		while (Keys[i + 1].Time < Time) ++i;
		const float H = FMath::Max(Keys[i + 1].Time - Keys[i].Time, 1.e-4f), T = (Time - Keys[i].Time) / H, T2 = T * T, T3 = T2 * T;
		return (2 * T3 - 3 * T2 + 1) * Keys[i].Value + (T3 - 2 * T2 + T) * H * Keys[i].Slope + (3 * T2 - 2 * T3) * Keys[i + 1].Value + (T3 - T2) * H * Keys[i + 1].Slope;
	}
}

// ---------------------------------------------------------------- the moves
void FKnifeMoves::Read(const FString& Text)
{
	Moves.Reset();
	Holds.Reset();
	++MovesVersion;
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	FName Knife = TEXT("any");
	FMove* Move = nullptr;
	for (FString Line : Lines)
	{
		if (int32 Note; Line.FindChar('#', Note)) Line.LeftInline(Note);
		Line.TrimStartAndEndInline();
		FString Word, Rest;
		if (!Line.Split(TEXT(" "), &Word, &Rest)) { Word = Line; Rest.Reset(); }
		if (Word == TEXT("smooth") && Move) { Move->bSmooth = true; continue; }
		if (Word == TEXT("weight") && Move) { const TArray<float> N = Numbers(Rest); if (N.Num() == 2) { Move->Arm = N[0]; Move->Wrist = N[1]; } continue; }
		if (Word.IsEmpty() || Word.StartsWith(TEXT("R\"")) || Word.StartsWith(TEXT(")KM"))) continue;
		Rest.TrimStartInline();
		if (Word == TEXT("knife")) { Knife = *Rest; Move = nullptr; if (const FHold* Any = Holds.Find(TEXT("any")); Any && !Holds.Contains(Knife)) { const FHold Copy = *Any; Holds.Add(Knife, Copy); } else Holds.FindOrAdd(Knife); continue; }
		if (Word == TEXT("move"))
		{
			FString Name, Length;
			Rest.Split(TEXT(" "), &Name, &Length);
			Move = &Moves.FindOrAdd(Knife).Add(*Name);
			Move->Length = FCString::Atof(*Length);
			continue;
		}
		const TArray<float> N = Numbers(Rest);
		if (Move == nullptr)
		{
			FHold& Hold = Holds.FindOrAdd(Knife);
			if (Word == TEXT("at") && N.Num() == 3) Hold.At = FVector(N[0], N[1], N[2]);
			else if (Word == TEXT("fingers") && N.Num() == 3) Hold.Fingers = FVector(N[0], N[1], N[2]);
			else if (Word == TEXT("thumbs") && N.Num() == 3) Hold.Thumb = FVector(N[0], N[1], N[2]);
			else if (Word == TEXT("lean") && N.Num() == 1) Hold.Lean = N[0];
			else if (Word == TEXT("size") && N.Num() == 1) Hold.Size = N[0];
			else if (Word == TEXT("slim") && N.Num() == 1) Hold.Slim = N[0];
			else if (Word == TEXT("twist") && N.Num() == 1) Hold.Twist = N[0];
			else if (Word == TEXT("in_hand") && N.Num() == 3) Hold.InHand = FVector(N[0], N[1], N[2]);
			else if (Word == TEXT("left") && N.Num() == 3) Hold.LeftAt = FVector(N[0], N[1], N[2]);
			else if (Word == TEXT("left_fingers") && N.Num() == 3) Hold.LeftFingers = FVector(N[0], N[1], N[2]);
			else if (Word == TEXT("left_thumbs") && N.Num() == 3) Hold.LeftThumb = FVector(N[0], N[1], N[2]);
			else if (Word == TEXT("left_thumb") && N.Num() == 3) Hold.LeftTip = FVector(N[0], N[1], N[2]);
			else if (Word == TEXT("left_curl") && N.Num() == 4) for (int32 k = 0; k < 4; ++k) Hold.LeftCurl[k] = N[k];
			else if (Word == TEXT("left_wide") && N.Num() == 1) Hold.LeftWide = N[0];
			continue;
		}
		if (Word == TEXT("sound"))
		{
			TArray<FString> Keys;
			Rest.ParseIntoArray(Keys, TEXT("|"));
			for (const FString& Key : Keys) { TArray<FString> W; Key.ParseIntoArrayWS(W); if (W.Num() == 3) Move->Cues.Add({ FCString::Atof(*W[0]), FName(*W[1]), FCString::Atof(*W[2]) }); }
			continue;
		}
		for (const FName2Channel& Each : Words)
		{
			if (Word != Each.Word) continue;
			TArray<FString> Keys;
			Rest.ParseIntoArray(Keys, TEXT("|"));
			const FHold& Own = Holds.FindOrAdd(Knife);
			TArray<float, TInlineAllocator<6>> Held;   // kept as how far it is from the hold
			auto Put = [&Held](const FVector& V) { Held.Add(V.X); Held.Add(V.Y); Held.Add(V.Z); };
			if (Each.First == FingX) { Put(Own.Fingers); Put(Own.Thumb); }
			else if (Each.First == LFingX) { Put(Own.LeftFingers); Put(Own.LeftThumb); }
			else if (Each.First == LCurl1) Held.Append(Own.LeftCurl, 4);
			else if (Each.First == LTipX) Put(Own.LeftTip);
			else if (Each.First == LWide) Held.Add(Own.LeftWide);
			for (const FString& Key : Keys)
			{
				TArray<float> V = Numbers(Key);
				// Where the hand points is kept as how far that is from the hold: "hold" alone is the hold
				if (Held.Num() == Each.Num)
				{
					if (Key.Contains(TEXT("hold"))) { V.SetNum(1); for (int32 k = 0; k < Each.Num; ++k) V.Add(0.f); }
					else if (V.Num() == Each.Num + 1) for (int32 k = 0; k < Each.Num; ++k) V[k + 1] -= Held[k];
				}
				if (V.Num() != Each.Num + 1) { UE_LOG(LogTemp, Warning, TEXT("KnifeMoves: %s, %s: \"%s\""), *Knife.ToString(), Each.Word, *Key); continue; }
				for (int32 k = 0; k < Each.Num; ++k) Move->Keys[Each.First + k].Add({ V[0], V[k + 1] });
			}
		}
	}
	for (auto& Own : Moves) for (auto& Each : Own.Value) for (TArray<FKey>& Keys : Each.Value.Keys) Slopes(Keys, Each.Value.bSmooth);
}

/** For every knife: the closed hand, how many moves, and for each which it is, how many rows, the rows. 29 numbers a row, see docs/weapons/knives/hands/pack.js */
void FKnifeMoves::ReadTracks(TConstArrayView<int16> N)
{
	Tracks.Reset();
	int32 At = 0;
	auto Next = [&]() { return N.IsValidIndex(At) ? (double)N[At++] : 0.; };
	auto Row = [&]()
	{
		FKnifeGrasp G;
		for (int32 k = 0; k < 3; ++k) G.At[k] = Next() / 200.;
		double Q[4];
		for (double& Each : Q) Each = Next() / 32000.;
		G.Turn = FQuat(Q[0], Q[1], Q[2], Q[3]).GetNormalized();
		for (float& Each : G.Joints) Each = Next() / 20.;
		for (auto& Finger : G.Curl) for (float& Each : Finger) Each = Next() / 100.;
		for (int32 k = 0; k < 3; ++k) G.Thumb[k] = Next() / 500.;
		G.bFree = Next() > 0.;
		return G;
	};
	for (const FKnifeShape& Shape : KnifeLook::All())
	{
		if (At >= N.Num()) break;
		FTracks& Own = Tracks.Add(Shape.Key);
		Own.Held = Row();
		for (int32 Left = Next(); Left > 0; --Left)
		{
			TArray<FKnifeGrasp>& Rows = Own.Moves.Add((int32)Next());
			for (int32 Num = Next(); Num > 0 && At < N.Num(); --Num) Rows.Add(Row());
		}
	}
}

int32 FKnifeMoves::GetVersion() { return MovesVersion; }
#if !UE_BUILD_SHIPPING
void FKnifeMoves::UseSet(const FString& Name) { MovesSet = Name; }
FString FKnifeMoves::GetSet() { return MovesSet; }
#endif

const FKnifeMoves& FKnifeMoves::Get()
{
	static FKnifeMoves All;
	static bool bRead = false;
#if !UE_BUILD_SHIPPING
	static double Next = 0.;
	static FDateTime Read, ReadToo;
	static FString ReadSet;
	if (const double Now = FPlatformTime::Seconds(); Now > Next || MovesSet != ReadSet)
	{
		Next = Now + 0.5;
		const FString Dir = MovesSet.IsEmpty() ? FPaths::ProjectDir() / TEXT("Source/Shooter/Knife") : FPaths::ProjectSavedDir() / TEXT("Knives/sets") / MovesSet;
		if (MovesSet != ReadSet) { ReadSet = MovesSet; Read = ReadToo = FDateTime(); }
		const FString File = Dir / TEXT("KnifeMoves.inl");
		const FDateTime Changed = IFileManager::Get().GetTimeStamp(*File);
		FString Text;
		if (Changed != FDateTime::MinValue() && Changed != Read && FFileHelper::LoadFileToString(Text, *File)) { All.Read(Text); Read = Changed; }
		const FString Too = Dir / TEXT("KnifeTracks.inl");
		const FDateTime ChangedToo = IFileManager::Get().GetTimeStamp(*Too);
		if (ChangedToo != FDateTime::MinValue() && ChangedToo != ReadToo && FFileHelper::LoadFileToString(Text, *Too))
		{
			TArray<int16> N;
			bool bNote = false;
			for (const TCHAR* C = *Text; *C; ++C)
			{
				if (*C == '/') bNote = true;
				else if (*C == '\n') bNote = false;
				else if (!bNote && (*C == '-' || FChar::IsDigit(*C))) { TCHAR* End = nullptr; N.Add((int16)FCString::Strtoi(C, &End, 10)); C = End - 1; }
			}
			All.ReadTracks(N);
			ReadToo = ChangedToo;
		}
	}
#endif
	if (!bRead)
	{
		if (All.Moves.Num() == 0) All.Read(ANSI_TO_TCHAR(MovesText));
		if (All.Tracks.Num() == 0) All.ReadTracks(MakeArrayView(TrackNumbers, UE_ARRAY_COUNT(TrackNumbers)));
		bRead = true;
	}
	return All;
}

namespace
{
	/** "slash_left", then "slash_left2", "slash_left3" ... */
	FName NameOf(EKnifeMove Move, int32 Variant)
	{
		return Variant <= 0 ? FName(MoveNames[(int32)Move]) : FName(*FString::Printf(TEXT("%s%d"), MoveNames[(int32)Move], Variant + 1));
	}
}

const FKnifeMoves::FMove* FKnifeMoves::Find(FName Knife, EKnifeMove Move, int32 Variant) const
{
	for (const FName Of : { Knife, FName(TEXT("any")) })
		if (const TMap<FName, FMove>* Own = Moves.Find(Of))
			if (const FMove* First = Own->Find(NameOf(Move, 0))) { const FMove* Other = Variant > 0 ? Own->Find(NameOf(Move, Variant)) : nullptr; return Other ? Other : First; }
	return Move == EKnifeMove::Backstab ? Find(Knife, EKnifeMove::Stab, Variant) : nullptr;   // one that has none of its own yet
}

int32 FKnifeMoves::NumVariants(FName Knife, EKnifeMove Move) const
{
	for (const FName Of : { Knife, FName(TEXT("any")) })
	{
		const TMap<FName, FMove>* Own = Moves.Find(Of);
		if (Own == nullptr || !Own->Contains(NameOf(Move, 0))) continue;
		int32 Num = 1;
		while (Own->Contains(NameOf(Move, Num))) ++Num;
		return Num;
	}
	return 1;
}

const FKnifeMoves::FHold& FKnifeMoves::GetHold(FName Knife) const
{
	static const FHold Plain;
	if (const FHold* Own = Holds.Find(Knife)) return *Own;
	const FHold* Any = Holds.Find(TEXT("any"));
	return Any ? *Any : Plain;
}

const FKnifeGrasp& FKnifeMoves::GetGrasp(FName Knife) const
{
	static const FKnifeGrasp Plain;
	const FTracks* Own = Tracks.Find(Knife);
	return Own ? Own->Held : Plain;
}

FKnifeGrasp FKnifeGrasp::Between(const FKnifeGrasp& A, const FKnifeGrasp& B, float Share)
{
	FKnifeGrasp Out = B;
	Out.At = FMath::Lerp(A.At, B.At, (double)Share);
	Out.Turn = FQuat::Slerp(A.Turn, B.Turn, Share);
	for (int32 k = 0; k < 2; ++k) Out.Joints[k] = FMath::Lerp(A.Joints[k], B.Joints[k], Share);
	for (int32 f = 0; f < 4; ++f) for (int32 j = 0; j < 4; ++j) Out.Curl[f][j] = FMath::Lerp(A.Curl[f][j], B.Curl[f][j], Share);
	Out.Thumb = FMath::Lerp(A.Thumb, B.Thumb, (double)Share);
	return Out;
}

FKnifeGrasp FKnifeGrasp::Along(const FKnifeGrasp& A, const FKnifeGrasp& B, const FKnifeGrasp& C, const FKnifeGrasp& D, float Share)
{
	const double T = Share, T2 = T * T, T3 = T2 * T;
	const double W[4] = { 0.5 * (-T3 + 2. * T2 - T), 0.5 * (3. * T3 - 5. * T2 + 2.), 0.5 * (-3. * T3 + 4. * T2 + T), 0.5 * (T3 - T2) };
	auto Mix = [&W](auto P, auto Q, auto R, auto S) { return P * W[0] + Q * W[1] + R * W[2] + S * W[3]; };
	FKnifeGrasp Out = C;
	Out.At = Mix(A.At, B.At, C.At, D.At);
	FQuat QA = A.Turn, QC = C.Turn, QD = D.Turn;
	QA.EnforceShortestArcWith(B.Turn);
	QC.EnforceShortestArcWith(B.Turn);
	QD.EnforceShortestArcWith(QC);
	Out.Turn = Mix(QA, B.Turn, QC, QD).GetNormalized();
	for (int32 k = 0; k < 2; ++k) Out.Joints[k] = Mix((double)A.Joints[k], (double)B.Joints[k], (double)C.Joints[k], (double)D.Joints[k]);
	for (int32 f = 0; f < 4; ++f) for (int32 j = 0; j < 4; ++j) Out.Curl[f][j] = Mix((double)A.Curl[f][j], (double)B.Curl[f][j], (double)C.Curl[f][j], (double)D.Curl[f][j]);
	Out.Thumb = Mix(A.Thumb, B.Thumb, C.Thumb, D.Thumb);
	return Out;
}

FKnifeMoment FKnifeMoves::At(FName Knife, EKnifeMove Which, float Time, int32 Variant) const
{
	FKnifeMoment Out;
	const FMove* Move = Find(Knife, Which, Variant);
	if (Move) for (int32 i = 0; i < Num; ++i) Out.V[i] = Flow(Move->Keys[i], Time);
	Out.Grasp = GetGrasp(Knife);
	const FTracks* Own = Tracks.Find(Knife);
	if (const TArray<FKnifeGrasp>* Rows = Own ? Own->Moves.Find((int32)Which + 8 * Variant) : nullptr; Rows && Rows->Num() > 1)
	{
		const float Row = FMath::Clamp(Time * TrackRate, 0.f, Rows->Num() - 1.f);
		const int32 Low = FMath::Min(FMath::FloorToInt32(Row), Rows->Num() - 2);
		Out.Grasp = FKnifeGrasp::Along((*Rows)[FMath::Max(Low - 1, 0)], (*Rows)[Low], (*Rows)[Low + 1], (*Rows)[FMath::Min(Low + 2, Rows->Num() - 1)], Row - Low);
	}
	return Out;
}

// ---------------------------------------------------------------- the hands
void FKnifeHands::Learn(const FReferenceSkeleton& Skeleton)
{
	const TArray<FTransform>& Local = Skeleton.GetRefBonePose();
	Rest.SetNum(Local.Num());
	for (int32 i = 0; i < Local.Num(); ++i) Rest[i] = Skeleton.GetParentIndex(i) == INDEX_NONE ? Local[i] : Local[i] * Rest[Skeleton.GetParentIndex(i)];
	static const TCHAR* const Fingers[] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FHand& H = Hands[Side];
		const TCHAR* End = Side == 0 ? TEXT("r") : TEXT("l");
		auto Bone = [&](const TCHAR* Name) { return Skeleton.FindBoneIndex(*FString::Printf(TEXT("%s_%s"), Name, End)); };
		H.Upper = Bone(TEXT("upperarm"));
		H.Lower = Bone(TEXT("lowerarm"));
		H.Hand = Bone(TEXT("hand"));
		bool bAll = H.Upper != INDEX_NONE && H.Lower != INDEX_NONE && H.Hand != INDEX_NONE;
		for (int32 f = 0; f < 5; ++f) for (int32 j = 0; j < 3; ++j) { H.Joints[f][j] = Bone(*FString::Printf(TEXT("%s_0%d"), Fingers[f], j + 1)); bAll &= H.Joints[f][j] != INDEX_NONE; }
		if (!bAll) { H.Hand = INDEX_NONE; continue; }
		const FVector Wrist = Rest[H.Hand].GetLocation();
		const FVector Along = (Rest[H.Joints[1][0]].GetLocation() - Wrist).GetSafeNormal();
		const FVector Thumb = Rest[H.Joints[0][0]].GetLocation() - Rest[H.Joints[3][0]].GetLocation();
		H.Frame = FTransform(FRotationMatrix::MakeFromXY(Along, Thumb).ToQuat(), Wrist);
		const FVector Palm = FVector(0., 0., Side == 0 ? 1. : -1.);
		for (int32 f = 0; f < 5; ++f)
		{
			const FVector Way = H.Frame.InverseTransformVectorNoScale(Rest[H.Joints[f][1]].GetLocation() - Rest[H.Joints[f][0]].GetLocation()).GetSafeNormal();
			H.Axis[f] = FVector::CrossProduct(Way, Palm).GetSafeNormal();
		}
	}
}

FTransform FKnifeHands::GetInFist(FName Knife)
{
	const FKnifeMoves::FHold& Hold = FKnifeMoves::Get().GetHold(Knife);
	const bool bReverse = KnifeLook::Find(Knife).bReverse;
	const double Lean = FMath::DegreesToRadians(Hold.Lean), Way = bReverse ? -1. : 1.;
	const FVector Tip(FMath::Sin(Lean), FMath::Cos(Lean) * Way, 0.), Back(-FMath::Cos(Lean), FMath::Sin(Lean) * Way, 0.);
	return FTransform(FRotationMatrix::MakeFromYZ(Tip, Back).ToQuat(), FVector(8.7, 0.2, 2.75) + Hold.InHand, FVector(Hold.Size));
}

static TAutoConsoleVariable<float> CVarThumbTip(TEXT("knife.ThumbTip"), 1.f, TEXT("How much of the bend in the last joint of the left thumb is taken out beside a knife, 0 = as reached"));
static TAutoConsoleVariable<float> CVarThumbLift(TEXT("knife.ThumbLift"), 0.f, TEXT("Degrees past straight, against the shape of the glove"));

void FKnifeHands::PoseArm(TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton, int32 Side, const FTransform& Hand, const float (&Curl)[4][4], const FVector& ThumbTip, float Slim)
{
	const FHand& H = Hands[Side];
	auto Under = [&](int32 Bone, int32 Top) { return Bone == Top || Skeleton.BoneIsChildOf(Bone, Top); };
	auto Bend = [&](int32 Top, const FQuat& Q)
	{
		const FVector Pivot = Pose[Top].GetLocation();
		for (int32 Bone = Top; Bone < Pose.Num(); ++Bone)
			if (Under(Bone, Top)) { Pose[Bone].SetLocation(Pivot + Q.RotateVector(Pose[Bone].GetLocation() - Pivot)); Pose[Bone].SetRotation(Q * Pose[Bone].GetRotation()); }
	};
	// Fingers, still in the reference pose. The one in the ring is a little slimmer than the glove
	if (Slim < 1.f) for (int32 j = 0; j < 3; ++j) Pose[H.Joints[0][j]].SetScale3D(FVector(1., Slim, Slim));
	for (int32 f = 0; f < 4; ++f)
	{
		const FVector Axis = H.Frame.TransformVectorNoScale(H.Axis[f]);
		for (int32 j = 0; j < 3; ++j) Bend(H.Joints[f][j], FQuat(Axis, FMath::DegreesToRadians(Curl[f][j])));
		Bend(H.Joints[f][0], FQuat(H.Frame.GetUnitAxis(EAxis::Z), FMath::DegreesToRadians(Curl[f][3])));
		// A finger held out straight looks longer than the curled ones beside it: a tenth less, along its own line
		const double Less = Side == 1 ? 0.1 * (1. - FMath::SmoothStep(15.f, 45.f, Curl[f][0] + Curl[f][1] + Curl[f][2])) : 0.;
		if (Less <= 0.) continue;
		const FVector Root = Pose[H.Joints[f][0]].GetLocation();
		for (int32 Bone = H.Joints[f][0]; Bone < Pose.Num(); ++Bone)
			if (Under(Bone, H.Joints[f][0])) { Pose[Bone].SetLocation(Root + (Pose[Bone].GetLocation() - Root) * (1. - Less)); Pose[Bone].SetScale3D(FVector(1. - Less, 1., 1.)); }
	}
	{
		FVector P[4], Old[4];
		for (int32 j = 0; j < 3; ++j) Old[j] = Pose[H.Joints[4][j]].GetLocation();
		Old[3] = Old[2] + (Old[2] - Old[1]).GetSafeNormal() * 2.6;
		double Long[3];
		P[0] = Old[0];
		for (int32 j = 0; j < 3; ++j) { Long[j] = (Old[j + 1] - Old[j]).Size() * ThumbSize; P[j + 1] = P[j] + (Old[j + 1] - Old[j]) * ThumbSize; }
		const FVector Goal = H.Frame.TransformPosition(ThumbTip);
		for (int32 Pass = 0; Pass < 12; ++Pass)
		{
			P[3] = Goal;
			for (int32 j = 2; j > 0; --j) P[j] = P[j + 1] + (P[j] - P[j + 1]).GetSafeNormal() * Long[j];
			for (int32 j = 0; j < 3; ++j) P[j + 1] = P[j] + (P[j + 1] - P[j]).GetSafeNormal() * Long[j];
		}
		if (Side == 1)
		{
			// The end of the free thumb runs on in its own line. Bent as the tip was reached for, it hung down like a hook
			const FVector Before = (P[2] - P[1]).GetSafeNormal(), End = (P[3] - P[2]).GetSafeNormal();
			const double Off = FMath::Acos(FMath::Clamp(Before | End, -1., 1.));
			FVector Axis = (End ^ Before).GetSafeNormal();
			if (Axis.IsNearlyZero()) Axis = (Before ^ (P[1] - P[0])).GetSafeNormal();
			const FVector To = FQuat(Axis, Off * CVarThumbTip.GetValueOnGameThread() + FMath::DegreesToRadians(CVarThumbLift.GetValueOnGameThread())).RotateVector(End);
			P[3] = P[2] + To * Long[2];
		}
		for (int32 j = 0; j < 3; ++j)
		{
			const FVector Is = j < 2 ? Pose[H.Joints[4][j + 1]].GetLocation() - Pose[H.Joints[4][j]].GetLocation() : Pose[H.Joints[4][2]].GetRotation() * Rest[H.Joints[4][2]].GetRotation().Inverse() * (Old[3] - Old[2]);
			Bend(H.Joints[4][j], FQuat::FindBetweenVectors(Is, P[j + 1] - P[j]));
		}
		const FVector Root = Pose[H.Joints[4][0]].GetLocation();
		for (int32 Bone = H.Joints[4][0]; Bone < Pose.Num(); ++Bone)
			if (Under(Bone, H.Joints[4][0])) { Pose[Bone].SetLocation(Root + (Pose[Bone].GetLocation() - Root) * ThumbSize); Pose[Bone].SetScale3D(Pose[Bone].GetScale3D() * ThumbSize); }
	}
	// The hand to its place
	const FTransform Move = H.Frame.Inverse() * Hand;
	for (int32 Bone = H.Hand; Bone < Pose.Num(); ++Bone) if (Under(Bone, H.Hand)) { const FVector Size = Pose[Bone].GetScale3D(); Pose[Bone] = FTransform(Move.GetRotation() * Pose[Bone].GetRotation(), Move.TransformPositionNoScale(Pose[Bone].GetLocation()), Size); }

	// Shoulder under the eyes, the elbow low and outside. These arms are as long as they have to be
	const FVector OldShoulder = Rest[H.Upper].GetLocation(), OldElbow = Rest[H.Lower].GetLocation(), OldWrist = Rest[H.Hand].GetLocation(), Wrist = Hand.GetLocation();
	const double UpperLen = (OldElbow - OldShoulder).Size(), LowerLen = (OldWrist - OldElbow).Size(), Out = Side == 0 ? -1. : 1.;
	FVector Shoulder(20. * Out, -3., -31.);
	const FVector Pole(62. * Out, -12., -105.);
	FVector ToWrist = Wrist - Shoulder;
	double Reach = ToWrist.Size();
	ToWrist /= FMath::Max(Reach, 1.);
	const double Most = (UpperLen + LowerLen) * 0.97;
	if (Reach > Most) { Shoulder = Wrist - ToWrist * Most; Reach = Most; }
	Reach = FMath::Max(Reach, FMath::Abs(UpperLen - LowerLen) + 1.);
	const FVector Side3 = FVector::VectorPlaneProject(Pole - Shoulder, ToWrist).GetSafeNormal();
	const double Along = (UpperLen * UpperLen - LowerLen * LowerLen + Reach * Reach) / (2. * Reach);
	FVector Elbow = Shoulder + ToWrist * Along + Side3 * FMath::Sqrt(FMath::Max(0., UpperLen * UpperLen - Along * Along));
	// No hard angle at the wrist, as with the guns: the forearm comes from behind the hand and takes the elbow along
	{
		const FVector HandWay = Hand.GetRotation().GetAxisX(), Forearm = (Wrist - Elbow).GetSafeNormal();
		const double Angle = FMath::Acos(FMath::Clamp(Forearm | HandWay, -1., 1.)), Limit = FMath::DegreesToRadians(24.);
		if (Side == 0) WristWas = FMath::RadiansToDegrees(Angle);
		if (Angle > Limit)
		{
			const FVector Way = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Forearm, HandWay), (Angle - Limit) / Angle).RotateVector(Forearm).GetSafeNormal();
			Elbow = Wrist - Way * LowerLen;
			Shoulder = Elbow + (Shoulder - Elbow).GetSafeNormal() * UpperLen;
		}
	}
	const FQuat UpperTurn = FQuat::FindBetweenVectors(OldElbow - OldShoulder, Elbow - Shoulder);
	// The forearm rolls with the hand, or the glove is wrung at the wrist
	const FQuat Swing0 = FQuat::FindBetweenVectors(OldWrist - OldElbow, Wrist - Elbow);
	FQuat Swing, Twist;
	(Move.GetRotation() * Swing0.Inverse()).ToSwingTwist((Wrist - Elbow).GetSafeNormal(), Swing, Twist);
	const FQuat LowerTurn = Twist * Swing0;
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		if (Under(Bone, H.Hand) || !Under(Bone, H.Upper)) continue;
		const bool bLower = Under(Bone, H.Lower);
		const FQuat& Q = bLower ? LowerTurn : UpperTurn;
		Pose[Bone] = FTransform(Q * Rest[Bone].GetRotation(), (bLower ? Elbow : Shoulder) + Q.RotateVector(Rest[Bone].GetLocation() - (bLower ? OldElbow : OldShoulder)), Rest[Bone].GetScale3D());
	}
	if (Side == 0) WristBend = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((Wrist - Elbow).GetSafeNormal() | Hand.GetRotation().GetAxisX(), -1., 1.)));
}

void FKnifeHands::FWeight::Follow(const FVector& NewGoal, const FQuat& NewTurn, float DeltaTime)
{
	if (!bRests || DeltaTime > 0.25f)
	{
		At = Goal = NewGoal; Turn = TurnGoal = NewTurn; Speed = Spin = FVector::ZeroVector; bRests = true;
		return;
	}
	if (DeltaTime <= UE_SMALL_NUMBER) return;
	// Beats a second, how much it swings past, and how much of the goal's own speed it takes along. The arm is quick, the wrist comes a moment later
	const double ArmBeat = Arm, WristBeat = Wrist;
	constexpr double ArmEase = 0.72, ArmAlong = 1.5, WristEase = 0.58, WristAlong = 1.15;
	auto Weigh = [](double Beat, double Ease, double Along, double& A, double& B, double& C) { A = Ease / (UE_DOUBLE_PI * Beat); B = 1. / FMath::Square(UE_DOUBLE_TWO_PI * Beat); C = Along * Ease / (UE_DOUBLE_TWO_PI * Beat); };
	double A0, B0, C0, A1, B1, C1;
	Weigh(ArmBeat, ArmEase, ArmAlong, A0, B0, C0);
	Weigh(WristBeat, WristEase, WristAlong, A1, B1, C1);
	auto Between = [](FQuat To, const FQuat& Of) { To.EnforceShortestArcWith(Of); return (To * Of.Inverse()).ToRotationVector(); };
	const FVector GoalSpeed = (NewGoal - Goal) / DeltaTime, GoalSpin = Between(NewTurn, TurnGoal) / DeltaTime, WasGoal = Goal;
	const FQuat FromTurn = TurnGoal;
	const int32 Bits = FMath::Clamp(FMath::CeilToInt(DeltaTime * 480.f), 1, 120);
	const double Dt = DeltaTime / Bits;
	for (int32 i = 1; i <= Bits; ++i)
	{
		const double Share = (double)i / Bits;
		At += Speed * Dt;
		Speed += (FMath::Lerp(WasGoal, NewGoal, Share) + GoalSpeed * C0 - At - Speed * A0) / B0 * Dt;
		Turn = (FQuat::MakeFromRotationVector(Spin * Dt) * Turn).GetNormalized();
		Spin += (Between(FQuat::Slerp(FromTurn, NewTurn, Share), Turn) + GoalSpin * C1 - Spin * A1) / B1 * Dt;
	}
	Goal = NewGoal;
	TurnGoal = NewTurn;
}

FTransform FKnifeHands::Sway(const AShooterCharacter& Character, float DeltaTime)
{
	const UCharacterMovementComponent* Legs = Character.GetCharacterMovement();
	const float Speed = Character.GetVelocity().Size2D();
	const bool bAir = Legs && Legs->IsFalling();
	Run = FMath::FInterpTo(Run, Character.IsSprinting() && !bAir && Speed > 100.f ? 1.f : 0.f, DeltaTime, 8.f);
	Air = FMath::FInterpTo(Air, bAir ? 1.f : 0.f, DeltaTime, 8.f);
	Low = FMath::FInterpTo(Low, Character.IsSliding() ? 1.6f : Character.bIsCrouched ? 1.f : 0.f, DeltaTime, 8.f);
	Steps = FMath::FInterpTo(Steps, bAir ? 0.f : FMath::Clamp(Speed / 600.f, 0.f, 1.3f), DeltaTime, 8.f);
	Phase = FMath::Fmod(Phase + Speed * DeltaTime / 290.f * UE_TWO_PI, UE_TWO_PI);
	const FRotator View = Character.GetControlRotation(), Turned = (View - LastView).GetNormalized();
	LastView = View;
	const FVector2D Rate = DeltaTime > UE_SMALL_NUMBER ? FVector2D(Turned.Yaw, Turned.Pitch) / DeltaTime : FVector2D::ZeroVector;
	Trail = FMath::Vector2DInterpTo(Trail, FVector2D(FMath::Clamp(Rate.X * 0.014, -4., 4.), FMath::Clamp(Rate.Y * 0.014, -4., 4.)), DeltaTime, 9.f);
	const FVector Local = FRotator(0.f, View.Yaw, 0.f).UnrotateVector(Character.GetVelocity()) / 450.f;
	Lag = FMath::Vector2DInterpTo(Lag, FVector2D(FMath::Clamp(Local.X, -1.4, 1.4), FMath::Clamp(Local.Y, -1.4, 1.4)), DeltaTime, 7.f);
	if (bAir) Fall = FMath::Max(0.f, -Character.GetVelocity().Z);
	else if (Fall > 0.f) { if (Fall > 150.f) DipSpeed -= FMath::Min(Fall, 1000.f) * 0.16f; Fall = 0.f; }
	for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0.f; Left -= 0.005f) { const float Dt = FMath::Min(Left, 0.005f); DipSpeed += (-190.f * Dip - 19.f * DipSpeed) * Dt; Dip += DipSpeed * Dt; }

	const float Time = Character.GetWorld()->GetTimeSeconds(), Step = FMath::Sin(Phase), Foot = FMath::Pow(FMath::Abs(FMath::Cos(Phase)), 1.6f);
	FVector Off(0., 0., FMath::Sin(Time * 1.7f) * 0.14f);
	FRotator Way(FMath::Sin(Time * 1.7f + 0.9f) * 0.5f, FMath::PerlinNoise1D(Time * 0.5f) * 0.9f, FMath::PerlinNoise1D(Time * 0.4f + 9.f) * 1.4f);
	// Barely: both hands stay calm in the picture, also at full speed
	Off.Y += Step * FMath::Lerp(0.25f, 0.55f, Run) * Steps;
	Off.Z -= Foot * FMath::Lerp(0.25f, 0.45f, Run) * Steps;
	Off.X -= Foot * FMath::Lerp(0.1f, 0.3f, Run) * Steps;
	Way += FRotator(-Foot * FMath::Lerp(0.15f, 0.3f, Run), Step * FMath::Lerp(0.15f, 0.35f, Run), Step * FMath::Lerp(0.4f, 0.9f, Run)) * Steps;
	Way += FRotator(-Trail.Y, -Trail.X, Lag.Y * 1.8f);
	Off += FVector(-Lag.X * 0.45f, -Lag.Y * 0.5f, -Air * 1.2f + Dip);
	Way.Pitch += Dip * 1.3f;
	Off += FVector(-1.f, -1.2f, 0.8f) * Low;
	Way.Roll -= 6.f * Low;
	return FTransform(Way.Quaternion(), Off);
}

#if !UE_BUILD_SHIPPING
FKnifeHands::FPosed FKnifeHands::Posed;
#endif

void FKnifeHands::Hide()
{
	Parts.Show(false);
	Shown = EKnifeMove::None;
	ShownTime = 0.f;
	Now = {};
	Weight.bRests = LeftWeight.bRests = false;
	MetAgo = 10.f;
}

void FKnifeHands::Met(bool bBody, bool bStab)
{
	MetAgo = 0.f;
	MetHard = bBody ? (bStab ? 0.07f : 0.045f) : 0.05f;
	// Flesh takes the speed out of it, a wall throws it back
	Weight.Speed *= bBody ? 0.35 : -0.25;
	Weight.Spin *= bBody ? 0.4 : -0.3;
}

void FKnifeHands::Tick(AShooterCharacter& Character, UPoseableMeshComponent& Arms, const UKnifeComponent& Knife, const FTransform& Eyes, float DeltaTime, TFunctionRef<void(UStaticMeshComponent*)> Setup)
{
	const USkinnedAsset* Asset = Arms.GetSkinnedAsset();
	if (Asset == nullptr) return;
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	if (Arms.BoneSpaceTransforms.Num() != Skeleton.GetNum()) return;
	const FKnifeMoves& Moves = FKnifeMoves::Get();
	const FName Kind = Knife.GetKnife();
	if (LearnedFrom.Get() != Asset) { Learn(Skeleton); LearnedFrom = Asset; }
	if (Hands[0].Hand == INDEX_NONE) return;
	Parts.Take(&Character, Kind, Knife.GetFinish(), Setup, 1.f);

	// Which move, and how far into it. One that is longer than the rules need plays out as long as nothing else is asked for
	const EKnifeMove Asked = Knife.GetMove();
	const FKnifeMoves::FMove* Playing = Moves.Find(Kind, Shown, Variant);
	const float AskedTime = Knife.GetMoveTime();
	const float Before = ShownTime, Pace = Shown == EKnifeMove::Draw ? KnifeRules::DrawPace : 1.f;
	bool bNew = false;
	if (Asked != EKnifeMove::None) bNew = Asked != Shown || AskedTime < ShownTime - 0.02f;
	else bNew = Shown != EKnifeMove::None && (Playing == nullptr || ShownTime + DeltaTime * Pace >= Playing->Length);
	if (bNew)
	{
		Then = Now;
		Shown = Asked;
		ShownTime = Asked == EKnifeMove::None ? 0.f : AskedTime;
		Variant = Shown == EKnifeMove::None ? 0 : Played[(int32)Shown]++ % Moves.NumVariants(Kind, Shown);
		if (Shown == EKnifeMove::Draw) FMemory::Memzero(Played);
		MetAgo = 10.f;
		Playing = Moves.Find(Kind, Shown, Variant);
		const FKnifeMoment First = Moves.At(Kind, Shown, ShownTime, Variant);
		for (int32 i = 0; i < Num; ++i) From.V[i] = Then.V[i] - First.V[i];
		Since = 0.f;
		const bool bCut = Shown == EKnifeMove::SlashLeft || Shown == EKnifeMove::SlashRight || Shown == EKnifeMove::Stab || Shown == EKnifeMove::Backstab;
		Over = Shown == EKnifeMove::Draw ? 0.f : bCut ? 0.07f : Shown == EKnifeMove::None ? 0.22f : 0.16f;
	}
	else { ShownTime = Asked != EKnifeMove::None ? AskedTime : ShownTime + DeltaTime * Pace; Since += DeltaTime; }
	// Held back where it met something, then it catches up
	MetAgo += DeltaTime;
	const float Late = MetHard * FMath::SmoothStep(0.f, MetHard, MetAgo) * (1.f - FMath::SmoothStep(MetHard, MetHard + 0.22f, MetAgo));
	Now = Moves.At(Kind, Shown, FMath::Max(0.f, ShownTime - Late), Variant);
	if (Playing && OnCue) for (const FKnifeMoves::FCue& Cue : Playing->Cues) if (Cue.Time <= ShownTime && (bNew || Cue.Time > Before)) OnCue(Cue.Sound, Cue.Volume);
	if (Since < Over) { const float Left = 1.f - FMath::SmoothStep(0.f, Over, Since); for (int32 i = 0; i < Num; ++i) Now.V[i] += From.V[i] * Left; Now.Grasp = FKnifeGrasp::Between(Then.Grasp, Now.Grasp, 1.f - Left); }

	const FKnifeMoves::FHold& Hold = Moves.GetHold(Kind);
	FTransform Moving = Sway(Character, DeltaTime), Camera = Eyes;
#if !UE_BUILD_SHIPPING
	if (Posed.bOn)
	{
		int32 Which = 0;
		for (int32 i = 0; i < UE_ARRAY_COUNT(MoveNames); ++i) if (Posed.Move == FName(MoveNames[i])) Which = i;
		Now = Moves.At(Kind, (EKnifeMove)Which, Posed.Time);
		Moving = FTransform::Identity;
		const FVector About = Hold.At + FVector(Now.V[AtX], Now.V[AtY], Now.V[AtZ]);
		const FQuat Round = Posed.From.Quaternion();
		if (Posed.Near > 0.f) Camera = FTransform(Round, FVector(Posed.Near, 0., 0.) - Round.RotateVector(About)) * Eyes;
	}
#endif
	const float* V = Now.V;
	const FTransform ToCamera(FRotator(0.f, -90.f, 0.f));   // the arms' own axes: Y ahead
	const FKnifeGrasp& Grasp = Now.Grasp;
	const FVector Held = Moves.GetGrasp(Kind).At;

	// Right hand: turned about the middle of the handle
	const FQuat WantsTurn = FRotator(V[TurnP], V[TurnY], V[TurnR]).Quaternion() * FRotationMatrix::MakeFromXY(Hold.Fingers + FVector(V[FingX], V[FingY], V[FingZ]), Hold.Thumb + FVector(V[ThumX], V[ThumY], V[ThumZ])).ToQuat();
	const FVector Wants = Hold.At + FVector(V[AtX], V[AtY], V[AtZ]);
	if (Shown == EKnifeMove::Draw && bNew) Weight.bRests = LeftWeight.bRests = false;
	const double Swift = Shown == EKnifeMove::Draw ? KnifeRules::DrawPace : 1.;   // the arm follows as much faster
	Weight.Arm = (Playing && Playing->Arm > 0.f ? Playing->Arm : 9.) * Swift;
	Weight.Wrist = (Playing && Playing->Wrist > 0.f ? Playing->Wrist : 6.2) * Swift;
#if !UE_BUILD_SHIPPING
	if (Posed.bOn) Weight.bRests = LeftWeight.bRests = false;
#endif
	// The steel pulls at the hand: throwing it pushes the wrist back, the catch takes it along, and while it goes round the hand goes round a little with it. In the air it pulls at nothing
	FVector Pull = FVector::ZeroVector;
	if (DeltaTime > UE_SMALL_NUMBER && !bNew && Weight.bRests)
	{
		FQuat Went = Grasp.Turn * Steel.Turn.Inverse();
		Went.EnforceShortestArcWith(FQuat::Identity);
		const FVector Turns = (FMath::RadiansToDegrees(Went.ToRotationVector()) / DeltaTime).GetClampedToMaxSize(2400.);
		if (!Grasp.bFree)
		{
			Weight.Spin -= Weight.Turn.RotateVector(FMath::DegreesToRadians(Turns - SteelTurns)) * 0.2;
			Pull = Weight.Turn.RotateVector(Grasp.Turn.GetAxisY()) * FMath::Min(Turns.Size() / 1100., 1.) * 1.1;
		}
		SteelTurns = Turns;
	}
	Steel = Grasp;
	Weight.Follow(Wants + Pull, WantsTurn, DeltaTime);
	{
		const bool bLoose = Shown == EKnifeMove::Draw || Shown == EKnifeMove::Inspect;
		const FVector Off = Weight.At - Hold.At, Goes = Weight.Speed;
		const FVector Goal = bLoose ? FVector(Off.Z * 0.02 + Goes.Z * 0.0055, Off.Y * 0.018 + Goes.Y * 0.004, Goes.Y * 0.006 - Weight.Spin.X * 0.02).BoundToCube(0.65) : FVector::ZeroVector;
		Nod += (Goal - Nod) * (1. - FMath::Exp(-10. * DeltaTime));
	}
	const FQuat Turned = Moving.GetRotation() * Weight.Turn;
	const FVector Middle = Weight.At + Moving.GetLocation();
	const FTransform HandView(Turned, Middle - Turned.RotateVector(Held));

	TArray<FTransform> Pose = Rest;
	PoseArm(Pose, Skeleton, 0, HandView * ToCamera.Inverse(), Grasp.Curl, Grasp.Thumb, Hold.Slim);

	if (Hands[1].Hand != INDEX_NONE)
	{
		// The left hand waits open and easy, ready for balance. It moves on its own: a little later than the right one, and against it while running
		const FVector Palm(8., 0., -2.);
		LeftWeight.Arm = 7.5;
		LeftWeight.Wrist = 5.2;
		LeftWeight.Follow(Hold.LeftAt + FVector(V[LeftX], V[LeftY], V[LeftZ]), FRotationMatrix::MakeFromXY(Hold.LeftFingers + FVector(V[LFingX], V[LFingY], V[LFingZ]), Hold.LeftThumb + FVector(V[LThumX], V[LThumY], V[LThumZ])).ToQuat(), DeltaTime);
		FTransform Too = Moving;
#if !UE_BUILD_SHIPPING
		const bool bStill = Posed.bOn;
#else
		const bool bStill = false;
#endif
		if (!bStill)
		{
			const float Time = Character.GetWorld()->GetTimeSeconds(), Step = FMath::Sin(Phase);
			Too.AddToTranslation(FVector(-Step * (0.15f + 0.35f * Run) * Steps, 0., FMath::Sin(Time * 1.7f - 0.7f) * 0.16f - FMath::Sin(Time * 1.7f) * 0.14f + Step * 0.15f * Run * Steps));
			Too.SetRotation(FRotator(FMath::PerlinNoise1D(Time * 0.45f + 31.f) * 1.3f, FMath::PerlinNoise1D(Time * 0.37f + 47.f) * 1.1f, FMath::PerlinNoise1D(Time * 0.4f + 63.f) * 1.8f).Quaternion() * Too.GetRotation());
		}
		const FQuat Way = Too.GetRotation() * LeftWeight.Turn;
		static const float Closed[3] = { 62.f, 78.f, 44.f }, Aside[4] = { 3.f, 0.f, -2.f, -5.f };
		float Bent[4][4];
		for (int32 f = 0; f < 4; ++f)
		{
			// Never quite still either: each finger by itself, a degree or two
			const float Stir = bStill ? 0.f : FMath::PerlinNoise1D(Character.GetWorld()->GetTimeSeconds() * 0.6f + 11.f * f) * 0.03f;
			const float Shut = FMath::Clamp(Hold.LeftCurl[f] + V[LCurl1 + f] + Stir, -0.1f, 1.15f);
			for (int32 j = 0; j < 3; ++j) Bent[f][j] = Closed[j] * Shut;
			Bent[f][3] = Aside[f] * (Hold.LeftWide + V[LWide]);
		}
		const FVector Tip = Hold.LeftTip + FVector(V[LTipX], V[LTipY], V[LTipZ]);
		PoseArm(Pose, Skeleton, 1, FTransform(Way, Too.TransformPosition(LeftWeight.At) - Way.RotateVector(Palm)) * ToCamera.Inverse(), Bent, FVector(Tip.X, Tip.Y, -Tip.Z));
	}

	Arms.SetWorldTransform(ToCamera * Camera);
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		const int32 Parent = Skeleton.GetParentIndex(Bone);
		Arms.BoneSpaceTransforms[Bone] = Parent == INDEX_NONE ? Pose[Bone] : Pose[Bone].GetRelativeTransform(Pose[Parent]);
	}
	Arms.RefreshBoneTransforms();

	Parts.Place(FTransform(Grasp.Turn, Grasp.At, FVector(Hold.Size)) * HandView * Camera, Grasp.Joints);
	Parts.Show(true);
}
