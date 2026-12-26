#pragma once

// Ice tunnels below the snow: the places, the ground inside, and the walls. Plain C++ with no Unreal types.
// Course.h includes this file in its middle, so include Course.h and not this file. Units: metres.
//
// A tunnel follows the course: each X has one cross-section. A = distance from the middle of the tunnel, to one side.
//   open cut      ->   Mouth  ->  roof over the rider  ->  Exit (a small kicker, higher than the snow after it)
// The open cut in front of the mouth is a part of Slope::Height. From TunnelIn metres before the mouth, Rider::Tunnel is set:
// then TunnelGround() is the ground, and HoldInTunnel() keeps the rider between the walls and below the roof.
// A rider who is not in the cut stays on the snow on top. The snow over a tunnel is a long, low hill that ends with a drop.

namespace RiderSim
{
namespace Slope
{
	constexpr double TunnelCover = 1.3;  // Snow and ice above the roof.
	constexpr double TunnelCut = 34.0;   // Length of the open cut.
	constexpr double TunnelIn = 8.0;     // The last part of the cut has ice walls and no snow mesh.
	constexpr double TunnelRide = 0.85;  // Part of the curve that a board can climb: 58 degrees at the end.
	constexpr double TunnelTall = 1.9;   // A rider needs this height.

	/** Radius of the curve from the floor to the wall. */
	inline double TunnelRound(const Tunnel& T) { return std::min(3.4, 0.34 * T.Width); }

	/**
	 * The tunnels of each course: any number, one entry for each. To move a tunnel, change its entry. Nothing else has its place.
	 *   {.Name, .Mouth, .Exit, .Strand, .Width, .High}: follows a lane of CourseLanes.h.
	 *   {.Name, .Mouth, .Exit, .Path = {{X, metres to the right of the centre line}, ...}, .Width, .High}: has its own line.
	 * Mouth and exit are whole metres, because the snow mesh has cells of 1 m.
	 * Width 7 to 14 m, High 5 to 8 m, length 60 to 200 m. Course.h explains the other values, which can stay out:
	 *   .Flare: how fast the open cut in front of the mouth becomes wider. Use about 0.1 in a narrow lane.
	 *   .Left, .Reach, .Before: a wall of ice across the track, for a tunnel that all riders must take. Put it where all strands meet.
	 * Tests/TunnelTest.cpp examines each tunnel: free of ramps, rails and groves, enough snow above it, gentle curves, and rides through it.
	 */
	inline std::vector<Tunnel> MakeTunnels(const char* Course)
	{
		const std::string_view Name = Course;
		if (Name == "Larch Run") return {
			{.Name = "Root cellar", .Mouth = 1822, .Exit = 1930, .Strand = 0, .Width = 9.5, .High = 6.2, .Flare = 0.1}};
		if (Name == "Blue Hollow") return {
			{.Name = "Side pipe", .Mouth = 765, .Exit = 838, .Strand = 0, .Width = 9, .High = 5.8, .Flare = 0.1},
			{.Name = "Middle pipe", .Mouth = 1095, .Exit = 1170, .Strand = 2, .Width = 9, .High = 5.8, .Flare = 0.1},
			{.Name = "The blue gate", .Mouth = 1762, .Exit = 1834, .Strand = 1, .Width = 12.5, .High = 7, .Deep = 7.5, .Flare = 0.15, .Reach = 34, .Before = 58, .Left = 34}};
		if (Name == "Hammer Ridge") return {
			{.Name = "Tower pipe", .Mouth = 1538, .Exit = 1612, .Strand = 2, .Width = 9.5, .High = 6, .Flare = 0.1},
			{.Name = "Wind pipe", .Mouth = 2505, .Exit = 2615, .Strand = 0, .Width = 10, .High = 6.2, .Flare = 0.1}};
		if (Name == "Lantern Cirque") return {
			{.Name = "The first vault", .Mouth = 1155, .Exit = 1245, .Strand = 2, .Width = 9, .High = 5.8, .Flare = 0.1},
			{.Name = "The lantern hall", .Mouth = 2214, .Exit = 2290, .Strand = 1, .Width = 12.5, .High = 7, .Deep = 6, .Flare = 0.15, .Reach = 34, .Before = 58, .Left = 34},
			{.Name = "The side vault", .Mouth = 2392, .Exit = 2500, .Strand = 2, .Width = 9, .High = 5.8, .Flare = 0.1}};
		return {};
	}

	/** Lays each tunnel on its lane. An optional tunnel with its own line is one more route. */
	inline void AddTunnels(Course& C)
	{
		C.Tunnels = MakeTunnels(C.Name);
		for (Tunnel& T : C.Tunnels)
		{
			if (T.Strand >= 0 && C.Lanes)
			{
				// Also before and after the tunnel, so that the way in and the landing follow the lane.
				T.Path.clear();
				for (double X = T.Mouth - TunnelCut - 40; X <= T.Exit + 45; X += 4) T.Path.push_back({X, StrandAt(*C.Lanes, T.Strand, X).Off});
				continue;
			}
			if (T.Reach > 0) continue;
			const auto Main = [&C](double X) {
				const std::vector<Point>& P = C.Routes.front().Points;
				size_t I = 1;
				while (I + 1 < P.size() && P[I].X < X) ++I;
				return Point{X, P[I - 1].Y + (P[I].Y - P[I - 1].Y) * std::clamp((X - P[I - 1].X) / (P[I].X - P[I - 1].X), 0.0, 1.0)};
			};
			Route Line{T.Name, {Main(T.Mouth - 170), {T.Mouth - 60, T.Path.front().Y}}};
			Line.Points.insert(Line.Points.end(), T.Path.begin(), T.Path.end());
			Line.Points.push_back({T.Exit + 45, T.Path.back().Y});
			Line.Points.push_back(Main(T.Exit + 150));
			C.Routes.push_back(Line);
		}
	}

	/** A number from a table with 1 m steps, without corners. */
	inline double TunnelTable(const std::vector<double>& V, double At)
	{
		At = std::clamp(At, 1.0, static_cast<double>(V.size()) - 2.001);
		const size_t I = static_cast<size_t>(At);
		const double T = At - static_cast<double>(I), A = V[I - 1], B = V[I], C = V[I + 1], D = V[I + 2];
		return B + 0.5 * T * (C - A + T * (2 * A - 5 * B + 4 * C - D + T * (3 * (B - C) + D - A)));
	}

	inline double TunnelMiddle(const Tunnel& T, double X) { return TunnelTable(T.Middle, X - T.First); }
	inline double TunnelFloor(const Tunnel& T, double X) { return TunnelTable(T.Floor, X - T.First); }
	inline double TunnelFlat(const Tunnel& T) { return T.Width / 2 - TunnelRound(T); } // Half of the flat floor.

	/** Height of the floor and wall above the middle of the floor. Before the mouth the walls open. */
	inline double TunnelRise(const Tunnel& T, double X, double A)
	{
		const double Before = std::max(0.0, T.Mouth - X), Steep = 3.0 - 2.2 * Smooth((Before - 2) / 26);
		const double Out = std::abs(A) - TunnelFlat(T) - T.Flare * Before, Side = Steep / std::hypot(1.0, Steep) * TunnelRound(T);
		if (Out <= 0) return 0;
		return TunnelRound(T) - std::sqrt(TunnelRound(T) * TunnelRound(T) - std::min(Out, Side) * std::min(Out, Side)) + std::max(0.0, Out - Side) * Steep;
	}

	/** Half of the width that a board can use. */
	inline double TunnelWay(const Tunnel& T, double X) { return TunnelFlat(T) + T.Flare * std::max(0.0, T.Mouth - X) + TunnelRide * TunnelRound(T); }

	/** Height of the roof above the floor. */
	inline double TunnelRoof(const Tunnel& T, double A)
	{
		const double Part = 2 * A / T.Width;
		return TunnelRound(T) + (T.High - TunnelRound(T)) * std::sqrt(std::max(0.0, 1 - Part * Part));
	}

	/** Half of the free width at a height above the floor. */
	inline double TunnelSpace(const Tunnel& T, double Up)
	{
		if (Up < TunnelRound(T)) return TunnelFlat(T) + std::sqrt(std::max(0.0, TunnelRound(T) * TunnelRound(T) - (TunnelRound(T) - Up) * (TunnelRound(T) - Up)));
		const double Part = std::min(1.0, (Up - TunnelRound(T)) / (T.High - TunnelRound(T)));
		return T.Width / 2 * std::sqrt(1 - Part * Part);
	}

	/** Calculates the line and the floor of each tunnel. The floor follows the hill, but not its small shapes. */
	inline void PlanTunnels(Course& C)
	{
		for (Tunnel& T : C.Tunnels)
		{
			T.First = T.Mouth - TunnelCut - 6;
			const int Count = static_cast<int>(T.Exit - T.First) + 12, Extra = 30;
			const auto Soft = [Count](const std::vector<double>& In, double Size) {
				std::vector<double> Out;
				for (int I = 0; I < Count; ++I)
				{
					double Sum = 0, Weight = 0;
					for (int K = -Extra; K <= Extra; ++K)
					{
						const double W = std::exp(-0.5 * K * K / (Size * Size));
						Sum += W * In[static_cast<size_t>(I + K + Extra)];
						Weight += W;
					}
					Out.push_back(Sum / Weight);
				}
				return Out;
			};
			std::vector<double> Middle, Ground, Deep;
			const double Long = T.Exit - T.Mouth;
			for (int I = -Extra; I < Count + Extra; ++I)
			{
				const double X = T.First + I;
				size_t K = 1;
				while (K + 1 < T.Path.size() && T.Path[K].X < X) ++K;
				const Point &A = T.Path[K - 1], &B = T.Path[K];
				const double Y = CenterOf(*C.Land, Spline((X - Terrain::X0) / Terrain::Cell, C.Land->Rows)) + A.Y + (B.Y - A.Y) * std::clamp((X - A.X) / (B.X - A.X), 0.0, 1.0);
				Middle.push_back(Y);
				Ground.push_back(LandHeight(C.Land.get(), X, Y));
				// Depth below the snow: down through the cut, level with the hill, and up to the snow at the exit.
				const double Down = -1.2 + 5.2 * Smooth((X - T.Mouth + TunnelCut) / TunnelCut), Rest = std::min(45.0, 0.45 * Long);
				const double In = X < T.Mouth ? Down : 4 + ((T.Deep > 0 ? T.Deep : T.High + 2) - 4) * Smooth((X - T.Mouth) / Rest);
				Deep.push_back(In * (1 - Smooth((X - T.Exit + std::min(62.0, 0.55 * Long)) / std::min(62.0, 0.55 * Long))));
			}
			T.Middle = Soft(Middle, 7);
			T.Floor = Soft(Ground, 7);
			const std::vector<double> Below = Soft(Deep, 4);
			for (int I = 0; I < Count; ++I)
			{
				const double Kick = std::max(0.0, T.First + I - T.Exit + 16) / 16;
				T.Floor[static_cast<size_t>(I)] += T.Kick * std::min(Kick * Kick, 1 + 2 * (Kick - 1)) - Below[static_cast<size_t>(I)];
			}
		}
	}

	inline double SoftMax(double A, double B, double Size)
	{
		const double Near = std::max(0.0, Size - std::abs(A - B));
		return std::max(A, B) + Near * Near / (4 * Size);
	}

	/** Height of the snow on top of a tunnel, without the open cut. Land = the snow without the tunnel. */
	inline double TunnelHill(const Tunnel& T, double X, double A, double Land)
	{
		const double Before = std::max(0.0, T.Mouth - X) / TunnelCut, Out = std::max(0.0, std::abs(A) - T.Width / 2 - 0.8);
		const double Side = Out < 6 ? Out * Out / 12 : Out - 3;
		return SoftMax(Land, TunnelFloor(T, X) + T.High + TunnelCover - Side - 13 * Before * std::sqrt(Before), 2.5);
	}

	/** The snow in front of the exit is never higher than the exit, also on the side of a valley. */
	inline double TunnelBed(const Tunnel& T, double X, double A, double Land)
	{
		const double After = X - T.Exit;
		if (After < 0 || After > 34 || std::abs(A) > T.Width + 5) return Land;
		const double Over = SoftMax(0, Land - (TunnelFloor(T, T.Exit) - 1.5 - 0.42 * After), 1.0);
		return Land - Over * (1 - Smooth((After - 6) / 28)) * (1 - Smooth((std::abs(A) - T.Width / 2) / (T.Width / 2 + 5)));
	}

	/** The snow with the hills and open cuts of all tunnels. Land = the snow without them. */
	inline double TunnelSnow(const Course& C, double X, double Y, double Land)
	{
		for (const Tunnel& T : C.Tunnels)
		{
			if (X <= T.First + 1 || X >= T.Exit + 34) continue;
			const double A = Y - TunnelMiddle(T, std::min(X, T.Exit));
			if (std::abs(A) > 45) continue;
			Land = TunnelBed(T, X, A, Land);
			if (X >= T.Exit + DropLength) continue;
			const double Hill = TunnelHill(T, X, A, Land);
			if (X >= T.Mouth)
			{
				Land = X > T.Exit ? Land + (Hill - Land) * (1 - (X - T.Exit) / DropLength) : Hill;
				continue;
			}
			// The cut ends softly at its start, and it does not go far into a high bank.
			const double Far = std::max(0.0, std::abs(A) - 15), Start = std::max(0.0, T.Mouth - 28 - X) / 11;
			Land = -SoftMax(-Hill, -TunnelFloor(T, X) - TunnelRise(T, X, A) - 0.1 * Far * Far - 25 * Start * Start * Start, 0.8);
		}
		return Land;
	}

	/** Distance from the middle to the upper edge of the open cut, on one side (1 = right, -1 = left). */
	inline double TunnelRim(const Tunnel& T, double X, double Side)
	{
		const double Middle = TunnelMiddle(T, X), Floor = TunnelFloor(T, X);
		double Low = TunnelWay(T, X) - 1, High = 40;
		for (int K = 0; K < 24; ++K)
		{
			const double A = (Low + High) / 2;
			(Floor + TunnelRise(T, X, A) < TunnelHill(T, X, Side * A, BaseHeight(X, Middle + Side * A)) ? Low : High) = A;
		}
		return Low;
	}

	/** True where the snow mesh has a hole: in the last part of the open cut, and in the face at the exit. */
	inline bool IsTunnelHole(double X, double Y)
	{
		for (const Tunnel& T : Active().Tunnels)
		{
			const bool bMouth = X > T.Mouth - TunnelIn && X < T.Mouth;
			if (!bMouth && !(X > T.Exit && X < T.Exit + DropLength)) continue;
			const double A = Y - TunnelMiddle(T, X);
			if (std::abs(A) > 45) continue;
			const double Land = TunnelBed(T, X, A, BaseHeight(X, Y)), Hill = TunnelHill(T, X, A, Land);
			if (bMouth ? TunnelFloor(T, X) + TunnelRise(T, X, A) < Hill - 0.2 : Hill - Land > 0.35) return true;
		}
		return false;
	}

	/** Moves X away from the two edges where the snow has a step, for the light on the snow. */
	inline double TunnelLightX(double X, double Y)
	{
		for (const Tunnel& T : Active().Tunnels)
		{
			if (std::abs(Y - TunnelMiddle(T, X)) > 45) continue;
			if (std::abs(X - T.Mouth) < 0.3) return T.Mouth + (X < T.Mouth ? -0.3 : 0.3);
			if (X > T.Exit - 0.3 && X <= T.Exit + 0.5) return T.Exit - 0.3;
			if (X > T.Exit + 0.5 && X < T.Exit + DropLength + 0.3) return T.Exit + DropLength + 0.3;
		}
		return X;
	}

	inline const Tunnel& ActiveTunnel(int Index) { return Active().Tunnels[static_cast<size_t>(Index)]; }

	/** The ground of a rider. Index = the tunnel of the rider, or -1 on the snow. */
	inline double GroundHeight(int Index, double X, double Y)
	{
		if (Index < 0) return Height(X, Y);
		const Tunnel& T = ActiveTunnel(Index);
		return X < T.Exit ? TunnelFloor(T, X) + TunnelRise(T, X, Y - TunnelMiddle(T, X)) : TunnelBed(T, X, Y - TunnelMiddle(T, T.Exit), BaseHeight(X, Y));
	}

	inline Vec GroundNormal(int Index, double X, double Y)
	{
		if (Index < 0) return Normal(X, Y);
		constexpr double E = 0.25;
		// Never measures across the step at the exit.
		const double Exit = ActiveTunnel(Index).Exit;
		X = X < Exit ? std::min(X, Exit - E - 0.01) : std::max(X, Exit + E);
		return Vec{(GroundHeight(Index, X - E, Y) - GroundHeight(Index, X + E, Y)) / (2 * E),
			(GroundHeight(Index, X, Y - E) - GroundHeight(Index, X, Y + E)) / (2 * E), 1.0}.Unit();
	}

	/** The tunnel after a small step from Old to Now. Only a rider in the open cut goes in. A rider above it stays outside. */
	inline int NextTunnel(int Index, const Vec& Old, const Vec& Now)
	{
		const std::vector<Tunnel>& List = Active().Tunnels;
		if (Index >= 0) return Now.X > List[static_cast<size_t>(Index)].Exit + DropLength + 0.3 ? -1 : Index;
		for (size_t K = 0; K < List.size(); ++K)
		{
			const Tunnel& T = List[K];
			if (Now.X < T.Mouth - TunnelIn || Old.X >= T.Mouth) continue;
			// Looks at the place in the cut, or at the mouth if this step goes through it.
			const double X = std::min(Now.X, T.Mouth - 0.01), Y = Now.Y - TunnelMiddle(T, Now.X) + TunnelMiddle(T, X), A = Y - TunnelMiddle(T, X);
			if (std::abs(A) > 20) continue;
			const double Hill = TunnelHill(T, X, A, BaseHeight(X, Y)), Floor = TunnelFloor(T, X);
			if (Floor + TunnelRise(T, X, A) > Hill - 0.3) continue;
			const double Roof = Now.X < T.Mouth ? Floor + T.High - TunnelTall + 0.5 * (T.Mouth - X) : Hill - 0.3;
			if (Now.Z < Roof) return static_cast<int>(K);
		}
		return -1;
	}

	/** What the walls did in one step. Way = direction along the wall, in degrees. */
	struct TunnelTouch { bool bWall = false, bRoof = false; double Into = 0, Way = 0; };

	/** Keeps a place between the walls and below the roof, and turns the speed along them. */
	inline TunnelTouch HoldInTunnel(int Index, Vec& Pos, Vec& Vel, double Dt)
	{
		TunnelTouch Out;
		if (Index < 0) return Out;
		const Tunnel& T = ActiveTunnel(Index);
		if (Pos.X >= T.Exit) return Out;
		const double Before = std::max(0.0, T.Mouth - Pos.X), Floor = TunnelFloor(T, Pos.X);
		const double A = Pos.Y - TunnelMiddle(T, Pos.X), Side = A < 0 ? -1 : 1, Up = Pos.Z - Floor;
		// On the floor the curve ends the way. In the air the wall and the roof do, for the feet and for the head.
		double Way = TunnelWay(T, Pos.X);
		if (Before <= 0 && Up > TunnelRise(T, Pos.X, Way)) Way = std::max(2.0, std::min(TunnelSpace(T, Up), TunnelSpace(T, Up + TunnelTall - 0.2)) - 0.35);
		const double Over = std::abs(A) - Way;
		if (Over > 0)
		{
			// In the open cut the walls push softly, because the rider can come from the side.
			Pos.Y -= Side * Over * (Before > 0 ? 1 - std::exp(-(4 + 30 * Smooth(1 - Before / TunnelIn)) * Dt) : 1);
			const double Lean = TunnelMiddle(T, Pos.X + 0.5) - TunnelMiddle(T, Pos.X - 0.5) - Side * (Before > 0 ? T.Flare : 0);
			const Vec Wall = Vec{-Lean * Side, Side, 0}.Unit(); // Points out of the tunnel.
			Out.Into = std::max(0.0, Vel.Dot(Wall));
			Vel = Vel - Wall * (Out.Into * 1.08);
			Out.bWall = true;
			Out.Way = std::atan2(Lean, 1.0) / Rad;
		}
		const double Free = TunnelRoof(T, std::min(std::abs(Pos.Y - TunnelMiddle(T, Pos.X)), T.Width / 2)) - TunnelTall + 0.5 * Before;
		if (Up > Free)
		{
			Pos.Z = Floor + Free;
			Vel.Z = std::min(Vel.Z, (TunnelFloor(T, Pos.X + 0.5) - TunnelFloor(T, Pos.X - 0.5)) * Vel.X);
			Out.bRoof = true;
		}
		return Out;
	}

	/** The curve of the wall turns the board along the tunnel. Returns the new heading in degrees. The floor changes nothing. */
	inline double TurnAtWall(int Index, const Vec& Pos, double Heading, double Dt)
	{
		const Tunnel& T = ActiveTunnel(Index);
		if (Pos.X >= T.Exit || Pos.X < T.Mouth - TunnelIn) return Heading;
		const double A = Pos.Y - TunnelMiddle(T, Pos.X), Side = A < 0 ? -1 : 1, Flat = TunnelWay(T, Pos.X) - TunnelRide * TunnelRound(T);
		const double Part = std::clamp((std::abs(A) - Flat) / (TunnelRide * TunnelRound(T)), 0.0, 1.0);
		if (Part <= 0) return Heading;
		const double Along = std::atan2(TunnelMiddle(T, Pos.X + 0.5) - TunnelMiddle(T, Pos.X - 0.5), 1.0) / Rad;
		const double Over = Side * (Heading - Along) - (4 + 50 * (1 - Part) * (1 - Part));
		return Over > 0 ? Heading - Side * Over * (1 - std::exp(-25 * Dt)) : Heading;
	}

	// ---- The ice wall of a tunnel that is a part of the main line

	/** The open way in front of the ice wall, from the middle to one side: wide at its start, and as wide as the tunnel at the mouth. */
	inline double BarrierWay(const Tunnel& T, double X, double Side)
	{
		const double Before = std::max(TunnelIn, T.Mouth - X), Cut = TunnelCut - 6;
		// In the open cut the riders stay off its steep sides. Before it, the wall turns them more and more.
		const double Near = TunnelFlat(T) + T.Flare * Before + 2;
		if (Before <= Cut) return Near;
		const double Rest = (Side < 0 ? T.Left : T.Reach) - TunnelFlat(T) - T.Flare * T.Before - 2;
		return Near + Rest * std::pow((Before - Cut) / (T.Before - Cut), 1.4);
	}

	/** Height of the ice wall above the snow. */
	inline double BarrierHigh(const Tunnel& T, double X) { return 9.0 - 2.5 * std::clamp((T.Mouth - X) / T.Before, 0.0, 1.0); }

	/** The wall turns a rider to the mouth. A rider who flies over it, or who is behind it, stays free. */
	inline TunnelTouch HoldAtBarrier(int Index, const Vec& Old, Vec& Pos, Vec& Vel)
	{
		TunnelTouch Out;
		if (Index >= 0) return Out;
		for (const Tunnel& T : Active().Tunnels)
		{
			if (T.Reach <= 0 || Pos.X <= T.Mouth - T.Before || Pos.X >= T.Mouth) continue;
			const double A = Pos.Y - TunnelMiddle(T, Pos.X), Side = A < 0 ? -1 : 1, Way = BarrierWay(T, Pos.X, Side);
			if (std::abs(A) <= Way || std::abs(Old.Y - TunnelMiddle(T, Old.X)) > BarrierWay(T, Old.X, Side) + 0.2) continue;
			if (Pos.Z > Height(Pos.X, Pos.Y) + BarrierHigh(T, Pos.X)) continue;
			const double Lean = TunnelMiddle(T, Pos.X + 0.5) - TunnelMiddle(T, Pos.X - 0.5) + Side * (BarrierWay(T, Pos.X + 0.5, Side) - BarrierWay(T, Pos.X - 0.5, Side));
			const Vec Wall = Vec{-Lean * Side, Side, 0}.Unit();
			Pos.Y -= Side * (std::abs(A) - Way);
			Out.Into = std::max(0.0, Vel.Dot(Wall));
			// The rider keeps most of the speed: a guide, not a crash.
			const double Speed = Vel.Size();
			Vel = Vel - Wall * (Out.Into * 1.05);
			Vel = Vel * (std::max(1.0, Speed - 0.4 * Out.Into) / std::max(1.0, Vel.Size()));
			Vel.Z = std::min(Vel.Z, 1.0); // No jump from the wall.
			Out.bWall = true;
			Out.Way = std::atan2(Lean, 1.0) / Rad;
		}
		return Out;
	}

	/** Half of the width that must stay free of props around a tunnel. */
	inline double TunnelRoom(const Tunnel& T, double X) { return T.Width / 2 + 4.5 + (X < T.Mouth ? T.Flare * std::min(T.Mouth - X, TunnelCut) : X > T.Exit ? 4.0 : 2.5); }

	/** True near a tunnel: on the way to the mouth, on its hill, in front of its ice wall, and where riders land. More = extra distance. */
	inline bool NearTunnel(double X, double Off, double More)
	{
		for (const Tunnel& T : Active().Tunnels)
		{
			const double A = std::abs(Center(X) + Off - TunnelMiddle(T, X));
			if (X > T.Mouth - 90 - More && X < T.Exit + 95 + More && A < TunnelRoom(T, X) + More) return true;
			if (T.Reach > 0 && X > T.Mouth - T.Before - 12 - More && X < T.Mouth + 14 + More && Center(X) + Off - TunnelMiddle(T, X) < T.Reach + 9 + More && Center(X) + Off - TunnelMiddle(T, X) > -T.Left - 9 - More) return true;
		}
		return false;
	}

	/** True if a camera at X belongs into the tunnel of its rider, or into the one that the rider has just left. */
	inline bool CameraInTunnel(int Index, int Last, double X)
	{
		if (Index < 0 && Last < 0) return false;
		const Tunnel& T = ActiveTunnel(Index >= 0 ? Index : Last);
		return X < T.Exit + DropLength && X >= T.Mouth - TunnelIn - (Index >= 0 ? 6 : 0) && (Index >= 0 || X >= T.Mouth);
	}

	/** Keeps the camera in the same tunnel as the rider, away from the walls and the roof. Last = the last tunnel of the rider. */
	inline void HoldCamera(int Index, int Last, Vec& Eye)
	{
		if (!CameraInTunnel(Index, Last, Eye.X)) return;
		const Tunnel& T = ActiveTunnel(Index >= 0 ? Index : Last);
		const double X = std::min(Eye.X, T.Exit), Before = std::max(0.0, T.Mouth - X), Floor = TunnelFloor(T, X), Middle = TunnelMiddle(T, X);
		const double Most = T.High - 1.1 + 0.6 * Before;
		Eye.Z = Floor + std::clamp(Eye.Z - Floor, 0.9, Most);
		if (Before <= 0)
		{
			const double Way = std::max(1.0, TunnelSpace(T, Eye.Z - Floor) - 0.9);
			Eye.Y = Middle + std::clamp(Eye.Y - Middle, -Way, Way);
		}
		else Eye.Y = Middle + std::clamp(Eye.Y - Middle, -TunnelWay(T, X), TunnelWay(T, X));
		Eye.Z = std::max(Eye.Z, Floor + TunnelRise(T, X, Eye.Y - Middle) + 0.7);
	}
}
}
