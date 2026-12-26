// Tests the body motion between the poses without Unreal.
#include "../Source/SnowboardSupercross/RiderPose.h"

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace RiderPose;

static int Failed = 0;
static void Expect(bool bGood, const std::string& Text)
{
	std::printf("%s  %s\n", bGood ? "ok  " : "FAIL", Text.c_str());
	if (!bGood) ++Failed;
}
static std::string Num(double V) { char T[32]; std::snprintf(T, sizeof(T), "%.3f", V); return T; }

/** One run: carve, charge, jump, 540 Indy, landing, then slow with a push. */
static State Story(double T)
{
	State S;
	S.Time = T;
	S.Speed = 25; S.Fast = 0.5;
	if (T < 1.2) S.Steer = std::sin(T * 5.2);
	else if (T < 2.0) { S.bCrouch = true; S.Charge = std::min(1.0, (T - 1.2) / 0.6); S.WindYaw = S.Charge; }
	else if (T < 3.4)
	{
		S.bAir = true; S.AirTime = T - 2.0; S.YawRate = T < 3.1 ? 1 : 0.2;
		if (T > 2.25 && T < 3.05) S.Style = Grab::Indy;
		S.Tweak = std::clamp((T - 2.6) / 0.4, 0.0, 1.0);
		S.Near = std::clamp((T - 3.1) / 0.25, 0.0, 1.0);
		S.Rise = 7 - 10 * S.AirTime;
	}
	else S.Impact = 0.8 * std::exp(-5 * (T - 3.4));
	if (T > 5.0) { S.Speed = 3; S.Fast = 0.06; }
	return S;
}

int main()
{
	// No sudden change: the largest way of each joint in one frame, and the largest change of its speed.
	const int Rate = 90;
	Mover M;
	M.Snap(Story(0));
	Body Last = Solve(M.Now, M.Spin);
	std::array<Vec, PartCount> LastWay{};
	double Far = 0, Jerk = 0, FarAt = 0, JerkAt = 0;
	int FarPart = 0, JerkPart = 0;
	double HipLow = 9, HipHigh = 0, HipBefore = 0, HipEnd = 0, ChargeHip = 0, RideHip = 0;
	double ShoulderTime = 0, HipTime = 0, Worst = 0;
	for (int I = 1; I < 8 * Rate; ++I)
	{
		const double T = static_cast<double>(I) / Rate;
		M.Step(Story(T), 1.0 / Rate);
		const Body B = Solve(M.Now, M.Spin);
		for (int P = 0; P < PartCount; ++P)
		{
			const Vec Way = B[P].Pos - Last[P].Pos;
			if (Way.Size() > Far) { Far = Way.Size(); FarAt = T; FarPart = P; }
			if (I > 1 && (Way - LastWay[P]).Size() > Jerk) { Jerk = (Way - LastWay[P]).Size(); JerkAt = T; JerkPart = P; }
			LastWay[P] = Way;
		}
		Last = B;
		const double Hip = M.Now.Hips.Z;
		if (T < 1.2) RideHip = Hip;
		if (T > 1.9 && T < 2.0) ChargeHip = Hip;
		if (T > 3.35 && T < 3.4) HipBefore = Hip;
		if (T > 3.4 && T < 4.0) HipLow = std::min(HipLow, Hip);
		if (T > 3.6 && T < 4.6) HipHigh = std::max(HipHigh, Hip);
		if (T > 4.8 && T < 4.9) HipEnd = Hip;
		if (T > 2.0 && ShoulderTime == 0 && M.Now.Twist > 0) ShoulderTime = T;
		if (T > 2.0 && HipTime == 0 && M.Now.HipTwist > 0) HipTime = T;
		if (T > 2.6 && T < 3.0)
		{
			const Vec Edge = B[Board].Pos + B[Board].Rot * M.Now.HoldBackAt;
			Worst = std::max(Worst, (B[HandR].Pos + B[HandR].Rot * Vec{0, 0, -Grip} - Edge).Size());
		}
	}
	Expect(Far < 0.125, "largest way of a joint in one frame " + Num(Far) + " m (part " + std::to_string(FarPart) + ", " + Num(FarAt) + " s)");
	Expect(Jerk < 0.07, "largest change of that way " + Num(Jerk) + " m (part " + std::to_string(JerkPart) + ", " + Num(JerkAt) + " s)");
	Expect(ChargeHip < RideHip - 0.2, "the rider goes low before the jump: " + Num(RideHip) + " to " + Num(ChargeHip));
	Expect(HipLow < HipBefore - 0.2, "the legs take the landing: " + Num(HipBefore) + " to " + Num(HipLow));
	Expect(HipHigh > HipEnd + 0.008, "the hips come up a little too far (" + Num(HipHigh) + ") and settle (" + Num(HipEnd) + ")");
	Expect(HipTime > ShoulderTime + 0.02 && ShoulderTime > 2.0, "shoulders lead the spin: " + Num(ShoulderTime) + " s, hips " + Num(HipTime) + " s");
	Expect(Worst < 0.04, "the hand holds the board in the spin: gap " + Num(Worst));

	// The motion is the same at each frame rate.
	{
		std::array<Vec, 3> Hand{};
		std::array<Vec, 3> Hip{};
		const int Rates[3] = {30, 60, 120};
		double Most = 0;
		for (const double End : {1.0, 1.9, 2.5, 3.6, 4.0, 6.0})
		{
			for (size_t K = 0; K < 3; ++K)
			{
				Mover One;
				One.Snap(Story(0));
				for (int I = 1; I <= static_cast<int>(End * Rates[K] + 0.5); ++I) One.Step(Story(static_cast<double>(I) / Rates[K]), 1.0 / Rates[K]);
				const Body B = Solve(One.Now, One.Spin);
				Hand[K] = B[HandL].Pos;
				Hip[K] = B[Pelvis].Pos;
			}
			Most = std::max({Most, (Hand[0] - Hand[2]).Size(), (Hip[0] - Hip[2]).Size(), (Hand[1] - Hand[2]).Size()});
		}
		Expect(Most < 0.07, "30, 60 and 120 frames per second differ by " + Num(Most) + " m");
	}

	// A bump: the board goes up at once and the hips follow later.
	{
		Mover One;
		State S;
		One.Snap(S);
		S.Rise = 1.5;
		double Low = 9;
		const double Start = One.Now.Hips.Z;
		for (int I = 0; I < 40; ++I) { One.Step(S, 1.0 / 90); Low = std::min(Low, One.Now.Hips.Z); }
		Expect(Start - Low > 0.02 && Start - Low < 0.14, "the legs take a bump: " + Num(Start - Low) + " m");
	}

	// The push foot goes on the snow and comes back into the binding, in both directions.
	for (const bool bSwitch : {false, true})
	{
		Mover One;
		State S;
		S.bSwitch = bSwitch; S.Speed = 3; S.Fast = 0.05;
		One.Snap(S);
		double Near = 9, Away = 0;
		const int Leg = bSwitch ? BootL : BootR;
		for (int I = 0; I < 400; ++I)
		{
			S.Time = I / 90.0;
			One.Step(S, 1.0 / 90);
			const Body B = Solve(One.Now);
			if (I > 90) { Near = std::min(Near, B[Leg].Pos.Z); Away = std::max(Away, std::abs(B[Leg].Pos.X)); }
		}
		Expect(Near > 0.10 && Near < 0.20 && Away > 0.35, "push foot: lowest " + Num(Near) + ", back to " + Num(Away));
		S.Speed = 15;
		for (int I = 0; I < 200; ++I) One.Step(S, 1.0 / 90);
		const Body B = Solve(One.Now);
		const Vec Bound = B[Board].Pos + B[Board].Rot * Vec{bSwitch ? Stance : -Stance, AnkleY, AnkleZ};
		Expect((B[Leg].Pos - Bound).Size() < 0.01, "the boot is back in the binding");
	}
	std::printf(Failed ? "%d motion tests FAILED\n" : "All motion tests passed\n", Failed);
	return Failed != 0;
}
