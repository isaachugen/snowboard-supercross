#include "../Source/SnowboardSupercross/HudLayout.h"
#include "../Source/SnowboardSupercross/SnowFx.h"

#include <chrono>
#include <cstdio>

using namespace RiderSim;

static int Failures = 0;
#define CHECK(X) do { if (!(X)) { ++Failures; std::printf("FAIL line %d: %s\n", __LINE__, #X); } } while (0)

static SnowFx::View Behind(const Rider& R)
{
	SnowFx::View V;
	V.Pos = R.Pos - R.Vel.Unit() * 7.5 + Vec{0, 0, 3};
	V.Forward = (R.Pos + Vec{0, 0, 1} - V.Pos).Unit();
	V.Right = Vec{-V.Forward.Y, V.Forward.X, 0}.Unit();
	V.Up = SnowFx::Cross(V.Forward, V.Right);
	return V;
}

/** All numbers are finite, unused quads have no area, and the size of a layer never changes. */
static void CheckLayers(const SnowFx::System& Fx)
{
	for (int L = 0; L < SnowFx::LayerCount; ++L)
	{
		const auto& All = Fx.Get(static_cast<SnowFx::Layer>(L));
		const int Live = Fx.Live(static_cast<SnowFx::Layer>(L));
		const int Most = SnowFx::Capacity[static_cast<size_t>(L)];
		CHECK(static_cast<int>(All.size()) == Most * 4 && Live <= Most);
		for (size_t I = 0; I < All.size(); ++I)
		{
			const SnowFx::Vertex& V = All[I];
			if (!std::isfinite(V.X + V.Y + V.Z) || V.A < 0 || V.A > 1 || V.R < 0 || V.R > 1 || V.B > 1) { CHECK(false && "bad vertex"); return; }
			if (static_cast<int>(I) >= Live * 4 && (V.A != 0 || V.X != All.back().X)) { CHECK(false && "unused quad has area"); return; }
		}
	}
}

static void CheckHud(const HudLayout::State& St, const Rider& R, double W, double H)
{
	HudLayout::DrawList List;
	HudLayout::Build(List, St, R, W, H, {R.Pos.X + 40});
	CHECK(List.Triangles.size() % 3 == 0 && List.Triangles.size() < 3 * 8000 && !List.Texts.empty());
	const double Edge = 2;
	for (const HudLayout::Vertex& V : List.Triangles)
	{
		if (!(V.X > -Edge && V.X < W + Edge && V.Y > -Edge && V.Y < H + Edge)) { CHECK(false && "shape outside the view"); std::printf("  %.0f %.0f in %.0f x %.0f\n", V.X, V.Y, W, H); return; }
	}
	for (const HudLayout::Text& T : List.Texts)
	{
		if (!(T.X > 0 && T.X < W && T.Y > 0 && T.Y < H && T.Size >= 6)) { CHECK(false && "text outside the view"); std::printf("  %s\n", T.Words.c_str()); return; }
	}
}

static void TestPool()
{
	SnowFx::Pool Pool(3);
	SnowFx::Particle P;
	for (int I = 0; I < 5; ++I) { P.Life = 1 + I; CHECK(Pool.Add(P) == (I < 3)); }
	CHECK(Pool.Num() == 3);
	Pool.Step(1.5);
	CHECK(Pool.Num() == 2); // Only the first is too old.
	Pool.Step(1.0);
	CHECK(Pool.Num() == 1 && Pool[0].Life == 3);
	Pool.Clear();
	P = {};
	P.Life = 10; P.Gravity = 10; P.FloorZ = -1; P.Vel = {5, 0, 0};
	Pool.Add(P);
	for (int I = 0; I < 200; ++I) Pool.Step(0.02);
	CHECK(std::abs(Pool[0].Pos.Z + 1) < 1e-6 && std::abs(Pool[0].Vel.X) < 0.1); // Snow lies on the slope.
}

static void TestText()
{
	using namespace HudLayout;
	CHECK(Number(0) == "0" && Number(999) == "999" && Number(12450) == "12 450" && Number(-1234567) == "-1 234 567");
	CHECK(HudLayout::Clock(0) == "0:00.00" && HudLayout::Clock(83.456) == "1:23.45");
	std::string Name;
	CHECK(FindSignature("Backside 720 CORNICE BREAKER + Indy", Name) && Name == "CORNICE BREAKER" && !FindSignature("Indy", Name));
	const auto Parts = SplitName("Switch Backside 1080 Double Frontflip Indy + Method", 22);
	CHECK(Parts.first + " " + Parts.second == "Switch Backside 1080 Double Frontflip Indy + Method" && Parts.first.size() < 35 && Parts.second.size() < 35);
	CHECK(SplitName("Boardslide", 22).second.empty());
	CHECK(std::abs(Pop(0)) < 1e-9 && std::abs(Pop(1) - 1) < 1e-9 && EaseOut(2) == 1);
	CHECK(ScaleFor(1600, 900) == 1 && ScaleFor(1600, 450) < 0.75 && ScaleFor(400, 200) == 0.5);
}

static void TestCountdown()
{
	HudLayout::State St;
	Rider R;
	CHECK(St.Countdown > 0); // The rider also waits before the first picture.
	St.Update(R, 0.016, false);
	CHECK(St.Countdown > 1.5);
	St.Update(R, 1, true);
	CHECK(St.Countdown > 1.5); // The debug menu stops the countdown.
	for (int I = 0; I < 200; ++I) St.Update(R, 0.016, false);
	CHECK(St.Countdown == 0 && St.GoAge > 0);
	R.Time = 3; R.Boost = 0.9; St.Update(R, 0.016, false);
	R = Rider(); St.Update(R, 0.016, false);
	CHECK(St.Countdown > 1.5); // A new run counts again.
	R.Time = 0.01; St.Update(R, 0.016, false);
	CHECK(St.Countdown == 0); // Nothing holds the rider: no countdown over a moving rider.
	R.Time = 5; St.Update(R, 0.016, false);
	R = Rider(); R.Pos.X = 900; St.Update(R, 0.016, false);
	CHECK(St.Countdown == 0); // Moved with the debug menu.
}

/** One full run with jumps, tricks, turns, boost and crashes. */
static void TestRun(int Course)
{
	Slope::Select(Course);
	Rider R;
	SnowFx::System Fx;
	HudLayout::State St;
	int Spray = 0, Sparks = 0, Glow = 0, Lines = 0, Landings = 0, Counted = 0, Shown = 0, MostSnow = 0;
	double Seconds = 0;
	int Frames = 0;
	for (; !R.bFinished && R.Time < 200; ++Frames)
	{
		Controls C;
		const double Want = std::atan2(Slope::Center(R.Pos.X + 45) - R.Pos.Y, 45.0) / Rad;
		C.Steer = std::clamp((Want - R.Heading) / 12.0 + 0.8 * std::sin(R.Time * 2), -1.0, 1.0);
		C.bBoost = std::fmod(R.Time, 5) < 2;
		C.bTuck = std::fmod(R.Time, 7) < 2;
		C.SpinYaw = R.bAir && R.AirTime < 0.8;
		C.bGrabFront = R.bAir && St.GroundIn > 0.4;
		C.bGrabRear = C.bGrabFront && R.bRush;
		C.Lean = C.bGrabRear ? 1 : 0;
		for (const Slope::Ramp& Ramp : Slope::Active().Ramps) C.bCrouch |= !R.bAir && R.Pos.X > Ramp.X - 20 && R.Pos.X < Ramp.Lip() - 1.5;
		const double Age = St.Landing.Age;
		R.Step(C, 1 / 120.0);
		R.Step(C, 1 / 120.0);
		const auto Start = std::chrono::steady_clock::now();
		Fx.Step(R, Behind(R), 1 / 60.0);
		Seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
		St.Update(R, 1 / 60.0, false);
		if (Fx.Carve() > 0.5) Spray = std::max(Spray, Fx.Live(SnowFx::Snow));
		MostSnow = std::max(MostSnow, Fx.Live(SnowFx::Snow));
		if (R.Rail >= 0) Sparks = std::max(Sparks, Fx.Live(SnowFx::Hot) - SnowFx::RibbonQuads);
		else CHECK(R.Rail >= 0 || Fx.Live(SnowFx::Hot) >= SnowFx::RibbonQuads);
		if (R.bBoosting) Glow = std::max(Glow, Fx.Live(SnowFx::Glow));
		if (R.SpeedKmh() < 70 && Frames < 100) CHECK(Fx.Live(SnowFx::Wind) == 0);
		if (R.bAir && R.AirTime > 0.6) CHECK(Fx.Live(SnowFx::Shadow) == SnowFx::ShadowCells * SnowFx::ShadowCells);
		if (!R.bAir) CHECK(Fx.Live(SnowFx::Shadow) == 0 && Fx.Live(SnowFx::Target) == 0);
		if (R.TrickCount > Counted) { Counted = R.TrickCount; CHECK(St.Trick.Title == R.LastTrick && St.Trick.Age == 0); }
		Lines = std::max(Lines, Fx.Live(SnowFx::Wind));
		if (St.Landing.Age < Age) ++Landings;
		if (St.Trick.IsOn()) ++Shown;
		if (Frames % 10 == 0)
		{
			CheckLayers(Fx);
			CheckHud(St, R, 1600, 900);
			CheckHud(St, R, 1600, 450);
			CheckHud(St, R, 800, 450);
			CheckHud(St, R, 2560, 1440);
		}
	}
	for (int I = 0; I < 90; ++I) St.Update(R, 1 / 60.0, false);
	CHECK(R.bFinished && St.FinishAge > 1);
	CheckHud(St, R, 1600, 450);
	CHECK(Spray > 100 && Glow > 5 && Lines > 2 && Landings > 0 && Shown > 0);
	CHECK(St.TopSpeed > 120 && St.LongestAir > 0.5);
	std::printf("effects on %-12s snow %d  sparks %d  glow %d  lines %d  landings %d  %.3f ms per frame\n", Slope::Active().Name, MostSnow, Sparks, Glow, Lines, Landings, 1000 * Seconds / Frames);

	// A restart removes all particles of the old run.
	R = Rider();
	Fx.Step(R, Behind(R), 1 / 60.0);
	CHECK(Fx.Live(SnowFx::Snow) < 10 && Fx.Live(SnowFx::Glow) == 0);
	CheckLayers(Fx);
}

static void TestEvents()
{
	Slope::Select(0);
	Rider R;
	R.Pos = {150, 0, Slope::Height(150, 0)};
	R.Vel = {35, 0, -14};
	R.Time = 5;
	SnowFx::System Fx;
	HudLayout::State St;
	const auto Both = [&] { Fx.Step(R, Behind(R), 1 / 60.0); St.Update(R, 1 / 60.0, false); };
	Both();
	Rider Crashed = R;
	++Crashed.Crashes; Crashed.CrashLeft = 1.2; Crashed.Time += 0.01;
	std::swap(R, Crashed);
	Both();
	CHECK(Fx.Live(SnowFx::Snow) > 100 && St.Trick.Title == "CRASH" && St.Trick.Points == "-1000");
	const int Before = Fx.Live(SnowFx::Snow);
	Fx.Step(R, Behind(R), 0); // The debug menu is open: nothing moves.
	CHECK(Fx.Live(SnowFx::Snow) == Before);

	// Landing quality.
	for (const auto& [Yaw, Words] : {std::pair{182.0, "PERFECT LANDING"}, std::pair{205.0, "CLEAN LANDING"}, std::pair{230.0, "SKETCHY LANDING"}})
	{
		HudLayout::State S;
		Rider A; A.Time = 1; A.bAir = true; A.Yaw = Yaw;
		S.Update(A, 0.01, false);
		A.bAir = false; A.LastAirTime = 2; A.Combo = 1; A.ComboPoints = A.LastPoints = 100; A.LastTrick = "Backside 180"; ++A.TrickCount;
		S.Update(A, 0.01, false);
		CHECK(S.Landing.Title == Words && S.Trick.Title == "Backside 180" && S.Trick.Points == "+100");
	}

	// Sparks on a rail.
	{
		const Slope::RailLine L = Slope::GetRail(Slope::Active().Rails[0]);
		Rider A; A.Time = 1; A.Pos = L.A; A.Vel = (L.B - L.A).Unit() * 35; A.Rail = 0;
		SnowFx::System Rail;
		for (int I = 0; I < 40; ++I) { A.Step({}, 1 / 60.0); Rail.Step(A, Behind(A), 1 / 60.0); }
		CHECK(A.Rail >= 0 && Rail.Live(SnowFx::Hot) > SnowFx::RibbonQuads + 20 && Rail.Live(SnowFx::Snow) == 0);
	}

	// Straight, a little snow goes about 30 cm high. A hard turn throws many times more, and higher.
	double High[2] = {}, Cover[2] = {};
	for (int Turn = 0; Turn < 2; ++Turn)
	{
		Rider A; A.Time = 1; A.Pos = {120, 0, Slope::Height(120, 0)}; A.Vel = A.Forward() * 40;
		SnowFx::System Side;
		for (int I = 0; I < 60; ++I) { Controls In; In.Steer = Turn; A.Step(In, 1 / 60.0); Side.Step(A, Behind(A), 1 / 60.0); }
		CHECK(!A.bAir);
		for (size_t Q = 0; Q < static_cast<size_t>(Side.Live(SnowFx::Snow)); ++Q)
		{
			const SnowFx::Vertex &V = Side.Get(SnowFx::Snow)[Q * 4], &W = Side.Get(SnowFx::Snow)[Q * 4 + 2];
			const double X = 0.5 * (V.X + W.X), Y = 0.5 * (V.Y + W.Y);
			High[Turn] = std::max(High[Turn], 0.5 * (V.Z + W.Z) - Slope::Height(X, Y));
			Cover[Turn] += V.A;
		}
	}
	std::printf("spray: straight %.2f m high, amount %.0f; hard turn %.2f m, amount %.0f\n", High[0], Cover[0], High[1], Cover[1]);
	CHECK(High[0] > 0.15 && High[0] < 0.5 && High[1] > 0.8 && Cover[1] > 5 * Cover[0]);

	// The ring is where the rider really lands.
	Rider J;
	J.Pos = {330, 0, Slope::Height(330, 0) + 12};
	J.Vel = {40, 2, 6};
	J.bAir = true;
	Vec Place;
	double Seconds = 0, Real = 0;
	CHECK(SnowFx::System::FindLanding(J, Place, Seconds));
	while (J.bAir && Real < 9) { J.Step({}, 1 / 120.0); Real += 1 / 120.0; }
	CHECK((J.Pos - Place).Size() < 2.5 && std::abs(Real - Seconds) < 0.1);

	// The warning for a signature trick, and its large popup.
	{
		HudLayout::State S;
		Rider A; A.Time = 1; A.bAir = true; A.AirTime = 1; A.bRush = true; A.RushLeft = 5; A.GrabNow = Grab::Whiteout; A.Tweak = 1;
		A.Pos = {330, 0, Slope::Height(330, 0) + 4}; A.Vel = {40, 0, -25};
		S.Update(A, 0.01, false);
		S.Countdown = 0;
		HudLayout::DrawList List;
		HudLayout::Build(List, S, A, 1600, 900, {});
		const auto Has = [&List](const std::string& W) { return std::any_of(List.Texts.begin(), List.Texts.end(), [&W](const HudLayout::Text& T) { return T.Words == W; }); };
		CHECK(S.GroundIn < 0.9 && Has("WHITEOUT") && Has("LET GO NOW!"));
		A.LastTrick = "Backside 360 WHITEOUT"; A.LastPoints = 3000; ++A.TrickCount; A.Combo = 1; A.ComboPoints = 3000; A.bAir = false; A.GrabNow = Grab::None;
		S.Update(A, 0.01, false);
		S.Trick.Age = 0.5;
		HudLayout::Build(List, S, A, 1600, 900, {});
		CHECK(S.Trick.bBig && Has("WHITEOUT") && Has("Backside 360") && Has("+3 000"));
		for (const HudLayout::Text& T : List.Texts) CHECK(T.Edge > 0 && T.EdgeColor.A > 0); // Readable over trees and snow.
	}

	// The limit holds when far too many particles are asked for.
	Fx.Density = 50;
	for (int I = 0; I < 120; ++I) { R.Time += 1 / 60.0; ++R.Crashes; R.bRush = true; R.CrashLeft = I % 2; Both(); CheckLayers(Fx); }
}

int main()
{
	TestPool();
	TestText();
	TestCountdown();
	TestEvents();
	for (int I = 0; I < static_cast<int>(Slope::All().size()); ++I) TestRun(I);
	std::printf(Failures ? "%d effects checks FAILED\n" : "All effects tests passed\n", Failures);
	return Failures != 0;
}
