// Prints the position and rotation of each rider part for the poses in RiderPose.h, and checks the joints.
// Art/render_sheets.py compiles this file. By hand: c++ -std=c++20 Art/pose_dump.cpp -o dump && ./dump
#include "../Source/SnowboardSupercross/RiderPose.h"

#include <cstdio>
#include <utility>
#include <vector>

using namespace RiderPose;

static int Faults = 0;

static void Check(const char* Name, const Body& B)
{
	const auto End = [&B](int Index, double Length) { return B[Index].Pos + B[Index].Rot * Vec{0, 0, -Length}; };
	const auto Near = [Name](const char* What, const Vec& P, const Vec& Q)
	{
		if ((P - Q).Size() > 0.002) { ++Faults; std::fprintf(stderr, "FAULT %s: %s is open by %.3f m\n", Name, What, (P - Q).Size()); }
	};
	for (int I = 0; I < 2; ++I)
	{
		Near("knee", End(UpperLegL + I, UpperLeg), B[LowerLegL + I].Pos);
		Near("ankle", End(LowerLegL + I, LowerLeg), B[BootL + I].Pos);
		Near("elbow", End(UpperArmL + I, UpperArm), B[LowerArmL + I].Pos);
		Near("wrist", End(LowerArmL + I, LowerArm), B[HandL + I].Pos);
	}
}

/** Inner angle of a knee or an elbow. 180 = straight. */
static double Angle(const Body& B, int Upper, int Lower)
{
	const Vec A = B[Upper].Rot * Vec{0, 0, 1}, C = B[Lower].Rot * Vec{0, 0, -1};
	return std::acos(std::clamp(A.Dot(C), -1.0, 1.0)) / Rad;
}

static void Expect(const char* Name, bool bGood)
{
	if (!bGood) { ++Faults; std::fprintf(stderr, "FAULT grab choice: %s\n", Name); }
}

/** Presses A for Gap seconds, then A and B. Returns the grab. */
static int Choose(bool L1, bool R1, bool L2, bool Extra, double Forward, bool ThenBoth = false, double Gap = 0)
{
	GrabChooser G;
	G.Step(L1, R1, L2, Extra, Forward, 0.01);
	for (double T = 0; T < Gap; T += 0.01) G.Step(L1, R1, L2, Extra, 0, 0.01);
	if (ThenBoth) G.Step(true, true, L2, Extra, 0, 0.01);
	return G.Style;
}

int main()
{
	std::vector<std::pair<const char*, State>> List;
	const auto Add = [&List](const char* Name, auto Change) { State S; Change(S); List.push_back({Name, S}); };
	Add("ride", [](State&) {});
	Add("carve right", [](State& S) { S.Steer = 1; });
	Add("carve left", [](State& S) { S.Steer = -1; });
	Add("tuck", [](State& S) { S.bTuck = true; });
	Add("crouch", [](State& S) { S.bCrouch = true; });
	Add("charge right", [](State& S) { S.bCrouch = true; S.WindYaw = 1; });
	Add("charge left", [](State& S) { S.bCrouch = true; S.WindYaw = -1; });
	Add("charge flip", [](State& S) { S.bCrouch = true; S.WindFlip = 1; });
	Add("air", [](State& S) { S.bAir = true; });
	Add("spin right", [](State& S) { S.bAir = true; S.YawRate = 1; });
	Add("spin left", [](State& S) { S.bAir = true; S.YawRate = -1; });
	Add("flip", [](State& S) { S.bAir = true; S.FlipRate = 1; });
	Add("before landing", [](State& S) { S.bAir = true; S.Near = 1; });
	Add("landing", [](State& S) { S.Impact = 1; });
	Add("rail", [](State& S) { S.bRail = true; });
	Add("switch", [](State& S) { S.bSwitch = true; });
	Add("crash", [](State& S) { S.bCrash = true; S.Time = 0.1; });
	const size_t FirstGrab = List.size();
	for (int Style = GrabMute; Style < GrabCount; ++Style)
	{
		Add(GrabName(Style), [Style](State& S) { S.bAir = true; S.Style = Style; S.Tweak = 1; });
	}

	// All blends between two poses must keep the joints closed.
	for (const auto& A : List)
	{
		for (const auto& B : List)
		{
			for (double T = 0; T <= 1; T += 0.125) Check(A.first, Solve(Mix(Target(A.second), Target(B.second), T)));
		}
	}

	for (const auto& One : List)
	{
		const Body B = Solve(Target(One.second));
		std::fprintf(stderr, "%-15s knees %3.0f %3.0f  elbows %3.0f %3.0f\n", One.first, Angle(B, UpperLegL, LowerLegL), Angle(B, UpperLegR, LowerLegR),
			Angle(B, UpperArmL, LowerArmL), Angle(B, UpperArmR, LowerArmR));
	}

	// Distance from the middle of the glove to the point on the board edge, without and with tweak, normal and switch.
	for (size_t I = FirstGrab; I < List.size(); ++I)
	{
		double Worst = 0;
		for (int Case = 0; Case < 4; ++Case)
		{
			State S = List[I].second;
			S.Tweak = Case % 2;
			S.bSwitch = Case >= 2;
			for (const double Spin : {-1.0, 0.0, 1.0})
			{
				S.YawRate = Spin;
				const Pose P = Target(S);
				const Body B = Solve(P);
				const int Hand = P.HoldFront > 0 ? 0 : 1;
				Worst = std::max(Worst, (B[HandL + Hand].Pos + B[HandL + Hand].Rot * Vec{0, 0, -Grip} - HoldPoint(P, Hand)).Size());
			}
		}
		std::fprintf(stderr, "grab %-10s largest gap %.1f cm\n", List[I].first, Worst * 100);
		if (Worst > 0.04) ++Faults;
	}

	Expect("L1", Choose(true, false, false, false, 0) == GrabMute);
	Expect("R1", Choose(false, true, false, false, 0) == GrabIndy);
	Expect("L1 forward", Choose(true, false, false, false, 1) == GrabNose);
	Expect("R1 back", Choose(false, true, false, false, -1) == GrabTail);
	Expect("L1 back", Choose(true, false, false, false, -1) == GrabMelon);
	Expect("R1 forward", Choose(false, true, false, false, 1) == GrabStalefish);
	Expect("L2", Choose(false, false, true, false, 0) == GrabMethod);
	Expect("L1 and R1", Choose(true, true, false, false, 1) == GrabMethod);
	Expect("R1 soon after L1", Choose(true, false, false, false, 0, true, 0.1) == GrabMethod);
	Expect("R1 late after L1", Choose(true, false, false, false, 0, true, 0.3) == GrabMute);
	Expect("Classic R2", Choose(false, false, false, true, 1) == GrabIndy);
	GrabChooser Released;
	Released.Step(true, false, false, false, 0, 0.01);
	Released.Step(false, false, false, false, 0, 0.01);
	Expect("release", Released.Style == GrabNone);

	std::printf("[\n");
	for (size_t I = 0; I < List.size(); ++I)
	{
		const Body B = Solve(Target(List[I].second));
		std::printf(" {\"name\": \"%s\", \"parts\": [\n", List[I].first);
		for (int P = 0; P < PartCount; ++P)
		{
			std::printf("  [\"%s\", %.5f, %.5f, %.5f, %.6f, %.6f, %.6f, %.6f]%s\n", PartModel(P), B[P].Pos.X, B[P].Pos.Y, B[P].Pos.Z,
				B[P].Rot.X, B[P].Rot.Y, B[P].Rot.Z, B[P].Rot.W, P + 1 < PartCount ? "," : "");
		}
		std::printf(" ]}%s\n", I + 1 < List.size() ? "," : "");
	}
	std::printf("]\n");
	return Faults == 0 ? 0 : 1;
}
