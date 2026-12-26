// Tests the wind in the clothes, the hair and the scarf without Unreal.
#include "../Source/SnowboardSupercross/ClothWind.h"

#include <chrono>
#include <cstdio>
#include <functional>
#include <string>

using namespace ClothWind;
using RiderPose::State;

static int Failed = 0;
static void Expect(bool bGood, const std::string& Text)
{
	std::printf("%s  %s\n", bGood ? "ok  " : "FAIL", Text.c_str());
	if (!bGood) ++Failed;
}
static std::string Cm(double Metres) { char T[32]; std::snprintf(T, sizeof(T), "%.1f cm", Metres * 100); return T; }

struct Seen { double Deep = 0, Stretch = 0; bool bFinite = true; };
static void Look(const Sim& S, Seen& Out)
{
	Out.Deep = std::max(Out.Deep, S.DeepestInside());
	for (int C = 0; C < ChainCount; ++C)
	{
		for (int N = 1; N <= ChainAt(C).Count; ++N)
		{
			const double Rest = (BindNode(C, N) - BindNode(C, N - 1)).Size(), Now = (S.NodeWorld(C, N) - S.NodeWorld(C, N - 1)).Size();
			Out.Stretch = std::max(Out.Stretch, std::abs(Now / Rest - 1));
		}
	}
	for (const Move& M : S.Bones)
	{
		const double Sum = M.Pos.X + M.Pos.Y + M.Pos.Z + M.Rot.X + M.Rot.Y + M.Rot.Z + M.Rot.W;
		if (!std::isfinite(Sum) || M.Pos.Size() > 6) Out.bFinite = false;
	}
}

/** Mean place of the last nodes of a group of chains. */
static Vec Tips(const Sim& S, int First, int Last)
{
	Vec Sum;
	for (int C = First; C <= Last; ++C) Sum = Sum + S.NodeWorld(C, ChainAt(C).Count) - S.NodeWorld(C, 0);
	return Sum * (1.0 / (Last - First + 1));
}

static Seen Run(Sim& S, const State& How, const Vec& Vel, double Seconds, double Dt, double SpinRate = 0, double FlipRate = 0)
{
	const Body B = RiderPose::Solve(RiderPose::Target(How));
	Input In;
	In.Pose = &B;
	In.Vel = Vel;
	S.Reset(In);
	Seen Out;
	for (double T = 0; T < Seconds; T += Dt)
	{
		In.Rot = RiderPose::Bend(FlipRate * T) * RiderPose::Turn(SpinRate * T);
		S.Step(In, Dt);
		if (T > 0.3) Look(S, Out);
	}
	return Out;
}

int main()
{
	Sim S;
	const int HairA = 1 + HemChains, HairB = ScarfChain - 1, ScarfA = ScarfChain, ScarfB = ChainCount - 1;

	// The bind pose gives no motion.
	{
		Moves M;
		BodyMoves(BindBody(), M);
		double Worst = 0;
		for (int I = 0; I < PuffFirst; ++I) Worst = std::max(Worst, (M[I] * Vec{0.3, 0.2, 1.0} - Vec{0.3, 0.2, 1.0}).Size());
		Expect(Worst < 1e-6, "bones do not move in the bind pose");
		State Deep; Deep.bCrouch = true;
		const Body B = RiderPose::Solve(RiderPose::Target(Deep));
		BodyMoves(B, M);
		double Gap = 0;
		for (int I = 1; I < RiderPose::PartCount; ++I) Gap = std::max(Gap, (M[I] * BindBody()[I].Pos - B[I].Pos).Size());
		Expect(Gap < 1e-6, "bones are at the joints in a crouch");
	}

	// Standing still.
	Run(S, State(), Vec(), 4, 1 / 90.0);
	const Vec HairRest = Tips(S, HairA, HairB), ScarfRest = Tips(S, ScarfA, ScarfB), HemRest = Tips(S, 1, HemChains);
	Expect(HairRest.Z < -0.17, "hair hangs at rest, over the hood: " + Cm(HairRest.Z));
	Expect(ScarfRest.Z < -0.30, "scarf hangs at rest: " + Cm(ScarfRest.Z));
	Expect(HemRest.Z < -0.25, "hem hangs at rest: " + Cm(HemRest.Z));

	// Riding toward +X: everything goes to -X. More speed = more stream.
	double Before = 0;
	for (const double Kmh : {40.0, 80.0, 150.0, 290.0})
	{
		const Seen Out = Run(S, State(), Vec{Kmh / 3.6, 0, 0}, 3, 1 / 90.0);
		const Vec Hair = Tips(S, HairA, HairB), Scarf = Tips(S, ScarfA, ScarfB), Hem = Tips(S, 1, HemChains) - HemRest;
		std::printf("      %3.0f km/h: hair %s back, scarf %s back, hem %s back, inside %s\n", Kmh, Cm(-Hair.X).c_str(), Cm(-Scarf.X).c_str(), Cm(-Hem.X).c_str(), Cm(Out.Deep).c_str());
		Expect(Hem.X < -0.005 && Hem.X < -Before, "hem goes back at " + std::to_string(static_cast<int>(Kmh)) + " km/h");
		Before = -Hem.X * 0.85;
		if (Kmh >= 80) Expect(Hair.X < -0.25 && Scarf.X < -0.38, "hair and scarf stream back");
		Expect(Out.bFinite && Out.Stretch < 0.02, "no stretch: " + std::to_string(Out.Stretch));
		Expect(Out.Deep < 0.03, "not in the body: " + Cm(Out.Deep));
	}

	// Free fall lifts the jacket.
	{
		State Air; Air.bAir = true;
		Run(S, Air, Vec{0, 0, -22}, 1.5, 1 / 90.0);
		const Vec Hem = Tips(S, 1, HemChains), Hair = Tips(S, HairA, HairB);
		Expect(Hem.Z > HemRest.Z + 0.03, "a fall lifts the hem by " + Cm(Hem.Z - HemRest.Z));
		Expect(Hair.Z > 0, "a fall lifts the hair");
	}

	// All poses, speeds, spins and frame rates.
	{
		Seen All;
		std::string Where;
		for (int Index = 0; Index < RiderSim::GrabCount + 5; ++Index)
		{
			State Now;
			std::string Name = "ride";
			if (Index < RiderSim::GrabCount) { Now.bAir = true; Now.Style = static_cast<RiderSim::Grab>(Index); Now.Tweak = 1; Name = RiderSim::Info(Now.Style).Name; }
			else if (Index == RiderSim::GrabCount) Now.bTuck = true;
			else if (Index == RiderSim::GrabCount + 1) Now.bCrouch = true;
			else if (Index == RiderSim::GrabCount + 2) Now.Impact = 1;
			else if (Index == RiderSim::GrabCount + 3) { Now.bAir = true; Now.FlipRate = 1; }
			for (const double Kmh : {0.0, 80.0, 290.0})
			{
				for (const double Spin : {0.0, 540.0, -900.0})
				{
					const Seen Out = Run(S, Now, Vec{Kmh / 3.6, 0, -5}, 1.2, 1 / 60.0, Spin, Now.FlipRate * 500);
					All.bFinite = All.bFinite && Out.bFinite;
					All.Stretch = std::max(All.Stretch, Out.Stretch);
					if (Out.Deep > All.Deep) { All.Deep = Out.Deep; Where = Name + " " + std::to_string(static_cast<int>(Kmh)) + " km/h spin " + std::to_string(static_cast<int>(Spin)); }
				}
			}
		}
		Expect(All.bFinite, "all poses are finite");
		Expect(All.Stretch < 0.02, "all poses: no stretch");
		Expect(All.Deep < 0.075, "all poses: deepest place in the body " + Cm(All.Deep) + " (" + Where + ")");
	}

	// Bad frames: very slow, very fast, a jump to another place, not a number.
	{
		Seen Out;
		const Body B = RiderPose::Solve(RiderPose::Target(State()));
		Input In; In.Pose = &B; In.Vel = {80, 0, -10};
		S.Reset(In);
		for (int I = 0; I < 200; ++I)
		{
			In.Rot = RiderPose::Turn(I * 77.0);
			In.Vel = I % 40 < 20 ? Vec{80, 0, -20} : Vec{8, 0, 12};
			S.Step(In, I % 3 == 0 ? 0.5 : I % 3 == 1 ? 0.0 : 0.0004);
			Look(S, Out);
		}
		S.Step(In, std::nan(""));
		Look(S, Out);
		Expect(Out.bFinite && Out.Stretch < 0.02, "bad frame times and jumps are safe");
	}

	// The picture must not shake when the frame time is not a multiple of the step.
	{
		const Body B = RiderPose::Solve(RiderPose::Target(State()));
		Input In; In.Pose = &B;
		S.Reset(In);
		double Worst = 0, Last = 0;
		for (int I = 0; I < 400; ++I)
		{
			S.Step(In, 1 / 93.0);
			const double Z = (S.Bones[HairFirst + 3 * HairBones + HairBones - 1] * BindNode(HairA + 3, HairBones)).Z;
			if (I > 200) Worst = std::max(Worst, std::abs(Z - Last));
			Last = Z;
		}
		Expect(Worst < 0.004, "hair is quiet at rest: " + Cm(Worst) + " for each frame");
	}

	// Phase of the ripples: no jump when the speed changes.
	{
		const Body B = RiderPose::Solve(RiderPose::Target(State()));
		Input In; In.Pose = &B; In.Vel = {5, 0, 0};
		S.Reset(In);
		double Last = S.Phase, Worst = 0;
		for (int I = 0; I < 900; ++I)
		{
			In.Vel.X = std::min(80.0, 5 + I * 0.3);
			S.Step(In, 1 / 90.0);
			double Jump = S.Phase - Last;
			if (Jump < 0) Jump += PhaseRound;
			Worst = std::max(Worst, Jump);
			Last = S.Phase;
		}
		Expect(Worst < 1.05, "ripple phase step stays below 1.05: " + std::to_string(Worst));
		const Wave A = Ripple(0.31f, 0.12f, 0.0f), C = Ripple(0.31f, 0.12f, static_cast<float>(PhaseRound));
		Expect(std::abs(A.Height - C.Height) < 1e-3f, "ripple repeats at the end of the phase");
		const float H = 1e-3f;
		Expect(std::abs((Ripple(0.31f + H, 0.12f, 2).Height - Ripple(0.31f - H, 0.12f, 2).Height) / (2 * H) - Ripple(0.31f, 0.12f, 2).SlopeS) < 0.1f
			&& std::abs((Ripple(0.31f, 0.12f + H, 2).Height - Ripple(0.31f, 0.12f - H, 2).Height) / (2 * H) - Ripple(0.31f, 0.12f, 2).SlopeX) < 0.1f, "ripple slopes are correct");
	}

	// Cost.
	{
		const Body B = RiderPose::Solve(RiderPose::Target(State()));
		Input In; In.Pose = &B; In.Vel = {40, 0, 0};
		S.Reset(In);
		const auto Start = std::chrono::steady_clock::now();
		for (int I = 0; I < 2000; ++I) S.Step(In, 1 / 120.0);
		const double Us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - Start).count() / 2000;
		Expect(Us < 400, "cost of one step: " + std::to_string(static_cast<int>(Us)) + " microseconds");
	}
	std::printf(Failed ? "%d cloth tests FAILED\n" : "All cloth tests passed\n", Failed);
	return Failed != 0;
}
