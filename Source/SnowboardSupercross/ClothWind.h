#pragma once

// Bones of the skinned rider, and the wind in the jacket, trousers and hair. Plain C++ with no Unreal types, so that
// Tests/ClothWindTest.cpp, Art/rider_tool.cpp (pictures) and the game use the same code. Metres, seconds, kilograms.
//
// A "move" of a bone is the rigid motion from the bind pose to the pose now, in rider space (the axes of RiderPose.h).
// So the game does not need to know the axes that the importer gave to a bone: final = imported bind transform, then the move.

#include "RiderPose.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace ClothWind
{
using RiderPose::Body;
using RiderPose::Quat;
using RiderPose::Vec;

// ---------------------------------------------------------------- Bones

constexpr int HemChains = 8, HemBones = 3, HairChains = 7, HairBones = 5, HoodBones = 2, ScarfChains = 2, ScarfBones = 6;

/** 0 is the root. 1 to 15 have the same number as RiderPose::Part. */
enum Bone
{
	Root = 0,
	Waist = RiderPose::PartCount, Neck, ShoulderL, ShoulderR, ArmTopL, ArmTopR, ElbowL, ElbowR,
	HipL, HipR, ThighTopL, ThighTopR, KneeL, KneeR, AnkleL, AnkleR,
	PuffFirst, SleeveUpL = PuffFirst, SleeveUpR, SleeveLowL, SleeveLowR, ThighL, ThighR, CalfL, CalfR, Collar,
	HoodFirst,
	HemFirst = HoodFirst + HoodBones,
	HairFirst = HemFirst + HemChains * HemBones,
	ScarfFirst = HairFirst + HairChains * HairBones,
	BoneCount = ScarfFirst + ScarfChains * ScarfBones
};
constexpr int PuffCount = HoodFirst - PuffFirst;

/** Writes the name of a bone, for example "Hem_3_1". */
inline void BoneName(int Index, char (&Out)[32])
{
	static const char* const Fixed[HoodFirst] = {"Root", "Pelvis", "Torso", "Head", "UpperArmL", "UpperArmR", "LowerArmL", "LowerArmR",
		"HandL", "HandR", "UpperLegL", "UpperLegR", "LowerLegL", "LowerLegR", "BootL", "BootR",
		"Waist", "Neck", "ShoulderL", "ShoulderR", "ArmTopL", "ArmTopR", "ElbowL", "ElbowR", "HipL", "HipR", "ThighTopL", "ThighTopR",
		"KneeL", "KneeR", "AnkleL", "AnkleR", "SleeveUpL", "SleeveUpR", "SleeveLowL", "SleeveLowR", "ThighL", "ThighR", "CalfL", "CalfR", "Collar"};
	if (Index < HoodFirst) std::snprintf(Out, sizeof(Out), "%s", Fixed[Index]);
	else if (Index < HemFirst) std::snprintf(Out, sizeof(Out), "Hood_%d", Index - HoodFirst);
	else if (Index < HairFirst) std::snprintf(Out, sizeof(Out), "Hem_%d_%d", (Index - HemFirst) / HemBones, (Index - HemFirst) % HemBones);
	else if (Index < ScarfFirst) std::snprintf(Out, sizeof(Out), "Hair_%d_%d", (Index - HairFirst) / HairBones, (Index - HairFirst) % HairBones);
	else std::snprintf(Out, sizeof(Out), "Scarf_%d_%d", (Index - ScarfFirst) / ScarfBones, (Index - ScarfFirst) % ScarfBones);
}

/** Point P goes to Rot * P + Pos. */
struct Move
{
	Quat Rot;
	Vec Pos;
	Vec operator*(const Vec& P) const { return Rot * P + Pos; }
	Move operator*(const Move& B) const { return {Rot * B.Rot, Rot * B.Pos + Pos}; }
};
using Moves = std::array<Move, BoneCount>;

inline Quat Back(const Quat& Q) { return {-Q.X, -Q.Y, -Q.Z, Q.W}; }
inline Move Back(const Move& M) { const Quat R = Back(M.Rot); return {R, R * M.Pos * -1.0}; }

inline Quat Unit(const Quat& Q)
{
	const double Size = std::sqrt(Q.X * Q.X + Q.Y * Q.Y + Q.Z * Q.Z + Q.W * Q.W);
	return Size > 1e-9 ? Quat{Q.X / Size, Q.Y / Size, Q.Z / Size, Q.W / Size} : Quat();
}

/** The shortest rotation from one direction to another. */
inline Quat FromTo(const Vec& A, const Vec& B)
{
	const Vec U = A.Unit(), V = B.Unit();
	const double Same = U.Dot(V);
	if (Same < -0.9999)
	{
		const Vec Side = (std::abs(U.X) < 0.8 ? RiderPose::Cross(U, Vec{1, 0, 0}) : RiderPose::Cross(U, Vec{0, 1, 0})).Unit();
		return {Side.X, Side.Y, Side.Z, 0};
	}
	const Vec C = RiderPose::Cross(U, V);
	return Unit({C.X, C.Y, C.Z, 1 + Same});
}

/** Rotates around a point: the point From goes to To. */
inline Move Around(const Quat& R, const Vec& From, const Vec& To) { return {R, To - R * From}; }

inline Vec Mix(const Vec& A, const Vec& B, double T) { return A + (B - A) * T; }

inline const Body& BindBody()
{
	static const Body Bound = RiderPose::Solve(RiderPose::BindPose());
	return Bound;
}

/** Moves of the root, the 15 body parts and the soft joints. The other bones stay as they are. */
inline void BodyMoves(const Body& Now, Moves& Out)
{
	using namespace RiderPose;
	const Body& Bind = BindBody();
	Out[Root] = Move();
	for (int I = 1; I < PartCount; ++I)
	{
		const Quat R = Unit(Now[I].Rot * Back(Bind[I].Rot));
		Out[I] = Around(R, Bind[I].Pos, Now[I].Pos);
	}
	const auto Half = [&](int Joint, int A, int B, int At, double Part01)
	{
		Out[Joint] = Around(Between(Out[A].Rot, Out[B].Rot, Part01), Bind[At].Pos, Now[At].Pos);
	};
	Half(Waist, Pelvis, Torso, Torso, 0.5);
	Half(Neck, Torso, Head, Head, 0.5);
	for (int I = 0; I < 2; ++I)
	{
		// The top of a limb does not twist against the body, so that the cloth does not close like a candy paper.
		const auto Top = [&](int Joint, int From, int Limb)
		{
			const Vec Was = Bind[Limb].Rot * Vec{0, 0, -1}, Is = Now[Limb].Rot * Vec{0, 0, -1};
			Out[Joint] = Around(Unit(FromTo(Out[From].Rot * Was, Is) * Out[From].Rot), Bind[Limb].Pos, Now[Limb].Pos);
		};
		Top(ArmTopL + I, Torso, UpperArmL + I);
		Half(ShoulderL + I, Torso, ArmTopL + I, UpperArmL + I, 0.5);
		Half(ElbowL + I, UpperArmL + I, LowerArmL + I, LowerArmL + I, 0.5);
		Top(ThighTopL + I, Pelvis, UpperLegL + I);
		Half(HipL + I, Pelvis, ThighTopL + I, UpperLegL + I, 0.5);
		Half(KneeL + I, UpperLegL + I, LowerLegL + I, LowerLegL + I, 0.5);
		Half(AnkleL + I, LowerLegL + I, BootL + I, BootL + I, 0.5);
	}
}

// ---------------------------------------------------------------- Chains in the bind pose

struct Chain { int First, Count, Anchor; };
constexpr int ScarfChain = 1 + HemChains + HairChains, ChainCount = ScarfChain + ScarfChains;
constexpr int MaxNodes = ScarfBones + 1;

/** Chain 0 is the hood, then the hem, the hair and the scarf ends. */
inline Chain ChainAt(int C)
{
	if (C == 0) return {HoodFirst, HoodBones, RiderPose::Torso};
	if (C <= HemChains) return {HemFirst + (C - 1) * HemBones, HemBones, Waist};
	if (C < ScarfChain) return {HairFirst + (C - 1 - HemChains) * HairBones, HairBones, RiderPose::Head};
	return {ScarfFirst + (C - ScarfChain) * ScarfBones, ScarfBones, RiderPose::Torso};
}

// Cross-section of the jacket at the waist and at the hem: half width to the side and to the front.
constexpr double HemTopSide = 0.196, HemTopFront = 0.142, HemLowSide = 0.226, HemLowFront = 0.186;
constexpr double HemTopUp = 0.05, HemLong = 0.30; // From the waist joint up, and the length from there.
constexpr double HairLong = 0.48;
constexpr double ScarfLong[ScarfChains] = {0.62, 0.46};

/** Angle of a hem chain: 0 = front, positive to the left side of the rider. */
inline double HemAngle(double Chain01) { return 2 * 3.14159265358979 * Chain01 / HemChains; }

/** The body as capsules, rider space. The clothes and the hair do not go into them. */
struct Round { Vec A, B; double R = 0; bool bHem = false, bHair = false; };
constexpr size_t RoundCount = 12;

inline std::array<Round, RoundCount> BodyRounds(const Body& B)
{
	using namespace RiderPose;
	const auto Make = [&B](int Part, const Vec& A, const Vec& C, double R, bool bHem, bool bHair) { return Round{B[Part].Pos + B[Part].Rot * A, B[Part].Pos + B[Part].Rot * C, R, bHem, bHair}; };
	return {Make(Pelvis, {-0.01, -0.065, 0.0}, {-0.01, 0.065, 0.0}, 0.128, true, false),
		Make(Pelvis, {-0.030, -0.075, -0.055}, {-0.030, 0.075, -0.055}, 0.122, true, false), // Seat of the trousers.
		Make(Torso, {0.0, -0.075, 0.0}, {0.0, -0.085, 0.30}, 0.122, true, true),
		Make(Torso, {0.0, 0.075, 0.0}, {0.0, 0.085, 0.30}, 0.122, true, true),
		Make(Torso, {0.0, -0.150, 0.365}, {0.0, 0.150, 0.365}, 0.085, false, true),
		Make(Torso, {-0.112, -0.065, 0.385}, {-0.112, 0.065, 0.385}, 0.088, false, true), // Hood.
		Make(Head, {0.012, 0, 0.180}, {0.012, 0, 0.180}, 0.102, false, true),
		Make(Head, {0.0, 0, -0.02}, {0.004, 0, 0.09}, 0.062, false, true),
		Make(UpperLegL, {0, 0, 0}, {0, 0, -UpperLeg}, 0.110, true, false),
		Make(UpperLegR, {0, 0, 0}, {0, 0, -UpperLeg}, 0.110, true, false),
		Make(UpperArmL, {0, 0, -0.03}, {0, 0, -UpperArm}, 0.062, false, true),
		Make(UpperArmR, {0, 0, -0.03}, {0, 0, -UpperArm}, 0.062, false, true)};
}

inline void LeaveRound(const Round& One, double Skin, Vec& P)
{
	const Vec Line = One.B - One.A;
	const double Size = Line.Dot(Line);
	const Vec Off = P - (One.A + Line * (Size > 1e-9 ? std::clamp((P - One.A).Dot(Line) / Size, 0.0, 1.0) : 0.0));
	const double Far = Off.Size(), Need = One.R + Skin;
	if (Far < Need && Far > 1e-6) P = P + Off * ((Need - Far) / Far);
}

/** Place of a node in the bind pose, rider space. Node 0 is fixed to the body. */
inline Vec MakeBindNode(int C, int Node)
{
	const Body& B = BindBody();
	if (C == 0)
	{
		// The bag of the hood lies on the back.
		static const Vec At[HoodBones + 1] = {{-0.085, 0, 0.445}, {-0.150, 0, 0.380}, {-0.172, 0, 0.270}};
		return B[RiderPose::Torso].Pos + B[RiderPose::Torso].Rot * At[Node];
	}
	if (C <= HemChains)
	{
		const double A = HemAngle(C - 1), T = static_cast<double>(Node) / HemBones;
		const double Front = HemTopFront + (HemLowFront - HemTopFront) * T, Side = HemTopSide + (HemLowSide - HemTopSide) * T;
		const Quat Middle = RiderPose::Between(B[RiderPose::Pelvis].Rot, B[RiderPose::Torso].Rot, 0.5 - 0.5 * T);
		return B[RiderPose::Torso].Pos + Middle * Vec{Front * std::cos(A) - 0.01, -Side * std::sin(A), HemTopUp - HemLong * T};
	}
	if (C >= ScarfChain)
	{
		// The scarf has a knot on the left side of the neck. Its two ends go over the back.
		const int End = C - ScarfChain;
		const double T = static_cast<double>(Node) / ScarfBones;
		const Vec Knot{-0.080, End == 0 ? -0.095 : -0.075, 0.500};
		return B[RiderPose::Torso].Pos + B[RiderPose::Torso].Rot * (Knot + Vec{-0.86, End == 0 ? -0.24 : 0.06, -0.42} * (ScarfLong[End] * T));
	}
	// The hair starts below the hat, from ear to ear. It is bound in the wind: straight back, clear of the hood.
	// Then it is smooth at speed, and bends over the hood when the rider stands.
	const double Across = static_cast<double>(C - 1 - HemChains) / (HairChains - 1) * 2 - 1; // -1 left to 1 right.
	const double A = Across * 100 * RiderSim::Rad, T = static_cast<double>(Node) / HairBones;
	const double Wide = 1 - 0.25 * T;
	const Vec Start{-0.086 * std::cos(A) + 0.010, 0.080 * std::sin(A), 0.135 - 0.025 * std::cos(A)};
	return B[RiderPose::Head].Pos + B[RiderPose::Head].Rot * (Vec{Start.X, Start.Y * Wide, Start.Z} + Vec{-0.80 * T, 0, -0.60 * T} * HairLong);
}

inline const Vec& BindNode(int C, int Node)
{
	static const auto All = []
	{
		std::array<std::array<Vec, MaxNodes>, ChainCount> Made;
		for (int K = 0; K < ChainCount; ++K) for (int N = 0; N <= ChainAt(K).Count; ++N) Made[static_cast<size_t>(K)][static_cast<size_t>(N)] = MakeBindNode(K, N);
		return Made;
	}();
	return All[static_cast<size_t>(C)][static_cast<size_t>(Node)];
}

// ---------------------------------------------------------------- Ripples

/**
 * Small waves that run along the cloth. S = metres along the cloth (down), X = metres across, P = phase from Sim::Phase.
 * Height is -1 to 1, SlopeS and SlopeX are its change for each metre.
 * Scripts/make_rider_materials.py copies the lines between the two marks into the material, so keep them valid in HLSL.
 */
struct Wave { float Height, SlopeS, SlopeX; };
inline Wave Ripple(float S, float X, float P)
{
	using std::cos;
	using std::sin;
	// <ripple>
	float WaveA = 27.0f * S + 6.0f * X - P;
	float WaveB = 49.0f * S - 13.0f * X - 1.7f * P + 1.3f;
	float WaveC = 88.0f * S + 25.0f * X - 2.6f * P + 0.4f;
	float Height = 0.52f * sin(WaveA) + 0.32f * sin(WaveB) + 0.16f * sin(WaveC);
	float SlopeS = 14.04f * cos(WaveA) + 15.68f * cos(WaveB) + 14.08f * cos(WaveC);
	float SlopeX = 3.12f * cos(WaveA) - 4.16f * cos(WaveB) + 4.0f * cos(WaveC);
	// </ripple>
	return {Height, SlopeS, SlopeX};
}
constexpr double PhaseRound = 20 * 3.14159265358979; // All three waves repeat after this phase.
constexpr double RippleSize = 0.011;                 // Metres at full wind and full mask.
constexpr double InflateSize = 0.022;                // Metres at full wind: air fills the back of the jacket.

// ---------------------------------------------------------------- Motion

struct Input
{
	const Body* Pose = nullptr; // Rider space, from RiderPose::Solve.
	Quat Rot;                   // Rider space to world.
	Vec Middle{0, 0, 0.85};     // The point of rider space that moves with Vel. The rider spins around it.
	Vec Vel;                    // Metres per second, world.
};

struct Sim
{
	static constexpr double StepTime = 1.0 / 120.0;
	static constexpr double MaxTime = 0.1; // A longer frame does not add more steps.

	Moves Bones;         // Result: the move of each bone.
	double Phase = 0;    // For Ripple().
	double Strength = 0; // 0 to 1: multiplies RippleSize.
	double Inflate = 0;  // 0 to 1: multiplies InflateSize.

	/** Places all cloth in its bind shape on the body. Call it after a restart or a jump to another place. */
	void Reset(const Input& In)
	{
		Was = *In.Pose; WasRot = In.Rot; WasMiddle = In.Middle; WasVel = In.Vel;
		TimeLeft = 0;
		bReady = true;
		BodyMoves(*In.Pose, Bones);
		for (int C = 0; C < ChainCount; ++C)
		{
			const Chain K = ChainAt(C);
			for (int N = 0; N <= K.Count; ++N)
			{
				Node& One = Nodes[C][N];
				One.Pos = In.Rot * (Bones[K.Anchor] * BindNode(C, N) - In.Middle);
				One.Vel = Vec();
				One.Old = One.New = BindNode(C, N);
			}
		}
		for (Puff& One : Puffs) One = Puff();
		// Some steps in the wind of this speed, so that the first picture is correct.
		for (int I = 0; I < 60; ++I) Substep(*In.Pose, In.Rot, In.Middle, In.Vel);
		Place(1);
	}

	/** One frame. Any frame time is allowed. */
	void Step(const Input& In, double Dt)
	{
		const Vec Change = In.Vel - WasVel;
		if (!bReady || !(Dt >= 0) || Change.Size() > 60 || !std::isfinite(Change.Size()))
		{
			Reset(In);
			return;
		}
		// The body changes speed first and the cloth follows later. This also gives the shake of a landing.
		Vec Late = Change * -0.35;
		const double Hard = Late.Size();
		if (Hard > 3.5) Late = Late * (3.5 / Hard);
		for (auto& Line : Nodes) for (Node& One : Line) One.Vel = One.Vel + Late;
		for (Puff& One : Puffs) One.Vel = One.Vel + Late * 0.25;

		const double Frame = std::min(Dt, MaxTime), Whole = TimeLeft + Frame;
		const int Steps = static_cast<int>(Whole / StepTime + 1e-9);
		for (int I = 1; I <= Steps; ++I)
		{
			const double T = std::clamp((I * StepTime - TimeLeft) / std::max(Frame, 1e-9), 0.0, 1.0);
			Body Mid;
			for (int P = 0; P < RiderPose::PartCount; ++P)
			{
				Mid[P].Pos = Mix(Was[P].Pos, (*In.Pose)[P].Pos, T);
				Mid[P].Rot = RiderPose::Between(Was[P].Rot, (*In.Pose)[P].Rot, T);
			}
			Substep(Mid, RiderPose::Between(WasRot, In.Rot, T), Mix(WasMiddle, In.Middle, T), Mix(WasVel, In.Vel, T));
		}
		TimeLeft = Whole - Steps * StepTime;
		Was = *In.Pose; WasRot = In.Rot; WasMiddle = In.Middle; WasVel = In.Vel;
		BodyMoves(*In.Pose, Bones);
		Place(std::clamp(TimeLeft / StepTime, 0.0, 1.0));
	}

	/** Distance that a node is inside the body, for the tests. 0 = outside. */
	double DeepestInside() const
	{
		double Worst = 0;
		for (int C = 0; C < ChainCount; ++C)
		{
			for (int N = 1; N <= ChainAt(C).Count; ++N)
			{
				Vec P = Nodes[C][N].Pos;
				PushOut(C, P);
				Worst = std::max(Worst, (P - Nodes[C][N].Pos).Size());
			}
		}
		return Worst;
	}
	const Vec& NodeWorld(int C, int N) const { return Nodes[C][N].Pos; } // From the middle of the body, world axes.

private:
	struct Node { Vec Pos, Vel, Old, New; }; // Pos and Vel: world axes, from the middle. Old, New: bind space, of the last two steps.
	struct Puff { Vec Off, Vel; };

	std::array<std::array<Node, MaxNodes>, ChainCount> Nodes;
	std::array<Puff, PuffCount> Puffs;
	std::array<Round, RoundCount> Rounds;
	Body Was;
	Quat WasRot;
	Vec WasMiddle, WasVel;
	double TimeLeft = 0, Clock = 0, Shake = 0;
	bool bReady = false;

	/** Simple body: capsules in world axes. */
	void MakeRounds(const Body& B, const Quat& Rot, const Vec& Middle)
	{
		Rounds = BodyRounds(B);
		for (Round& One : Rounds)
		{
			One.A = Rot * (One.A - Middle);
			One.B = Rot * (One.B - Middle);
		}
	}

	void PushOut(int C, Vec& P) const
	{
		const bool bHem = C >= 1 && C <= HemChains, bHair = C > HemChains; // The scarf touches the same things as the hair.
		const double Skin = bHair ? 0.014 : 0.010;
		if (!bHem && !bHair) return; // The hood has its own shape.
		for (const Round& One : Rounds) if (bHem ? One.bHem : One.bHair) LeaveRound(One, Skin, P);
	}

	/** Speed change by the air in one step. It can never go past the speed of the air, so it is stable at any wind. */
	static Vec Push(const Vec& Air, const Vec& Vel, double Drag, double Most)
	{
		const Vec Rel = Air - Vel;
		const double Speed = Rel.Size();
		if (Speed < 1e-6) return Vec();
		const double Gain = std::min(Speed * (1 - std::exp(-Drag * Speed * StepTime)), Most * StepTime);
		return Rel * (Gain / Speed);
	}

	void Substep(const Body& B, const Quat& Rot, const Vec& Middle, const Vec& Vel)
	{
		Moves Now;
		BodyMoves(B, Now);
		MakeRounds(B, Rot, Middle);
		Clock += StepTime;
		if (Clock > 1000) Clock -= 1000;
		// Gusts: slow changes of the wind strength and direction.
		const double Speed = Vel.Size(), Gust = 1 + 0.10 * std::sin(Clock * 1.7) + 0.08 * std::sin(Clock * 4.3 + 1) + 0.05 * std::sin(Clock * 9.1 + 2);
		const Vec Breeze{0.5 * std::sin(Clock * 0.7), 0.7 + 0.5 * std::sin(Clock * 1.1), 0.0};
		const Vec Air = Vel * -Gust + Breeze;
		const double Wind = Air.Size();
		const Vec Along = Wind > 1e-6 ? Air * (1 / Wind) : Vec{1, 0, 0};
		// Two directions across the wind, for the flutter.
		const Vec SideA = RiderPose::Cross(Vec{0, 0, 1}, Along).Size() > 0.1 ? RiderPose::Cross(Vec{0, 0, 1}, Along).Unit() : Vec{0, 1, 0};
		const Vec SideB = RiderPose::Cross(Along, SideA);
		const double Fast = std::clamp(Wind / 45, 0.0, 1.3);

		// Faster wind = faster waves. The phase adds up, so a change of speed does not make a jump.
		Shake += 2 * 3.14159265358979 * (1.6 + 5.5 * std::min(Fast, 1.0)) * StepTime;
		if (Shake > PhaseRound) Shake -= PhaseRound;
		Phase += 2 * 3.14159265358979 * (0.9 + 6.0 * std::min(Fast, 1.0)) * StepTime;
		if (Phase > PhaseRound) Phase -= PhaseRound;
		const double Soft = 1 - std::exp(-6 * StepTime);
		Strength += (std::clamp((Wind - 2) / 38, 0.0, 1.0) - Strength) * Soft;
		Inflate += (std::clamp((Wind - 5) / 40, 0.0, 1.0) * Gust - Inflate) * Soft;

		for (int C = 0; C < ChainCount; ++C)
		{
			const Chain K = ChainAt(C);
			const bool bScarf = C >= ScarfChain, bHair = C > HemChains && !bScarf, bHood = C == 0;
			// Drag for each metre of air, highest acceleration by air, flutter, damping.
			const double Drag = bScarf ? 0.10 : bHair ? 0.115 : bHood ? 0.020 : 0.058, Most = bScarf ? 85 : bHair ? 95 : bHood ? 30 : 62;
			const double Wild = (bScarf ? 62 : bHair ? 46 : bHood ? 7 : 34) * std::min(Fast, 1.1) * (Speed > 0.5 ? 1 : 0.3), Slow = std::exp(-(bHair || bScarf ? 3.0 : 5.0) * StepTime);
			const Move World{Rot, Rot * Middle * -1.0};
			const Move Hold = World * Now[K.Anchor];

			std::array<Vec, MaxNodes> Before;
			std::array<double, MaxNodes> Long{};
			for (int N = 0; N <= K.Count; ++N)
			{
				Node& One = Nodes[C][N];
				Before[N] = One.Pos;
				if (N == 0) { One.Pos = Hold * BindNode(C, 0); continue; }
				Long[N] = (BindNode(C, N) - BindNode(C, N - 1)).Size();
				const double Free = static_cast<double>(N) / K.Count, Turn = Shake + 1.9 * C - 1.15 * N;
				One.Vel = One.Vel * Slow + Vec{0, 0, -9.8 * StepTime} + Push(Air, One.Vel, Drag, Most);
				One.Vel = One.Vel + (SideB * std::sin(Turn) + SideA * std::sin(1.7 * Turn + C)) * (Wild * Free * StepTime);
				One.Pos = One.Pos + One.Vel * StepTime;
			}

			for (int Try = 0; Try < 3; ++Try)
			{
				// Each piece wants the direction that it has in the bind pose, after the turn of the piece above it.
				Quat Turned = Hold.Rot;
				for (int N = 1; N <= K.Count; ++N)
				{
					const Vec Rest = Turned * (BindNode(C, N) - BindNode(C, N - 1));
					const double Stiff = bScarf ? (N == 1 ? 0.03 : 0.004) : bHair ? (N == 1 ? 0.045 : 0.012) : bHood ? 0.25 : N == 1 ? 0.100 : 0.024; // The hem is soft: it hangs, lies on the thighs and goes up in the wind.
					Vec& P = Nodes[C][N].Pos;
					const Vec& Top = Nodes[C][N - 1].Pos;
					P = P + (Top + Rest - P) * Stiff;
					Turned = Unit(FromTo(Rest, P - Top) * Turned);
				}
				for (int N = 1; N <= K.Count; ++N)
				{
					// The upper node also moves a little, so that a whip goes up the chain.
					Vec& P = Nodes[C][N].Pos;
					Vec& Top = Nodes[C][N - 1].Pos;
					const Vec Line = P - Top;
					const double Far = std::max(Line.Size(), 1e-6), Share = N == 1 ? 0.0 : 0.3;
					const Vec Fix = Line * ((Far - Long[N]) / Far);
					Top = Top + Fix * Share;
					P = P - Fix * (1 - Share);
					PushOut(C, P);
				}
			}
			for (int N = 0; N <= K.Count; ++N) Nodes[C][N].Vel = (Nodes[C][N].Pos - Before[N]) * (1 / StepTime);
		}
		TieHem();

		for (int C = 0; C < ChainCount; ++C)
		{
			const Chain K = ChainAt(C);
			const Move World{Rot, Rot * Middle * -1.0};
			const Move ToBind = Back(World * Now[K.Anchor]);
			for (int N = 0; N <= K.Count; ++N)
			{
				Node& One = Nodes[C][N];
				if (N > 0)
				{
					// The last word: exact length, so that the cloth cannot stretch.
					const Vec Line = One.Pos - Nodes[C][N - 1].Pos;
					const double Long = (BindNode(C, N) - BindNode(C, N - 1)).Size();
					One.Pos = Nodes[C][N - 1].Pos + Line * (Long / std::max(Line.Size(), 1e-6));
				}
				const double Rate = One.Vel.Size();
				if (Rate > 22) One.Vel = One.Vel * (22 / Rate);
				One.Old = One.New;
				One.New = ToBind * One.Pos;
			}
		}

		// Loose tubes: sleeves and trouser legs move to the side of the limb that is out of the wind.
		static const int Limb[PuffCount] = {RiderPose::UpperArmL, RiderPose::UpperArmR, RiderPose::LowerArmL, RiderPose::LowerArmR,
			RiderPose::UpperLegL, RiderPose::UpperLegR, RiderPose::LowerLegL, RiderPose::LowerLegR, RiderPose::Torso};
		static const double Room[PuffCount] = {0.022, 0.022, 0.018, 0.018, 0.026, 0.026, 0.030, 0.030, 0.010};
		for (int I = 0; I < PuffCount; ++I)
		{
			Puff& One = Puffs[static_cast<size_t>(I)];
			const Vec Axis = Rot * (B[Limb[I]].Rot * Vec{0, 0, 1});
			const double Turn = Shake * 1.4 + 2.3 * I, Full = std::min(1.0, Wind * Wind / 500);
			Vec Want = Along * (0.85 * Full * Room[I]) + Vec{0, 0, -0.3 * Room[I] * (1 - Full)}
				+ (SideA * std::sin(Turn) + SideB * std::sin(1.37 * Turn + I)) * (0.38 * Room[I] * std::min(Fast * 1.3, 1.0));
			Want = Want - Axis * Want.Dot(Axis);
			One.Vel = One.Vel + ((Want - One.Off) * 1700.0 - One.Vel * 42.0) * StepTime;
			One.Off = One.Off + One.Vel * StepTime;
			const double Far = One.Off.Size(), Most = 1.3 * Room[I];
			if (Far > Most) One.Off = One.Off * (Most / Far);
		}
	}

	/** Neighbour chains of the hem are one piece of cloth: they cannot go far from each other or cross. */
	void TieHem()
	{
		for (int Try = 0; Try < 2; ++Try)
		{
			for (int N = 1; N <= HemBones; ++N)
			{
				for (int I = 0; I < HemChains; ++I)
				{
					const int A = 1 + I, B = 1 + (I + 1) % HemChains;
					const double Rest = (BindNode(A, N) - BindNode(B, N)).Size();
					Vec& P = Nodes[A][N].Pos;
					Vec& Q = Nodes[B][N].Pos;
					const Vec Line = Q - P;
					const double Far = std::max(Line.Size(), 1e-6), Good = std::clamp(Far, 0.72 * Rest, 1.12 * Rest);
					const Vec Fix = Line * (0.5 * (Far - Good) / Far);
					P = P + Fix;
					Q = Q - Fix;
				}
			}
			for (int C = 1; C <= HemChains; ++C) for (int N = 1; N <= HemBones; ++N) PushOut(C, Nodes[C][N].Pos);
		}
	}

	/** Bone moves from the nodes. T goes from the step before (0) to the last step (1). */
	void Place(double T)
	{
		for (int C = 0; C < ChainCount; ++C)
		{
			const Chain K = ChainAt(C);
			Quat Turned;
			Vec Top = Mix(Nodes[C][0].Old, Nodes[C][0].New, T);
			for (int N = 0; N < K.Count; ++N)
			{
				const Vec Low = Mix(Nodes[C][N + 1].Old, Nodes[C][N + 1].New, T);
				const Vec Rest = BindNode(C, N + 1) - BindNode(C, N);
				Turned = Unit(FromTo(Turned * Rest, Low - Top) * Turned);
				Bones[K.First + N] = Bones[K.Anchor] * Around(Turned, BindNode(C, N), Top);
				Top = Low;
			}
		}
		static const int Limb[PuffCount] = {RiderPose::UpperArmL, RiderPose::UpperArmR, RiderPose::LowerArmL, RiderPose::LowerArmR,
			RiderPose::UpperLegL, RiderPose::UpperLegR, RiderPose::LowerLegL, RiderPose::LowerLegR, RiderPose::Torso};
		const Quat ToRider = Back(WasRot);
		for (int I = 0; I < PuffCount; ++I)
		{
			Bones[PuffFirst + I] = Bones[Limb[I]];
			Bones[PuffFirst + I].Pos = Bones[PuffFirst + I].Pos + ToRider * Puffs[static_cast<size_t>(I)].Off;
		}
	}
};
}
