#include "../Source/SnowboardSupercross/RiderSim.h"
#include "../Source/SnowboardSupercross/SnowTrack.h"

#include <cstdio>
#include <functional>
#include <vector>

using namespace RiderSim;

static int Failures = 0;
#define CHECK(X) do { if (!(X)) { ++Failures; std::printf("FAIL line %d: %s\n", __LINE__, #X); } } while (0)

struct Result { Rider R; double MaxKmh = 0; std::vector<double> Airs; };

static Result Run(const std::function<Controls(const Rider&)>& Play, double Hz = 120, double Limit = 200, double JumpMax = Tuning().JumpMax)
{
	Result Out;
	Out.R.T.JumpMax = JumpMax;
	bool bWasAir = false;
	while (!Out.R.bFinished && Out.R.Time < Limit)
	{
		Out.R.Step(Play(Out.R), 1.0 / Hz);
		Out.MaxKmh = std::max(Out.MaxKmh, Out.R.SpeedKmh());
		if (bWasAir && !Out.R.bAir && Out.R.LastAirTime > 1) Out.Airs.push_back(Out.R.LastAirTime);
		bWasAir = Out.R.bAir;
		CHECK(std::isfinite(Out.R.Pos.X + Out.R.Pos.Z + Out.R.Vel.X));
		CHECK(Out.R.Pos.Z >= Slope::Height(Out.R.Pos.X, Out.R.Pos.Y) - 1e-6 || Out.R.bFinished);
	}
	return Out;
}

static bool OnRamp(const Rider& R, double From, double To)
{
	for (const Slope::Ramp& Ramp : Slope::Active().Ramps)
	{
		const double U = R.Pos.X - Ramp.X;
		if (U > From && U < Ramp.Length + To) return true;
	}
	return false;
}

/** Crouches before each ramp and releases near the lip. */
static Controls Jumper(const Rider& R)
{
	Controls C;
	C.bCrouch = !R.bAir && OnRamp(R, -30, -1.5);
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
		R.Vel = Vec{36, 0, -36 * Slope::Active().Grade};
		while (R.Pos.X < 255) R.Step({}, 1 / 120.0);
		std::printf("cruise %.0f km/h\n", R.SpeedKmh());
		CHECK(R.SpeedKmh() > 145 && R.SpeedKmh() < 162);

		Rider K; // Tuck is clearly faster, turns more slowly and does not jump.
		K.Vel = Vec{36, 0, -36 * Slope::Active().Grade};
		Controls C;
		C.bTuck = true;
		while (K.Pos.X < 255) { K.Step(C, 1 / 120.0); CHECK(!K.bAir); }
		std::printf("tuck %.0f km/h\n", K.SpeedKmh());
		CHECK(K.SpeedKmh() > R.SpeedKmh() + 35);
		Rider P, Q; // The tuck must be easy to feel in the first two seconds.
		P.Vel = Q.Vel = Vec{36, 0, -36 * Slope::Active().Grade};
		for (int I = 0; I < 240; ++I) { P.Step({}, 1 / 120.0); Q.Step(C, 1 / 120.0); }
		std::printf("after 2 s: tuck %.0f, normal %.0f km/h\n", Q.SpeedKmh(), P.SpeedKmh());
		CHECK(Q.SpeedKmh() > P.SpeedKmh() + 20);
	}
	{
		// The landing assist never turns against the spin, for every release time and both directions.
		for (const double Dir : {1.0, -1.0})
		for (const bool bFlip : {false, true})
		for (int Release = 2; Release < 180; ++Release)
		{
			Rider R;
			R.Pos = Vec{200, 0, Slope::Height(200, 0) + 400}; // High, so that the assist can finish.
			R.bAir = true;
			R.Vel = Vec{36, 0, 0};
			double Last = 0;
			for (int I = 0; I < Release + 240; ++I)
			{
				Controls C;
				if (I < Release) (bFlip ? C.SpinFlip : C.SpinYaw) = Dir;
				R.Step(C, 1 / 120.0);
				const double Now = Dir * (bFlip ? R.Flip : R.Yaw);
				CHECK(Now >= Last - 1e-9);
				Last = Now;
			}
			const double Period = bFlip ? 360 : 180;
			const double Past = Last - std::floor(Last / Period + 1e-6) * Period;
			CHECK(R.bAir && Past <= (bFlip ? R.T.HoldFlip : R.T.HoldYaw) + 0.1);
		}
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

	const auto PlayTricks = [](const Rider& R) {
		Controls C = Jumper(R);
		// Stops the spin before the landing, as a player does.
		if (R.bAir && (R.Vel.Z > 0 || R.Pos.Z - Slope::Height(R.Pos.X, R.Pos.Y) > 20)) { C.SpinYaw = 1; C.bGrabRear = true; }
		C.bBoost = !R.bAir;
		return C;
	};
	const Result Trick = Run(PlayTricks);
	Print("tricks+boost", Trick);
	CHECK(Trick.R.Crashes == 0 && Trick.R.Score > 0);
	CHECK(Trick.R.Time < Jump.R.Time);
	CHECK(Trick.MaxKmh <= Trick.R.T.MaxSpeed * 3.6 + 1);

	const auto PlayNeverStop = [](const Rider& R) {
		Controls C = Jumper(R);
		C.SpinFlip = 1; // Never stops the flip.
		return C;
	};
	const Result Bad = Run(PlayNeverStop);
	Print("never stop", Bad);
	CHECK(Bad.R.Crashes > 0 && Bad.R.bFinished);
	{
		// One run can land well by luck, so compare the average of many slightly different jumps.
		double Good = 0, Lucky = 0, Crashes = 0;
		constexpr int Runs = 21;
		for (int I = 0; I < Runs; ++I)
		{
			const double Power = 8.0 + 0.1 * I;
			Good += Run(PlayTricks, 120, 200, Power).R.Score / double(Runs);
			const Result X = Run(PlayNeverStop, 120, 200, Power);
			Lucky += X.R.Score / double(Runs);
			Crashes += X.R.Crashes / double(Runs);
		}
		std::printf("average of %d runs: tricks %.0f, never stop %.0f with %.1f crashes\n", Runs, Good, Lucky, Crashes);
		CHECK(Lucky < 0.6 * Good);
	}

	{
		// Pre-hold: the same jump, with the spin held before or only after take-off.
		const auto SpinAfter = [](bool bPreHold, bool bJump, double Seconds, bool bFlip) {
			Rider R;
			R.Pos = Vec{200, 0, Slope::Height(200, 0)};
			R.Vel = Vec{36, 0, -36 * Slope::Active().Grade};
			while (R.Time < 20 && !(R.bAir && R.AirTime >= Seconds))
			{
				Controls C;
				C.bCrouch = bJump && !R.bAir && R.Pos.X < 293;
				const double Held = R.bAir || bPreHold ? 1 : 0;
				(bFlip ? C.SpinFlip : C.SpinYaw) = Held;
				C.bGrabRear = Held > 0;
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

	{
		// The board presses a groove, pushes snow to the sides, and tiles agree at their shared edge.
		using namespace SnowTrack;
		Tile A, B;
		B.X0 = TileSize;
		for (Tile* T : {&A, &B}) CHECK(T->Stamp(1, 2.5, 9, 2.5, 0.25, 0.16));
		const int Mid = Cells / 2;
		CHECK(std::abs(A.Offset(Mid, Mid) + 0.16) < 1e-6);
		double Top = 0;
		for (int J = 0; J <= Cells; ++J)
		{
			Top = std::max(Top, A.Offset(Mid, J));
			CHECK(std::abs(A.Offset(Cells, J) - B.Offset(0, J)) < 1e-6);
		}
		CHECK(Top > 0.03 && A.Offset(Mid, 0) == 0);
		CHECK(!A.Stamp(1, 2.5, 9, 2.5, 0.25, 0.16)); // No change the second time.
		CHECK(!A.Stamp(50, 50, 51, 50, 0.25, 0.16));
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
	{
		// Rails: ride on from the snow, hold the combo, leave at the end.
		Rider R;
		const Slope::RailLine L = Slope::GetRail(Slope::Active().Rails[0]);
		R.Pos = Vec{L.A.X - 15, L.A.Y, Slope::Height(L.A.X - 15, L.A.Y)};
		R.Vel = Vec{36, 0, -36 * Slope::Active().Grade};
		double OnRail = 0;
		while (R.Pos.X < L.B.X + 5) { R.Step({}, 1 / 120.0); OnRail += R.Rail >= 0 ? 1 / 120.0 : 0; }
		std::printf("rail %.1f s, combo %d, points %d\n", OnRail, R.Combo, R.ComboPoints);
		CHECK(OnRail > 1 && R.Combo == 1 && R.Crashes == 0);
	}

	{
		// The side of a rail is solid: slow contact is a bump, fast contact is a crash. Nobody passes through it.
		for (const double Angle : {8.0, 50.0})
		{
			Rider R;
			const Slope::RailLine L = Slope::GetRail(Slope::Active().Rails[0]);
			const double Speed = 20;
			R.Pos = Vec{L.A.X + 15, L.A.Y - 2.5, Slope::Height(L.A.X + 15, L.A.Y - 2.5)};
			R.Heading = Angle;
			R.Vel = Vec{Speed * std::cos(Angle * Rad), Speed * std::sin(Angle * Rad), -Speed * std::cos(Angle * Rad) * Slope::Active().Grade};
			double Bump = 0;
			while (R.Pos.X < L.B.X - 1 && R.Time < 10)
			{
				R.Step({}, 1 / 120.0);
				Bump = std::max(Bump, R.Impact);
				CHECK(R.Pos.X > L.B.X || R.Pos.Y < L.A.Y);
			}
			std::printf("rail side at %.0f deg: crashes %d, bump %.2f\n", Angle, R.Crashes, Bump);
			CHECK(R.Crashes == (Angle > 20 ? 1 : 0) && R.Rail < 0 && (Angle > 20 || Bump > 0.05));
		}
	}

	{
		// Grabs: one jump with chosen buttons. Returns the rider after the landing.
		struct Buttons { bool bFront, bRear, bBoth; double Lean, Steer, Hold; };
		const auto JumpWith = [](const Buttons& B, bool bRush, double Spin = 0) {
			Rider R;
			R.bRush = bRush;
			R.RushLeft = 99;
			R.Pos = Vec{200, 0, Slope::Height(200, 0)};
			R.Vel = Vec{40, 0, -40 * Slope::Active().Grade};
			bool bFlew = false;
			while (R.Time < 9 && !(bFlew && !R.bAir))
			{
				Controls C;
				C.bCrouch = !bFlew && R.Pos.X < Slope::Active().Ramps[0].Lip() - 1;
				if (R.bAir && R.AirTime > 0.3) bFlew = true;
				if (R.bAir && R.AirTime > 0.2 && R.AirTime < 0.2 + B.Hold)
				{
					C.bGrabFront = B.bFront;
					C.bGrabRear = B.bRear && (!B.bFront || R.AirTime > 0.27); // The second finger is late.
					C.bGrabBoth = B.bBoth;
					C.Lean = B.Lean;
					C.Steer = B.Steer;
				}
				if (R.bAir && Spin != 0 && std::abs(R.Yaw) < std::abs(Spin) - 90) C.SpinYaw = Spin > 0 ? 1 : -1;
				R.Step(C, 1 / 120.0);
			}
			return R;
		};
		const struct { Buttons B; const char* Name; } Grabs[] = {
			{{false, true, false, 0, 0, 1}, "Indy"}, {{true, false, false, 0, 0, 1}, "Mute"},
			{{true, false, false, -1, 0, 1}, "Melon"}, {{false, true, false, 1, 0, 1}, "Stalefish"},
			{{true, false, false, 1, 0, 1}, "Nose Grab"}, {{false, true, false, -1, 0, 1}, "Tail Grab"},
			{{true, true, false, 0, 0, 1}, "Method"}, {{false, false, true, 0, 0, 1}, "Method"},
			{{false, false, true, 1, 0, 1}, "CORNICE BREAKER"}, {{false, false, true, -1, 0, 1}, "WHITEOUT"},
			{{false, false, true, 0, 1, 1}, "POLAR TWIST"}};
		for (const auto& G : Grabs)
		{
			const Rider R = JumpWith(G.B, true);
			std::printf("grab %-16s %d points\n", R.LastTrick.c_str(), R.LastPoints);
			CHECK(R.LastTrick == G.Name && R.Crashes == 0 && R.TrickCount == 1);
		}
		// Without a rush, the same buttons are a Method. A signature that is still held at the landing gives nothing.
		CHECK(JumpWith({false, false, true, 1, 0, 1}, false).LastTrick == "Method");
		CHECK(JumpWith({false, false, true, 1, 0, 99}, true).LastPoints == 0);
		// A longer hold gives more points per second.
		const int Short = JumpWith({false, true, false, 0, 0, 0.4}, false).LastPoints;
		const int Long = JumpWith({false, true, false, 0, 0, 1.2}, false).LastPoints;
		CHECK(Long > 3.3 * Short);
		const Rider Left = JumpWith({false, true, false, 0, 0, 1}, false, -540), Right = JumpWith({false, true, false, 0, 0, 1}, false, 720);
		std::printf("%s, %s\n", Left.LastTrick.c_str(), Right.LastTrick.c_str());
		CHECK(Left.LastTrick == "Frontside 540 Indy" && Left.bSwitch && Right.LastTrick == "Backside 720 Indy" && !Right.bSwitch);
		CHECK(RotationName(180, -2, true) == "Switch Frontside 180 Double Backflip");
	}
	{
		// Rail tricks: ride onto the first rail and hold one input.
		const struct { double Lean, Steer; const char* Name; } Moves[] = {
			{0, 0, "50-50"}, {0, 1, "Boardslide"}, {1, 0, "Nose Press"}, {-1, 0, "Tail Press"}};
		for (const auto& M : Moves)
		{
			Rider R;
			const Slope::RailLine L = Slope::GetRail(Slope::Active().Rails[0]);
			R.Pos = Vec{L.A.X - 5, L.A.Y, Slope::Height(L.A.X - 5, L.A.Y)};
			R.Vel = Vec{25, 0, -25 * Slope::Active().Grade};
			double Turned = 0;
			while (R.Time < 6 && R.TrickCount == 0)
			{
				Controls C;
				if (R.Rail >= 0) { C.Lean = M.Lean; C.Steer = M.Steer; }
				R.Step(C, 1 / 120.0);
				Turned = std::max(Turned, std::abs(R.SlideYaw) + std::abs(R.PressPitch));
			}
			std::printf("rail %-12s %d points, board angle %.0f\n", R.LastTrick.c_str(), R.LastPoints, Turned);
			CHECK(R.LastTrick == M.Name && R.bFromRail && (Turned > 10) == (M.Lean != 0 || M.Steer != 0));
		}
	}

	// Every course: features fit, and riders of different skill can finish.
	for (int Index = 0; Index < static_cast<int>(Slope::All().size()); ++Index)
	{
		Slope::Select(Index);
		const Slope::Course& C = Slope::Active();
		std::printf("--- %s\n", C.Name);
		for (const Slope::Ramp& Ramp : C.Ramps)
		{
			CHECK(Ramp.X == std::floor(Ramp.X) && Ramp.Length == std::floor(Ramp.Length)); // The mesh needs whole metres.
			CHECK(Ramp.Lip() < C.Finish - 150);
		}
		for (const Slope::Rail& Rail : C.Rails)
		{
			const Slope::RailLine L = Slope::GetRail(Rail);
			CHECK(L.A.Z - Slope::Height(L.A.X, L.A.Y) < 4.5);
			for (const Slope::Ramp& Ramp : C.Ramps)
				for (double T = 0; T <= 1; T += 0.05)
				{
					const Vec P = L.A + (L.B - L.A) * T;
					CHECK(P.X < Ramp.X || P.X > Ramp.Lip() + 1 || Slope::RampAcross(Ramp, P.Y) == 0);
				}
		}
		const auto Follow = [](const Rider& R, double Side) {
			const double Ahead = R.Pos.X + 45;
			const double Want = std::atan2(Slope::Center(Ahead) + Side - R.Pos.Y, 45.0) / Rad;
			return std::clamp((Want - R.Heading) / 12.0, -1.0, 1.0);
		};
		const Result Easy = Run([&](const Rider& R) { Controls X; X.Steer = Follow(R, 0); return X; });
		Print("easy", Easy);
		CHECK(Easy.R.bFinished && Easy.R.Crashes <= 1);
		double Best = 1e9, BestSide = 0;
		int BestScore = 0;
		for (const double Side : {-24.0, -12.0, 0.0, 12.0, 24.0})
		{
			const Result Fast = Run([&](const Rider& R) {
				Controls X = Jumper(R);
				X.Steer = Follow(R, Side);
				X.bTuck = !R.bAir;
				X.bBoost = !R.bAir;
				const double Up = R.Pos.Z - Slope::Height(R.Pos.X, R.Pos.Y);
				if (R.bAir && (R.Vel.Z > 0 || Up > 14)) { X.SpinYaw = 1; X.SpinFlip = R.AirTime < 0.7; X.bGrabRear = true; }
				return X;
			});
			Print("fast", Fast);
			CHECK(Fast.R.bFinished && Fast.R.Crashes <= 4);
			for (double A : Fast.Airs) CHECK(A < 6.5);
			if (Fast.R.Time < Best) { Best = Fast.R.Time; BestSide = Side; }
			BestScore = std::max(BestScore, Fast.R.Score);
		}
		std::printf("best %.1f s on side %.0f, best score %d\n", Best, BestSide, BestScore);
		CHECK(Best < Easy.R.Time);
	}
	Slope::Select(0);
	std::printf(Failures ? "%d FAILED\n" : "All tests passed\n", Failures);
	return Failures != 0;
}
