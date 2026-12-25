#include "../Source/SnowboardSupercross/RiderSim.h"

#include <cstdio>
#include <functional>
#include <vector>

using namespace RiderSim;

static int Failures = 0;
#define CHECK(X) do { if (!(X)) { ++Failures; std::printf("FAIL line %d: %s\n", __LINE__, #X); } } while (0)

struct Result { Rider R; double MaxKmh = 0; std::vector<double> Airs; };

static Result Run(const std::function<Controls(const Rider&)>& Play, double Hz = 120, double Limit = 200)
{
	Result Out;
	bool bWasAir = false;
	while (!Out.R.bFinished && Out.R.Time < Limit)
	{
		Out.R.Step(Play(Out.R), 1.0 / Hz);
		Out.MaxKmh = std::max(Out.MaxKmh, Out.R.SpeedKmh());
		if (bWasAir && !Out.R.bAir && Out.R.LastAirTime > 1) Out.Airs.push_back(Out.R.LastAirTime);
		bWasAir = Out.R.bAir;
		CHECK(std::isfinite(Out.R.Pos.X + Out.R.Pos.Z + Out.R.Vel.X));
		CHECK(Out.R.Pos.Z >= Slope::Height(Out.R.Pos.X, Out.R.Pos.Y) - 1e-6);
	}
	return Out;
}

static bool OnRamp(const Rider& R, double From, double To)
{
	for (int I = 0; I < Slope::RampCount; ++I)
	{
		const double U = R.Pos.X - Slope::GetRamp(I).X;
		if (U > From && U < To) return true;
	}
	return false;
}

/** Crouches before each ramp and releases near the lip. */
static Controls Jumper(const Rider& R)
{
	Controls C;
	C.bCrouch = !R.bAir && OnRamp(R, -30, 33.5);
	return C;
}

static void Print(const char* Name, const Result& X)
{
	std::printf("%-12s time %5.1f s  max %3.0f km/h  score %5d  crashes %d  air:", Name, X.R.Time, X.MaxKmh, X.R.Score, X.R.Crashes);
	for (double A : X.Airs) std::printf(" %.1f", A);
	std::printf("\n");
}

int main()
{
	{
		Rider R; // Cruise speed on the open slope, before the first ramp.
		R.Vel = Vec{36, 0, -36 * Slope::Grade};
		while (R.Pos.X < 255) R.Step({}, 1 / 120.0);
		std::printf("cruise %.0f km/h\n", R.SpeedKmh());
		CHECK(R.SpeedKmh() > 130 && R.SpeedKmh() < 150);
	}
	const Result Plain = Run([](const Rider&) { return Controls{}; });
	Print("no input", Plain);
	CHECK(Plain.R.bFinished && Plain.R.Crashes == 0 && Plain.R.Score == 0);

	const Result Jump = Run(Jumper);
	Print("jump", Jump);
	CHECK(Jump.R.bFinished && !Jump.Airs.empty());
	// The straight line hits three full ramps and the edge of one side ramp.
	int Large = 0;
	for (double A : Jump.Airs) { CHECK(A <= 5.0); Large += A >= 3.3; }
	CHECK(Large == 3);

	const Result Trick = Run([](const Rider& R) {
		Controls C = Jumper(R);
		// Stops the spin before the landing, as a player does.
		if (R.bAir && (R.Vel.Z > 0 || R.Pos.Z - Slope::Height(R.Pos.X, R.Pos.Y) > 14)) { C.SpinYaw = 1; C.bGrab = true; }
		C.bBoost = !R.bAir;
		return C;
	});
	Print("tricks+boost", Trick);
	CHECK(Trick.R.Crashes == 0 && Trick.R.Score > 0);
	CHECK(Trick.R.Time < Jump.R.Time);
	CHECK(Trick.MaxKmh <= 231);

	const Result Bad = Run([](const Rider& R) {
		Controls C = Jumper(R);
		C.SpinFlip = 1; // Never stops the flip.
		return C;
	});
	Print("never stop", Bad);
	CHECK(Bad.R.Crashes > 0 && Bad.R.bFinished);

	{
		// Pre-hold: the same jump, with the spin held before or only after take-off.
		const auto SpinAfter = [](bool bPreHold, bool bJump, double Seconds, bool bFlip) {
			Rider R;
			R.Pos = Vec{200, 0, Slope::Height(200, 0)};
			R.Vel = Vec{36, 0, -36 * Slope::Grade};
			while (R.Time < 20 && !(R.bAir && R.AirTime >= Seconds))
			{
				Controls C;
				C.bCrouch = bJump && !R.bAir && R.Pos.X < 293;
				const double Held = R.bAir || bPreHold ? 1 : 0;
				(bFlip ? C.SpinFlip : C.SpinYaw) = Held;
				C.bGrab = Held > 0;
				R.Step(C, 1 / 120.0);
			}
			CHECK(R.bAir);
			return R;
		};
		for (const bool bJump : {true, false})
		{
			const Rider Late = SpinAfter(false, bJump, 0.5, false);
			const Rider Early = SpinAfter(true, bJump, 0.5, false);
			std::printf("pre-hold %s: %.0f deg in 0.5 s, without %.0f\n", bJump ? "jump" : "edge", Early.Yaw, Late.Yaw);
			CHECK(Early.Yaw > Late.Yaw * 1.6);
			CHECK(Early.GrabTime > Late.GrabTime + 0.2);
			CHECK(SpinAfter(true, bJump, 0.5, true).Flip > SpinAfter(false, bJump, 0.5, true).Flip * 1.6);
		}
		// The charge fades if the player lets go early.
		Rider R;
		Controls C;
		C.SpinYaw = 1;
		for (int I = 0; I < 90; ++I) R.Step(C, 1 / 120.0);
		CHECK(R.WindYaw > 0.99);
		for (int I = 0; I < 120; ++I) R.Step({}, 1 / 120.0);
		CHECK(R.WindYaw < 0.1);
	}

	const Result Slow = Run(Jumper, 60);
	CHECK(std::abs(Slow.R.Time - Jump.R.Time) < 2.0);

	{
		Rider L, Rt;
		for (int I = 0; I < 120; ++I)
		{
			Controls C; C.Steer = -1; L.Step(C, 1 / 120.0);
			C.Steer = 1; Rt.Step(C, 1 / 120.0);
		}
		CHECK(L.Pos.Y < -1 && Rt.Pos.Y > 1);
	}
	std::printf(Failures ? "%d FAILED\n" : "All tests passed\n", Failures);
	return Failures != 0;
}
