// Tests the ice tunnels: riders go in, ride through and come out. The camera and all props too.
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

struct Trip
{
	Rider R;
	bool bIn = false, bOut = false, bOnTop = false;
	double Slowest = 1e9, Pop = 0, Landing = 0, Closest = 1e9, Wall = 0; // Closest = the camera to the ice. Wall = highest place on the wall.
};

/** Rides from the place of R to 200 m after the exit. Kmh > 0 keeps this speed as long as the rider is in the tunnel. */
static Trip Ride(int Index, Rider R, double Kmh, const std::function<Controls(const Rider&)>& Play, const std::string& Name)
{
	const Slope::Tunnel& T = Slope::Active().Tunnels[static_cast<size_t>(Index)];
	Trip Out;
	Vec Look = R.Vel.Unit();
	double Left = -1;
	for (int Step = 0; Step < 120 * 90 && R.Pos.X < T.Exit + 200; ++Step)
	{
		const bool bAir = R.bAir;
		R.Step(Play(R), 1 / 120.0);
		if (Kmh > 0 && R.Pos.X < T.Exit) R.Vel = R.Vel * (Kmh / 3.6 / std::max(1.0, R.Vel.Size()));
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
	const double X = T.Mouth - Before, Y = Slope::TunnelMiddle(T, X) + Side;
	R.Pos = {X, Y, Slope::Height(X, Y) + Up};
	R.bAir = Up > 0;
	const double Lean = Slope::Center(X + 5) - Slope::Center(X);
	R.Vel = Vec{5, Lean, Slope::Height(X + 5, Y + Lean) - Slope::Height(X, Y)}.Unit() * (Kmh / 3.6);
	R.Heading = std::atan2(R.Vel.Y, R.Vel.X) / Rad;
	return R;
}

int main()
{
	int Tunnels = 0, Main = 0;
	for (int Course = 0; Course < static_cast<int>(Slope::All().size()); ++Course)
	{
		Slope::Select(Course);
		const Slope::Course& C = Slope::Active();
		Check(Course == 0 || !C.Tunnels.empty(), std::string("a tunnel on ") + C.Name);
		if (C.Tunnels.empty()) continue;
		const std::vector<VenueLayout::Item> Venue = VenueLayout::Make();
		std::vector<NatureLayout::Item> Nature = NatureLayout::Make();
		const std::vector<NatureLayout::Item> Rocks = NatureLayout::CourseRocks();
		Nature.insert(Nature.end(), Rocks.begin(), Rocks.end());
		for (int Index = 0; Index < static_cast<int>(C.Tunnels.size()); ++Index)
		{
			const Slope::Tunnel& T = C.Tunnels[static_cast<size_t>(Index)];
			++Tunnels;
			Main += T.Reach > 0;
			std::printf("%s: %s, %.0f to %.0f m%s\n", C.Name, T.Name, T.Mouth, T.Exit, T.Reach > 0 ? ", main line" : "");
			const std::string Name = std::string(C.Name) + " " + std::to_string(Index);

			// Size and place.
			const double Long = T.Exit - T.Mouth;
			Check(Long >= 60 && Long <= 200 && T.Width >= 9 && T.Width <= 14 && T.High >= 6 && T.High <= 8, "a normal size: " + Name);
			Check(T.Mouth == std::floor(T.Mouth) && T.Exit == std::floor(T.Exit), "whole metres: " + Name);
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
				const double Ahead = R.Pos.X + 25, Way = Ahead < T.Exit ? Slope::TunnelMiddle(T, Ahead) : Slope::TunnelMiddle(T, T.Exit) + Slope::Center(Ahead) - Slope::Center(T.Exit);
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
					{"no hands", [](const Rider&) { return Controls{}; }},
				};
				for (const Player& P : Players)
				{
					const bool bPop = std::string(P.What) != "no hands" && std::string(P.What) != "jumps";
					const Trip Now = Ride(Index, Start(T, 60, 0, Kmh), Kmh, P.Play, Fast + ", " + P.What);
					const std::string Where = Fast + ", " + P.What;
					Check(Now.bIn && Now.bOut, "through the tunnel: " + Where);
					Check(Now.R.Crashes == 0, "no crash: " + Where);
					Check(Now.R.Pos.X >= T.Exit + 200, "arrives far below: " + Where);
					Check(Now.R.Tunnel < 0 && Now.R.Pos.Z >= Slope::Height(Now.R.Pos.X, Now.R.Pos.Y) - 1e-6, "on the snow after it: " + Where);
					Check(Now.Closest > 0.25, "the camera stays inside, " + std::to_string(Now.Closest) + " m: " + Where);
					if (bPop) Check(Now.Landing > 3, "pops out into the air: " + Where);
					// The same without help for the speed: nobody stops in a tunnel, also with the board against the wall.
					const Trip Free = Ride(Index, Start(T, 60, 0, Kmh), 0, P.Play, Where + ", free");
					Check(Free.bIn && Free.bOut && Free.R.Crashes == 0 && Free.Slowest > 35, "keeps moving, slowest " + std::to_string(Free.Slowest) + " km/h: " + Where);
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
				const Trip Now = Ride(Index, R, 0, [](const Rider&) { return Controls{}; }, Name + " from a stop");
				Check(Now.bOut && Now.R.Crashes == 0 && Now.R.Pos.X > T.Exit + 100, "moves on after a stop: " + Name);
			}

			// Beside and above it.
			const auto Straight = [&T](double Side) {
				return [&T, Side](const Rider& R) {
					Controls X;
					const double Ahead = R.Pos.X + 25, Way = Ahead < T.Exit ? Slope::TunnelMiddle(T, Ahead) : Slope::TunnelMiddle(T, T.Exit) + Slope::Center(Ahead) - Slope::Center(T.Exit);
					X.Steer = std::clamp((std::atan2(Way + Side - R.Pos.Y, 25.0) / Rad - R.Heading) / 12, -1.0, 1.0);
					return X;
				};
			};
			for (const double Kmh : {60.0, 120.0, 200.0})
			{
				for (const double Side : {-28.0, -15.0, 15.0, 28.0})
				{
					if (T.Reach > 0) break; // Its ice wall leads all riders in.
					if (std::abs(T.Path.front().Y + Side) > 45) continue; // The steep side of the valley.
					const Trip Now = Ride(Index, Start(T, 60, Side, Kmh), 0, Straight(Side), Name + " beside it");
					Check(!Now.bIn && Now.R.Crashes == 0 && Now.R.Pos.X >= T.Exit + 200, "stays outside at side " + std::to_string(Side) + " in " + std::to_string(Now.bIn) + " crashes " + std::to_string(Now.R.Crashes) + " x " + std::to_string(Now.R.Pos.X) + ": " + Name);
				}
				const Trip Now = Ride(Index, Start(T, 20, 0, std::max(Kmh, 100.0), 24), 0, Straight(0), Name + " above it");
				Check(!Now.bIn && Now.bOnTop && Now.R.Crashes == 0 && Now.R.Pos.X >= T.Exit + 200, "a jump over the mouth lands on top: " + Name);
				if (T.Reach <= 0) continue;
				for (double Side = -T.Left + 3; Side <= T.Reach - 3; Side += 6)
				{
					const double From = T.Before + 25;
					if (std::abs(Slope::TunnelMiddle(T, T.Mouth - From) + Side - Slope::Center(T.Mouth - From)) > 50) continue;
					const Trip Led = Ride(Index, Start(T, From, Side, Kmh), 0, [&](const Rider& R) { return R.Pos.X < T.Exit ? Controls{} : Straight(0)(R); }, Name + " along the ice wall");
					Check(Led.bIn && Led.bOut && Led.R.Crashes == 0 && Led.Slowest > 35, "the ice wall leads to the mouth from side " + std::to_string(Side) + " at " + std::to_string(Kmh) + " in " + std::to_string(Led.bIn) + " crashes " + std::to_string(Led.R.Crashes) + " x " + std::to_string(Led.R.Pos.X) + ": " + Name);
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
	Check(Main >= 2, "two tunnels on a main line");
	Slope::Select(0);
	if (Failures) { std::printf("%d tunnel checks FAILED\n", Failures); return 1; }
	std::printf("All tunnel checks passed: %d tunnels, %d on a main line.\n", Tunnels, Main);
	return 0;
}
