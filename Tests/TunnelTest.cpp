// Tests the ice tunnels: riders go in, ride through and come out. The camera and all props too.
// All places come from Tunnels.h and the course, so this test also fits after a tunnel or a course changes.
#include "../Source/SnowboardSupercross/NatureLayout.h"
#include "../Source/SnowboardSupercross/RiderSim.h"

#include <cstdio>
#include <functional>
#include <string>

using namespace RiderSim;

static int Failures = 0;
static void Check(bool bGood, const std::string& What)
{
	if (bGood) return;
	if (++Failures <= 40) std::printf("  FAILED: %s\n", What.c_str());
}

/** Side of a route at X, from the centre line. */
static double RouteSide(const Slope::Route& Line, double X)
{
	const std::vector<Slope::Point>& P = Line.Points;
	size_t I = 1;
	while (I + 1 < P.size() && P[I].X < X) ++I;
	return P[I - 1].Y + (P[I].Y - P[I - 1].Y) * std::clamp((X - P[I - 1].X) / (P[I].X - P[I - 1].X), 0.0, 1.0);
}

/** Where a test ride ends: far after the exit, but before the next tunnel and the end of the course. */
static double EndOf(const Slope::Tunnel& T)
{
	double End = std::min(T.Exit + 200, Slope::Active().Length() - 60.0);
	for (const Slope::Tunnel& O : Slope::Active().Tunnels)
		if (O.Mouth > T.Exit) End = std::min(End, O.Mouth - Slope::TunnelCut - 6);
	return End;
}

/** The line after the exit: from the exit to the main route, as in Slope::AddTunnels(). */
static double After(const Slope::Tunnel& T, double X)
{
	if (T.Strand >= 0) return Slope::Center(X) + Slope::StrandAt(*Slope::Active().Lanes, T.Strand, X).Off;
	const double Main = Slope::Center(X) + RouteSide(Slope::Active().Routes.front(), X), Out = Slope::Center(X) + T.Path.back().Y;
	return Out + (Main - Out) * std::clamp((X - T.Exit - 45) / 105, 0.0, 1.0);
}

/** The line of the tunnel, also before and after it. */
static double Along(const Slope::Tunnel& T, double X)
{
	if (T.Strand >= 0) return After(T, X);
	return X < T.Mouth - 30 ? Slope::Center(X) + T.Path.front().Y : X < T.Exit ? Slope::TunnelMiddle(T, X) : After(T, X);
}

struct Trip
{
	Rider R;
	int Crashes = 0; // Up to 100 m after the exit.
	bool bIn = false, bOut = false, bOnTop = false;
	double Slowest = 1e9, Pop = 0, Landing = 0, Closest = 1e9, Wall = 0; // Closest = the camera to the ice. Wall = highest place on the wall.
};

/** Rides from the place of R to EndOf(). Kmh > 0 keeps this speed as long as the rider is in the tunnel. */
static Trip Ride(int Index, Rider R, double Kmh, const std::function<Controls(const Rider&)>& Play, const std::string& Name)
{
	const Slope::Tunnel& T = Slope::Active().Tunnels[static_cast<size_t>(Index)];
	Trip Out;
	Vec Look = R.Vel.Unit();
	double Left = -1;
	for (int Step = 0; Step < 120 * 90 && R.Pos.X < EndOf(T); ++Step)
	{
		const bool bAir = R.bAir;
		R.Step(Play(R), 1 / 120.0);
		if (Kmh > 0 && R.Pos.X < T.Exit) R.Vel = R.Vel * (Kmh / 3.6 / std::max(1.0, R.Vel.Size()));
		if (R.Pos.X < T.Exit + 100) Out.Crashes = R.Crashes;
		const double X = R.Pos.X, Middle = Slope::TunnelMiddle(T, X), A = std::abs(R.Pos.Y - Middle);
		const std::string Where = Name + " at " + std::to_string(static_cast<int>(X - T.Mouth)) + " m, side " + std::to_string(R.Pos.Y - Middle);
		Check(std::isfinite(X + R.Pos.Y + R.Pos.Z + R.Vel.X), "numbers are finite: " + Where);
		if (R.Tunnel == Index)
		{
			Out.bIn = true;
			if (X >= T.Mouth && X < T.Exit)
			{
				const double Up = R.Pos.Z - Slope::TunnelFloor(T, X);
				Check(A <= Slope::TunnelSpace(T, Up) + 0.02, "inside the walls: " + Where);
				Check(Up > -1e-6 && Up + Slope::TunnelTall <= Slope::TunnelRoof(T, A) + 0.02, "below the roof: " + Where);
				if (!R.bAir) Out.Wall = std::max(Out.Wall, Up);
				Out.Slowest = std::min(Out.Slowest, R.SpeedKmh());
			}
		}
		else if (Out.bIn && !Out.bOut)
		{
			Out.bOut = true;
			Left = X;
			Check(X > T.Exit, "out only at the exit: " + Where);
			Out.Pop = R.Pos.Z - Slope::Height(X, R.Pos.Y);
		}
		if (!Out.bIn && X > T.Mouth + 1 && X < T.Exit && A < 12)
		{
			Out.bOnTop = true;
			Check(R.Pos.Z > Slope::TunnelFloor(T, X) + Slope::TunnelRoof(T, std::min(A, T.Width / 2)) + 0.5, "on top of the roof: " + Where);
		}
		if (Out.bOut && bAir && !R.bAir && Out.Landing == 0) Out.Landing = X - Left;
		// The camera of SnowRiderPawn.cpp, with its largest soft movement.
		Look = (Look + (R.Vel.Unit() - Look) * (4 / 120.0)).Unit();
		Vec Eye = R.Pos - Look * 7.5 + Vec{0, 0.5 * ((Step / 40) % 2 ? 1 : -1), 2.8};
		Eye.Z = std::max(Eye.Z, Slope::GroundHeight(Eye.X < T.Exit ? R.Tunnel : -1, Eye.X, Eye.Y) + 0.9);
		Slope::HoldCamera(R.Tunnel, R.LastTunnel, Eye);
		if (Out.bIn && Eye.X > T.Mouth && Eye.X < T.Exit)
		{
			const double Side = std::abs(Eye.Y - Slope::TunnelMiddle(T, Eye.X)), Up = Eye.Z - Slope::TunnelFloor(T, Eye.X);
			Out.Closest = std::min({Out.Closest, Slope::TunnelSpace(T, Up) - Side, Slope::TunnelRoof(T, std::min(Side, T.Width / 2)) - Up, Up - Slope::TunnelRise(T, Eye.X, Side)});
		}
	}
	Out.R = R;
	return Out;
}

static Rider Start(const Slope::Tunnel& T, double Before, double Side, double Kmh, double Up = 0)
{
	Rider R;
	const double X = T.Mouth - Before, Y = Along(T, X) + Side;
	R.Pos = {X, Y, Slope::Height(X, Y) + Up};
	R.bAir = Up > 0;
	const double Lean = Along(T, X + 5) - Along(T, X);
	R.Vel = Vec{5, Lean, Slope::Height(X + 5, Y + Lean) - Slope::Height(X, Y)}.Unit() * (Kmh / 3.6);
	R.Heading = std::atan2(R.Vel.Y, R.Vel.X) / Rad;
	return R;
}

/** Tests all tunnels of the active course. */
static void TestCourse()
{
	{
		const Slope::Course& C = Slope::Active();
		const std::vector<VenueLayout::Item> Venue = VenueLayout::Make();
		std::vector<NatureLayout::Item> Nature = NatureLayout::Make();
		const std::vector<NatureLayout::Item> Rocks = NatureLayout::CourseRocks();
		Nature.insert(Nature.end(), Rocks.begin(), Rocks.end());
		for (int Index = 0; Index < static_cast<int>(C.Tunnels.size()); ++Index)
		{
			const Slope::Tunnel& T = C.Tunnels[static_cast<size_t>(Index)];
			std::printf("%s: %s, %.0f to %.0f m%s\n", C.Name, T.Name, T.Mouth, T.Exit, T.Reach > 0 ? ", main line" : "");
			const std::string Name = std::string(C.Name) + " " + std::to_string(Index);

			// Size and place.
			const double Long = T.Exit - T.Mouth;
			Check(Long >= 60 && Long <= 200 && T.Width >= 7 && T.Width <= 14 && T.High >= 5 && T.High <= 8 && T.Flare >= 0.05 && T.Flare <= 0.4, "a normal size: " + Name);
			Check(T.Mouth == std::floor(T.Mouth) && T.Exit == std::floor(T.Exit), "whole metres: " + Name);
			Check(T.Path.size() >= 2 && T.Path.front().X <= T.Mouth && T.Path.back().X >= T.Exit, "the path goes from the mouth to the exit: " + Name);
			Check(EndOf(T) > T.Exit + 60, "room to land after the exit: " + Name);
			for (int K = 0; K < Index; ++K)
			{
				// Two tunnels beside each other: snow stays between their caves and their cuts.
				const Slope::Tunnel& O = C.Tunnels[static_cast<size_t>(K)];
				for (double X = std::max(T.Mouth, O.Mouth) - Slope::TunnelCut; X < std::min(T.Exit, O.Exit) + 34; X += 2)
				{
					const auto Half = [X](const Slope::Tunnel& One) { return One.Width / 2 + One.Flare * std::clamp(One.Mouth - X, 0.0, Slope::TunnelCut); };
					Check(std::abs(Slope::TunnelMiddle(T, X) - Slope::TunnelMiddle(O, X)) > Half(T) + Half(O) + 3, "away from tunnel " + std::to_string(K) + " at " + std::to_string(X) + ": " + Name);
				}
			}
			for (const Slope::Ramp& R : C.Ramps)
			{
				const double Off = Slope::TunnelMiddle(T, std::clamp(R.X, T.Mouth, T.Exit)) - Slope::RampY(R);
				Check(R.Lip() < T.Mouth - 60 || R.X > T.Exit + 45 || std::abs(Off) > R.HalfWidth + Slope::RampFade + T.Width / 2 + 5, "away from ramps: " + Name);
				Check(T.Reach <= 0 || R.Lip() < T.Mouth - T.Before - 60 || R.X > T.Mouth || std::abs(Slope::RampY(R) - Slope::TunnelMiddle(T, R.X)) - R.HalfWidth > Slope::BarrierWay(T, R.X - 10, R.Y) + 6, "no ramp in front of the ice wall: " + Name);
			}
			for (const Slope::Rail& R : C.Rails)
				for (double X = R.X0; X <= R.X1; X += 2) Check(!Slope::NearTunnel(X, R.Y0 + (R.Y1 - R.Y0) * (X - R.X0) / (R.X1 - R.X0), -6), "away from rails: " + Name);
			for (const Slope::Grove& G : C.Groves)
				for (double X = std::max(G.X0, T.Mouth); X < std::min(G.X1, T.Exit); X += 2) Check(std::abs(Slope::Center(X) + G.Y - Slope::TunnelMiddle(T, X)) > G.HalfWidth + T.Width / 2 + 5, "away from groves: " + Name);
			// The snow on top never comes into the tunnel, and the way is soft and goes down.
			for (double X = T.Mouth; X <= T.Exit; X += 0.5)
			{
				const double Middle = Slope::TunnelMiddle(T, X), Floor = Slope::TunnelFloor(T, X);
				for (double A = -T.Width / 2; A <= T.Width / 2; A += 0.5)
					Check(Slope::Height(X, Middle + A) > Floor + Slope::TunnelRoof(T, A) + 0.8, "snow above the roof at " + std::to_string(X) + ": " + Name);
				Check(std::abs(Slope::TunnelMiddle(T, X + 5) - 2 * Middle + Slope::TunnelMiddle(T, X - 5)) < 0.35, "a gentle curve at " + std::to_string(X) + ": " + Name);
				if (X < T.Exit - 18) Check(Slope::TunnelFloor(T, X + 4) < Floor - 0.1, "the floor goes down at " + std::to_string(X) + ": " + Name);
			}
			for (double A = -5; A <= 5; ++A)
			{
				const double Y = Slope::TunnelMiddle(T, T.Exit) + A, Drop = Slope::TunnelFloor(T, T.Exit) - Slope::Height(T.Exit + 1, Slope::TunnelMiddle(T, T.Exit + 1) + A);
				Check(Drop > 0.4 && Drop < 7, "the exit is above the snow, " + std::to_string(Drop) + " m at side " + std::to_string(Y - Slope::TunnelMiddle(T, T.Exit)) + ": " + Name);
			}

			// The way through, with different speeds and players.
			const auto Steer = [&T](const Rider& R, double Side) {
				const double Ahead = R.Pos.X + 25, Way = Along(T, Ahead);
				return std::clamp((std::atan2(Way + Side - R.Pos.Y, 25.0) / Rad - R.Heading) / 12, -1.0, 1.0);
			};
			for (const double Kmh : {60.0, 120.0, 200.0})
			{
				const std::string Fast = Name + ", " + std::to_string(static_cast<int>(Kmh)) + " km/h";
				struct Player { const char* What; std::function<Controls(const Rider&)> Play; };
				const Player Players[] = {
					{"middle", [&](const Rider& R) { Controls X; X.Steer = Steer(R, 0); return X; }},
					{"wall to wall", [&](const Rider& R) { Controls X; X.Steer = R.Pos.X < T.Mouth || R.Pos.X > T.Exit ? Steer(R, 0) : std::sin(R.Time * 3) > 0 ? 1 : -1; return X; }},
					{"always left", [&](const Rider& R) { Controls X; X.Steer = R.Pos.X < T.Mouth - 5 || R.Pos.X > T.Exit ? Steer(R, 0) : -1; return X; }},
					{"always right", [&](const Rider& R) { Controls X; X.Steer = R.Pos.X < T.Mouth - 5 || R.Pos.X > T.Exit ? Steer(R, 0) : 1; return X; }},
					{"jumps", [&](const Rider& R) { Controls X; X.Steer = Steer(R, 0); X.bCrouch = !R.bAir && std::fmod(R.Time, 0.8) < 0.7; return X; }},
					{"no hands", [&](const Rider& R) { Controls X; if (R.Pos.X < T.Mouth - 5 || R.Pos.X > T.Exit) X.Steer = Steer(R, 0); return X; }}, // Only the walls guide.
				};
				for (const Player& P : Players)
				{
					const bool bPop = std::string(P.What) != "no hands" && std::string(P.What) != "jumps";
					const Trip Now = Ride(Index, Start(T, 60, 0, Kmh), Kmh, P.Play, Fast + ", " + P.What);
					const std::string Where = Fast + ", " + P.What;
					Check(Now.bIn && Now.bOut, "through the tunnel: " + Where);
					Check(Now.Crashes == 0, "no crash: " + Where);
					Check(Now.R.Pos.X >= EndOf(T), "arrives far below: " + Where);
					Check(Now.R.Tunnel < 0 && Now.R.Pos.Z >= Slope::Height(Now.R.Pos.X, Now.R.Pos.Y) - 1e-6, "on the snow after it: " + Where);
					Check(Now.Closest > 0.25, "the camera stays inside, " + std::to_string(Now.Closest) + " m: " + Where);
					if (bPop) Check(Now.Landing > 3 || Now.R.bAir, "pops out into the air: " + Where);
					// The same without help for the speed: nobody stops in a tunnel, also with the board against the wall.
					const Trip Free = Ride(Index, Start(T, 60, 0, Kmh), 0, P.Play, Where + ", free");
					Check(Free.bIn && Free.bOut && Free.Crashes == 0 && Free.Slowest > 35, "keeps moving, slowest " + std::to_string(Free.Slowest) + " km/h, crashes " + std::to_string(Free.Crashes) + " x " + std::to_string(Free.R.Pos.X) + ": " + Where);
					if (P.What == std::string("middle") || P.What == std::string("always left"))
						std::printf("  %3.0f km/h, %-11s: %.1f m above the snow at the exit, flies %.0f m, wall %.1f m, camera %.1f m from the ice; free: slowest %.0f km/h\n", Kmh, P.What, Now.Pop, Now.Landing, Now.Wall, Now.Closest, Free.Slowest);
				}
			}
			{
				// A rider who stops in the middle moves on without input.
				Rider R;
				const double X = (T.Mouth + T.Exit) / 2;
				R.Pos = {X, Slope::TunnelMiddle(T, X), Slope::TunnelFloor(T, X)};
				R.Vel = {0.1, 0, 0};
				R.Tunnel = R.LastTunnel = Index;
				const Trip Now = Ride(Index, R, 0, [&](const Rider& Free) { Controls Y; if (Free.Pos.X > T.Exit) Y.Steer = Steer(Free, 0); return Y; }, Name + " from a stop");
				Check(Now.bOut && Now.Crashes == 0 && Now.R.Pos.X >= EndOf(T), "moves on after a stop: " + Name);
			}

			// Beside and above it.
			const auto Straight = [&T](double Side) {
				return [&T, Side](const Rider& R) {
					Controls X;
					const double Ahead = R.Pos.X + 25, Way = Along(T, Ahead);
					X.Steer = std::clamp((std::atan2(Way + Side - R.Pos.Y, 25.0) / Rad - R.Heading) / 12, -1.0, 1.0);
					return X;
				};
			};
			for (const double Kmh : {60.0, 120.0, 200.0})
			{
				for (const Slope::Route& Line : C.Routes)
				{
					// The riders of the other routes stay outside. An ice wall leads all of them in.
					const double Gap = std::abs(Slope::Center(T.Mouth) + RouteSide(Line, T.Mouth) - Slope::TunnelMiddle(T, T.Mouth));
					if (T.Reach > 0 || std::string_view(Line.Name) == T.Name || Gap < 0.5) continue;
					const auto Follow = [&Line](const Rider& R) {
						Controls X;
						const double Ahead = R.Pos.X + 25;
						X.Steer = std::clamp((std::atan2(Slope::Center(Ahead) + RouteSide(Line, Ahead) - R.Pos.Y, 25.0) / Rad - R.Heading) / 12, -1.0, 1.0);
						return X;
					};
					const double X = T.Mouth - 60;
					const Trip Now = Ride(Index, Start(T, 60, Slope::Center(X) + RouteSide(Line, X) - Along(T, X), Kmh), 0, Follow, Name + " beside it");
					Check(!Now.bIn && Now.R.Pos.X >= EndOf(T), std::string("stays outside on the route ") + Line.Name + ", in " + std::to_string(Now.bIn) + " x " + std::to_string(Now.R.Pos.X) + ": " + Name);
				}
				const Trip Now = Ride(Index, Start(T, 20, 0, std::max(Kmh, 100.0), 24), 0, Straight(0), Name + " above it");
				Check(!Now.bIn && Now.bOnTop && Now.Crashes == 0 && Now.R.Pos.X >= EndOf(T), "a jump over the mouth lands on top: " + Name);
				if (T.Reach <= 0) continue;
				const double Edge = C.Lanes ? 45 : 200;
				for (double Side = std::max(-Edge, -T.Left + (C.Lanes ? -Edge : 3)); Side <= std::min(Edge, T.Reach + (C.Lanes ? Edge : -3)); Side += 3)
				{
					const double From = T.Before + 25;
					const double Off = Along(T, T.Mouth - From) + Side - Slope::Center(T.Mouth - From);
					if (C.Lanes ? Slope::LaneGap(*C.Lanes, T.Mouth - From, Off) > -2 : std::abs(Off) > 50) continue; // Not in a lane.
					const Trip Led = Ride(Index, Start(T, From, Side, Kmh), 0, [&](const Rider& R) {
						// Follows its lane to the start of the wall. Then only the wall leads.
						if (R.Pos.X >= T.Mouth - T.Before && R.Pos.X < T.Exit) return Controls{};
						return Straight(R.Pos.X < T.Exit && C.Lanes ? Slope::Center(R.Pos.X + 25) + Slope::NearStrand(*C.Lanes, R.Pos.X + 25, R.Pos.Y - Slope::Center(R.Pos.X)) - Along(T, R.Pos.X + 25) : 0)(R);
					}, Name + " along the ice wall");
					Check(Led.bIn && Led.bOut && Led.Crashes == 0 && Led.Slowest > 35, "the ice wall leads to the mouth from side " + std::to_string(Side) + " at " + std::to_string(Kmh) + " in " + std::to_string(Led.bIn) + " crashes " + std::to_string(Led.Crashes) + " x " + std::to_string(Led.R.Pos.X) + ": " + Name);
				}
			}
		}

		// Props. The builders keep 5 m more than this.
		int Close = 0;
		for (int X = 0; X < C.Length() / Slope::PropCell; ++X)
			for (int Y = -12; Y <= 12; ++Y)
			{
				const Slope::Prop P = Slope::GetProp(X, Y);
				Close += P.bExists && Slope::NearTunnel(P.X, P.Y - Slope::Center(P.X), 0);
			}
		Check(Close == 0, std::string("scenery away from the tunnels: ") + C.Name);
		for (const VenueLayout::Item& I : Venue)
		{
			const std::string_view Kind = I.Model;
			if (Kind == "lift_cable" || Kind == "lift_chair" || Kind.starts_with("jump_frame")) continue; // In the air, or a part of a ramp.
			Check(!Slope::NearTunnel(I.X, I.Y - Slope::Center(I.X), -5), std::string("venue away from the tunnels: ") + I.Model + " at " + std::to_string(I.X));
		}
		for (const NatureLayout::Item& I : Nature)
		{
			const NatureLayout::Turner Turn(I);
			bool bClose = false;
			for (const NatureLayout::Spot& S : I.Model->Shown)
			{
				const Vec P = Turn(S) + Vec{I.X, I.Y, I.Z};
				bClose |= P.Z > Slope::Height(P.X, P.Y) && Slope::NearTunnel(P.X, P.Y - Slope::Center(P.X), -5);
			}
			Check(!bClose, std::string("nature away from the tunnels: ") + I.Model->Model + " at " + std::to_string(I.X));
		}
	}
}

int main()
{
	int Tunnels = 0, Main = 0;
	for (int Course = 0; Course < static_cast<int>(Slope::All().size()); ++Course)
	{
		Slope::Select(Course);
		const Slope::Course& C = Slope::Active();
		Check(Course == 0 || !C.Tunnels.empty(), std::string("a tunnel on ") + C.Name);
		for (const Slope::Tunnel& T : C.Tunnels)
		{
			++Tunnels;
			Main += T.Reach > 0;
		}
		if (!C.Tunnels.empty()) TestCourse();
	}
	Check(Main > 0 && Main < Tunnels, "some tunnels are optional, and some are on the main line");

	// A trial: narrow tunnels beside each other, with the shortest possible data, on a course that has none.
	Slope::Select(0);
	Slope::Course& Trial = const_cast<Slope::Course&>(Slope::Active());
	const Slope::Course Before = Trial;
	Trial.Tunnels = {
		{.Name = "Trial A", .Mouth = 1130, .Exit = 1230, .Path = {{1130, -14}, {1230, -12}}, .Width = 7, .High = 5, .Flare = 0.1},
		{.Name = "Trial B", .Mouth = 1140, .Exit = 1220, .Path = {{1140, 8}, {1180, 11}, {1220, 9}}, .Width = 8.5, .High = 5.5, .Flare = 0.1},
		{.Name = "Trial C", .Mouth = 1125, .Exit = 1235, .Path = {{1125, 36}, {1180, 31}, {1235, 33}}, .Width = 10, .High = 6}};
	Slope::PlanTunnels(Trial);
	TestCourse();
	Trial = Before;

	Slope::Select(0);
	if (Failures) { std::printf("%d tunnel checks FAILED\n", Failures); return 1; }
	std::printf("All tunnel checks passed: %d tunnels, %d on a main line.\n", Tunnels, Main);
	return 0;
}
