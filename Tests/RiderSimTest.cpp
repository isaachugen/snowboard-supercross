#include "../Source/SnowboardSupercross/SnowRibbon.h"
#include "../Source/SnowboardSupercross/RiderSim.h"
#include "../Source/SnowboardSupercross/SnowTrack.h"

#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <tuple>
#include <vector>

using namespace RiderSim;

static int Failures = 0;
#define CHECK(X) do { if (!(X)) { ++Failures; std::printf("FAIL line %d: %s\n", __LINE__, #X); } } while (0)

struct Result { Rider R; double MaxKmh = 0; std::vector<double> Airs, Falls; };

static Result Run(const std::function<Controls(const Rider&)>& Play, double Hz = 120, double Limit = 200, double JumpMax = Tuning().JumpMax)
{
	Result Out;
	Out.R.T.JumpMax = JumpMax;
	bool bWasAir = false;
	while (!Out.R.bFinished && Out.R.Time < Limit)
	{
		const int Before = Out.R.Crashes;
		Out.R.Step(Play(Out.R), 1.0 / Hz);
		if (Out.R.Crashes > Before) Out.Falls.push_back(Out.R.Pos.X);
		Out.MaxKmh = std::max(Out.MaxKmh, Out.R.SpeedKmh());
		if (bWasAir && !Out.R.bAir && Out.R.LastAirTime > 1) Out.Airs.push_back(Out.R.LastAirTime);
		bWasAir = Out.R.bAir;
		CHECK(std::isfinite(Out.R.Pos.X + Out.R.Pos.Z + Out.R.Vel.X));
		CHECK(Out.R.Pos.Z >= Out.R.Ground(Out.R.Pos.X, Out.R.Pos.Y) - 1e-6 || Out.R.bFinished);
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
	if (!X.Falls.empty()) std::printf("  falls at:");
	for (double F : X.Falls) std::printf(" %.0f", F);
	std::printf("\n");
}

/** Side of a route at X. Outside the route, the rider uses the main line. */
static double RouteSide(const Slope::Route& Line, double X)
{
	const auto& P = Line.Points;
	if (X < P.front().X || X > P.back().X)
	{
		const Slope::Route& Main = Slope::Active().Routes[0];
		return &Main == &Line ? (X < P.front().X ? P.front().Y : P.back().Y) : RouteSide(Main, X);
	}
	size_t I = 1;
	while (P[I].X < X) ++I;
	return P[I - 1].Y + (P[I].Y - P[I - 1].Y) * (X - P[I - 1].X) / (P[I].X - P[I - 1].X);
}

/** Side of one of the many ways down. Way decides which strand the rider takes at each meeting. */
static double WaySide(unsigned Way, double X)
{
	const Slope::Course& C = Slope::Active();
	if (!C.Lanes) return Way % 5 * 12.0 - 24.0;
	int Now = 1;
	bool bApart = true;
	for (const Slope::LaneNode& N : C.Lanes->Nodes)
	{
		if (N.X > X) break;
		if (N.Kind == Slope::Meet::None) { bApart = true; continue; }
		if (!bApart && N.Kind == Slope::Meet::All && N.X < 200) continue;
		const int From = N.Kind == Slope::Meet::Right ? 1 : 0, To = N.Kind == Slope::Meet::Left ? 1 : 2;
		Way = Way * 1103515245u + 12345u;
		if (Now >= From && Now <= To) Now = From + static_cast<int>((Way >> 16) % static_cast<unsigned>(To - From + 1));
	}
	return Slope::StrandAt(*C.Lanes, Now, X).Off;
}

/** The rules of the narrow courses. */
static void CheckLanes()
{
	const Slope::Course& C = Slope::Active();
	if (!C.Lanes) return;
	const Slope::LanePlan& P = *C.Lanes;
	CHECK(Slope::CountWays(P) >= 50);
	double Two = 0, Three = 0, All = 0, Widest = 0;
	for (double X = 150; X < C.Finish - 200; X += 2)
	{
		std::array<double, 3> Off;
		for (int S = 0; S < 3; ++S) Off[static_cast<size_t>(S)] = Slope::StrandAt(P, S, X).Off;
		const double Half = Slope::LaneHalf(P, X);
		const int Ways = 1 + (Off[1] - Off[0] > 2 * Half) + (Off[2] - Off[1] > 2 * Half);
		++All;
		Two += Ways >= 2;
		Three += Ways == 3;
		Widest = std::max(Widest, Half);
		CHECK(Off[0] - Half > -Slope::HalfWidth + 4 && Off[2] + Half < Slope::HalfWidth - 4);
		// Steep walls close to the outer lanes.
		for (const int Side : {-1, 1})
		{
			const double Edge = (Side < 0 ? Off[0] : Off[2]) + Side * Half;
			CHECK(Slope::BaseHeight(X, Slope::Center(X) + Edge + Side * 14) > Slope::BaseHeight(X, Slope::Center(X) + Edge - Side * 3) + 3);
		}
	}
	std::printf("lanes: %.0f ways, two or more beside each other %.0f %%, three %.0f %%, half width %.1f to %.1f m\n", Slope::CountWays(P), 100 * Two / All, 100 * Three / All, P.Half, Widest);
	CHECK(Two / All > 0.7);
}

/** The snow has no holes, no uphill parts, no steps and no places that hold a rider. */
static void CheckGround()
{
	const Slope::Course& C = Slope::Active();
	const Slope::Terrain& T = *C.Land;
	CHECK(std::abs(Slope::Center(0)) < 0.5 && std::abs(Slope::Center(30)) < 1.5); // Riders start near Y = 0, heading downhill.

	double Steepest = 0;
	for (double X = -10; X < C.Length(); X += 5)
	{
		const double Middle = Slope::Center(X);
		CHECK(std::abs(Middle) + Slope::HalfWidth + 20 < -CourseMesh::StartY);
		CHECK(std::abs(Slope::Center(X + 1) - Slope::Center(X - 1)) / 2 < 0.5);
		for (const Slope::Route& R : C.Routes)
		{
			// Each strand goes down everywhere.
			if (C.Lanes && X > 0 && X < C.Finish - 5) CHECK(Slope::BaseHeight(X + 4, Slope::Center(X + 4) + RouteSide(R, X + 4)) < Slope::BaseHeight(X, Middle + RouteSide(R, X)) - 0.5);
		}
		for (double Off = -75; Off <= 75 && !C.Lanes; Off += 5)
		{
			// Downhill everywhere on the course, along the direction of the centre line.
			if (X > 0 && X < C.Finish - 5)
			{
				CHECK(Slope::BaseHeight(X + 4, Slope::Center(X + 4) + Off) < Slope::BaseHeight(X, Middle + Off) - 0.1);
			}
		}
	}
	// Continuous in both directions, also where the fine grid changes to the far mountains. Only lips have a step.
	const auto NearRamp = [&](double X, double Y) {
		for (const Slope::Ramp& R : C.Ramps)
			if (X > R.X - 1 && X < R.Lip() + 2 && Slope::RampAcross(R, Y) + Slope::RampAcross(R, Y + 0.05) > 0) return true;
		// The cut in front of a tunnel, its mouth and its exit. TunnelTest.cpp tests them.
		for (const Slope::Tunnel& Ice : C.Tunnels)
			if (std::abs(Y - Slope::TunnelMiddle(Ice, X)) < 40 && ((X > Ice.Mouth - 28 && X < Ice.Mouth + 1) || (X > Ice.Exit - 1 && X < Ice.Exit + 2))) return true;
		return false;
	};
	for (double X = -120; X < C.Length() + 200; X += 7.3)
	{
		const double Middle = Slope::Center(X);
		double Last = Slope::Height(X, Middle - 260);
		for (double Off = -259.95; Off < 260; Off += 0.05)
		{
			const double Now = Slope::Height(X, Middle + Off);
			const bool bCourse = std::abs(Off) < Slope::HalfWidth && X > 0 && X < C.Finish;
			if (!NearRamp(X, Middle + Off - 0.05))
			{
				// The walls of the narrow courses are steep, but the lanes are not.
				const bool bLane = C.Lanes && bCourse && Slope::LaneGap(*C.Lanes, X, Off) < -1;
				CHECK(std::abs(Now - Last) < (bLane ? 0.1 : !bCourse ? 0.6 : C.Lanes ? 0.36 : 0.18));
				if (bCourse) Steepest = std::max(Steepest, std::abs(Now - Last) / 0.05);
			}
			Last = Now;
		}
	}
	for (double Off = -190; Off <= 190; Off += 9.7)
	{
		const auto At = [&](double X) { return Slope::Height(X, Slope::Center(X) + Off); };
		double Last = At(-120);
		for (double X = -119.95; X < C.Length() + 200; X += 0.05)
		{
			const double Now = At(X);
			if (!NearRamp(X, Slope::Center(X) + Off)) CHECK(std::abs(Now - Last) < 0.4);
			Last = Now;
		}
	}
	// Each ramp has a lip across its full width, and a landing that goes down.
	for (const Slope::Ramp& R : C.Ramps)
	{
		const double Y = Slope::RampY(R);
		double Low = 1e9, High = -1e9;
		for (double Side = -R.HalfWidth; Side <= R.HalfWidth; Side += 1)
		{
			const double Z = Slope::Height(R.Lip(), Y + Side);
			Low = std::min(Low, Z);
			High = std::max(High, Z);
			CHECK(Z - Slope::Height(R.Lip() + Slope::DropLength, Y + Side) > R.Height * 0.8);
		}
		CHECK(High - Low < R.HalfWidth * 0.35);
		// The landing follows the strand of the ramp.
		const Slope::Route* Way = nullptr;
		for (const Slope::Route& S : C.Routes) if (C.Lanes && (!Way || std::abs(RouteSide(S, R.Lip()) - R.Y) < std::abs(RouteSide(*Way, R.Lip()) - R.Y))) Way = &S;
		const auto Landing = [&](double After) { return Slope::BaseHeight(R.Lip() + After, Slope::Center(R.Lip() + After) + (Way ? RouteSide(*Way, R.Lip() + After) : R.Y)); };
		if ((Landing(40) - Landing(200)) / 160 <= (R.Height < 8 ? 0.28 : 0.33)) std::printf("flat landing: ramp at %.0f, side %.0f, grade %.2f\n", R.X, R.Y, (Landing(40) - Landing(200)) / 160);
		for (double After = 40; After < 240; After += 20) if (Landing(After) - Landing(After + 20) <= 20 * 0.18) std::printf("short flat: ramp at %.0f, side %.0f, %.0f m after\n", R.X, R.Y, After);
		for (double After = 40; After < 240; After += 20) CHECK(Landing(After) - Landing(After + 20) > 20 * 0.18);
		CHECK((Landing(40) - Landing(200)) / 160 > (R.Height < 8 ? 0.28 : 0.33)); // A small jump can land on less steep snow.
	}

	// A rider who stops at any place, also on a ramp, moves on without input.
	int Places = 0;
	for (double X = 10; X < C.Finish - 100; X += 23)
	{
		for (double Off = -72; Off <= 72; Off += 12)
		{
			Rider R;
			const double Y = Slope::Center(X) + Off;
			R.Pos = {X, Y, Slope::Height(X, Y)};
			R.Vel = {0.1, 0, 0};
			for (int I = 0; I < 120 * 25 && R.Pos.X < X + 80; ++I) R.Step({}, 1 / 120.0);
			CHECK(R.Pos.X >= X + 80);
			if (R.Pos.X < X + 80) std::printf("stuck: X %.0f, side %.0f\n", X, Off);
			++Places;
		}
	}

	// The snow is one closed surface: each edge has two triangles, except at the far border of the mountains.
	std::map<std::tuple<long, long, long>, int> Ids;
	std::map<std::pair<int, int>, int> Edges;
	const auto Id = [&](const Vec& P) {
		return Ids.emplace(std::tuple{std::lround(P.X * 1000), std::lround(P.Y * 1000), std::lround(P.Z * 1000)}, static_cast<int>(Ids.size())).first->second;
	};
	const auto Face = [&](const Vec& P, const Vec& Q, const Vec& O) {
		const double Area = (Q.X - P.X) * (O.Y - P.Y) - (Q.Y - P.Y) * (O.X - P.X);
		CHECK(Area < 0); // Every triangle shows its upper side.
		const int K[3] = {Id(P), Id(Q), Id(O)};
		for (int I = 0; I < 3; ++I) ++Edges[{std::min(K[I], K[(I + 1) % 3]), std::max(K[I], K[(I + 1) % 3])}];
	};
	const CourseMesh::FarMesh Far = CourseMesh::MakeFar();
	const auto FarPoint = [&](size_t K) { return Far.Points[static_cast<size_t>(Far.Triangles[K])]; };
	for (size_t K = 0; K < Far.Triangles.size(); K += 3) Face(FarPoint(K), FarPoint(K + 1), FarPoint(K + 2));
	size_t BandPoints = 0;
	for (int Band = 0; Band < CourseMesh::BandCount(); ++Band)
	{
		const CourseMesh::Mesh M = CourseMesh::BandPoints(Band);
		BandPoints += M.Points.size();
		constexpr size_t Row = CourseMesh::Across + 1;
		const double Edge = Slope::Center(CourseMesh::StartX + Band * CourseMesh::BandCells);
		CHECK(M.Points[0].Y < Edge - Slope::HalfWidth - 2 && M.Points[Row - 1].Y > Edge + Slope::HalfWidth + 2);
		for (size_t I = 0; I < CourseMesh::BandCells; ++I)
			for (size_t J = 0; J < CourseMesh::Across; ++J)
			{
				const size_t A = I * Row + J;
				Face(M.Points[A], M.Points[A + 1], M.Points[A + Row]);
				Face(M.Points[A + 1], M.Points[A + Row + 1], M.Points[A + Row]);
			}
	}
	// The far mountains exist, are cheap, and only their border is open.
	CHECK(T.Peaks != nullptr);
	const Slope::Mountains& Peaks = *T.Peaks;
	size_t Open = 0, Border = 0;
	for (const auto& [Key, Count] : Edges) { CHECK(Count <= 2); Open += Count == 1; }
	const auto IsBorder = [](const Slope::Mountains::Point& A, const Slope::Mountains::Point& B) {
		constexpr int End = Slope::Mountains::Cells;
		return (A.I == B.I && (A.I == 0 || A.I == End)) || (A.J == B.J && (A.J == 0 || A.J == End));
	};
	for (const Slope::Mountains::Triangle& F : Peaks.Triangles)
	{
		const Slope::Mountains::Point K[3] = {Peaks.Points[static_cast<size_t>(F.A)], Peaks.Points[static_cast<size_t>(F.B)], Peaks.Points[static_cast<size_t>(F.C)]};
		for (size_t I = 0; I < 3; ++I) Border += IsBorder(K[I], K[(I + 1) % 3]);
	}
	CHECK(Open == Border && Border >= 4 * 32);
	CHECK(Far.Triangles.size() / 3 <= 250000);
	CHECK(Peaks.HoleEnd >= CourseMesh::StartX + CourseMesh::BandCount() * CourseMesh::BandCells + 40);
	for (size_t K = 0; K < Peaks.Points.size(); K += 97)
	{
		const Slope::Mountains::Point& P = Peaks.Points[K];
		if (Peaks.Outside(Peaks.X(P), Peaks.Off(P)) > 0) CHECK(std::abs(Peaks.Height(Peaks.X(P), Peaks.Off(P)) - Peaks.Z(P)) < 1e-6);
	}
	// The far ground continues the ground of the course. The course does not stand on a thin wall.
	for (double X = 0; X < C.Length(); X += 50)
	{
		for (const double Off : {-300.0, -220.0, 220.0, 300.0})
		{
			const double Middle = Slope::Center(X);
			CHECK(Slope::Height(X, Middle + Off) > Slope::CoarseHeight(T, X, Middle, Off) - 200);
		}
	}
	// The groups for the engine have all triangles, and the ground beside the bands does not use the pictures.
	size_t Grouped = 0;
	std::vector<Slope::Point> Pictures;
	for (size_t Group = 0; Group < Far.Groups.size(); ++Group)
	{
		const CourseMesh::Mesh M = CourseMesh::FarGroup(Far, Group, true, Pictures);
		CHECK(Pictures.size() == M.Points.size() && M.Colors.size() == M.Points.size() && !M.Triangles.empty());
		Grouped += M.Triangles.size();
		for (size_t K = 0; K < M.Points.size(); ++K)
		{
			CHECK(std::abs(Pictures[K].X) <= 0.5 && std::abs(Pictures[K].Y) <= 0.5 && M.Colors[K].A >= 0 && M.Colors[K].A <= 1);
			if (Group == 0) CHECK(M.Colors[K].A == 0);
		}
	}
	CHECK(Grouped == Far.Triangles.size() && Far.Groups.size() <= 17);

	// Fine tiles meet the bands and each other without a gap.
	for (double X0 = 100; X0 < C.Finish; X0 += 355)
	{
		using namespace SnowTrack;
		const double Y0 = std::floor(Slope::Center(X0) / TileSize) * TileSize;
		const CourseMesh::TileGround Ground = CourseMesh::MakeTileGround(X0, Y0);
		for (int K = 0; K <= Cells; ++K)
		{
			CHECK(std::abs(Ground.Heights[static_cast<size_t>(K)] - CourseMesh::TileHeight(X0, Y0, 0, K)) < 1e-9);
			CHECK(std::abs(Ground.Heights[static_cast<size_t>(K * Points + Cells)] - CourseMesh::TileHeight(X0, Y0, K, Cells)) < 1e-9);
		}
		for (int K = 0; K <= Cells; ++K)
		{
			const auto Line = [&](double AX, double AY, double BX, double BY, double S) { return Slope::Height(AX, AY) * (1 - S) + Slope::Height(BX, BY) * S; };
			constexpr int Sub = Cells / CourseMesh::TileCells;
			const int Cell = std::min(K / Sub, CourseMesh::TileCells - 1);
			const double S = static_cast<double>(K - Cell * Sub) / Sub;
			CHECK(std::abs(CourseMesh::TileHeight(X0, Y0, 0, K) - Line(X0, Y0 + Cell, X0, Y0 + Cell + 1, S)) < 1e-9);
			CHECK(std::abs(CourseMesh::TileHeight(X0, Y0, K, Cells) - Line(X0 + Cell, Y0 + 5, X0 + Cell + 1, Y0 + 5, S)) < 1e-9);
			CHECK(std::abs(CourseMesh::TileHeight(X0, Y0, K, Cells) - CourseMesh::TileHeight(X0, Y0 + TileSize, K, 0)) < 1e-9);
			CHECK(std::abs(CourseMesh::TileHeight(X0, Y0, Cells, K) - CourseMesh::TileHeight(X0 + TileSize, Y0, 0, K)) < 1e-9);
		}
	}
	std::printf("ground: %d start places, steepest side %.2f, bands %zu points, mountains %zu points and %zu triangles, %zu trees, data %zu KB\n",
		Places, Steepest, BandPoints, Far.Points.size(), Far.Triangles.size() / 3, CourseMesh::FarTrees().size(),
		(T.Near.size() + T.Far.size() + T.Center.size()) * sizeof(float) / 1024);
}

/** Cost of one call on the course, in nanoseconds. */
static void PrintHeightCost()
{
	const Slope::Course& C = Slope::Active();
	const auto Start = std::chrono::steady_clock::now();
	double Sum = 0;
	constexpr int Calls = 2000000;
	for (int I = 0; I < Calls; ++I)
	{
		const double X = 10 + (I * 0.37) - std::floor(I * 0.37 / (C.Finish - 20)) * (C.Finish - 20);
		Sum += Slope::Height(X, (I % 97) - 48.0);
	}
	const double Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
	std::printf("Height: %.0f ns%s\n", Seconds / Calls * 1e9, Sum == 0 ? " " : "");
}

/** Tests of the movement and the tricks on the Test Slope. */
static void FeelTests()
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
		// The groove: the width of the board, smooth along the path, no snow above its floor, no gap between two strips.
		using namespace SnowRibbon;
		CHECK(std::abs(BoardContact(0, 0, 0).Half - 0.14) < 0.01 && BoardContact(1, 0, 0).Half < 0.09);
		CHECK(BoardContact(0, 1.5, 0).Half > 0.5 && BoardContact(1, 0, 0).Depth > BoardContact(0, 0, 0).Depth);
		CHECK(std::abs(SlipAngle(30, {10, 0, 0}) - 30) < 1e-9 && ShownSlip(2) < 2.1 && ShownSlip(-10) < -28 && ShownSlip(80) == 80);
		for (double A = 0; A < 89; A += 0.1) CHECK(ShownSlip(A + 0.1) >= ShownSlip(A) && ShownSlip(A + 0.1) - ShownSlip(A) < 1);
		// Straight, the powder is only pressed down. In a right turn the snow goes to the left, in a left turn to the right.
		for (const double Side : {-1.0, 1.0}) for (const auto& Point : Profile({0, 0, 1, 0, 0.14, 0.10, BoardContact(0.3, 0, 0).Bank, 0}, Side)) CHECK(Point[1] < 0.004);
		CHECK(BoardContact(0, 0, 1).Bank == 0 && BoardContact(1, 0.3, 0).Bank < -0.06 && BoardContact(-1, -0.3, 0).Bank > 0.06);
		for (const double Side : {-1.0, 1.0}) for (size_t K = 1; K < 8; ++K)
		{
			const auto Turned = Profile({0, 0, 1, 0, 0.4, 0.15, -0.18, 0, -1, false, 0}, Side);
			CHECK(Turned[K][0] > Turned[K - 1][0]);
			// The inner side of a turn has no steep cut.
			if (Side > 0) CHECK(std::abs(Turned[K][1] - Turned[K - 1][1]) < 0.8 * (Turned[K][0] - Turned[K - 1][0]));
		}
		CHECK(Profile({0, 0, 1, 0, 0.14, 0.10, -0.1, 0}, -1)[5][1] > 0.1 && Profile({0, 0, 1, 0, 0.14, 0.10, -0.1, 0}, 1)[5][1] < 0.004);
		const double X0 = 150, Y0 = Slope::Center(X0) + 3;
		const auto PathY = [&](double X) { return Y0 + 4 * std::sin((X - X0) / 14); };
		SnowRibbon::Path P;
		std::map<std::pair<int, int>, SnowTrack::Tile> Tiles;
		std::vector<std::vector<Row>> Strips;
		const auto Show = [&]
		{
			Strips.back() = P.Rows();
			const std::vector<Row>& Rows = Strips.back();
			CHECK(static_cast<int>(Rows.size()) == RowsInStrip);
			for (size_t K = 1; K < Rows.size(); ++K)
			{
				if (!HasCut(Rows[K - 1], Rows[K])) continue;
				const int TX = static_cast<int>(std::floor(Rows[K].X / 5)), TY = static_cast<int>(std::floor(Rows[K].Y / 5));
				for (int I = TX - 1; I <= TX + 1; ++I)
				{
					for (int J = TY - 1; J <= TY + 1; ++J)
					{
						SnowTrack::Tile& T = Tiles[{I, J}];
						T.X0 = I * 5.0; T.Y0 = J * 5.0;
						T.Lower(Rows[K - 1].X, Rows[K - 1].Y, Rows[K].X, Rows[K].Y, std::max(CutHalf(Rows[K - 1]), CutHalf(Rows[K])), std::max(CutDepth(Rows[K - 1]), CutDepth(Rows[K])));
					}
				}
			}
		};
		int Frames = 0;
		for (double X = X0; X < X0 + 40; X += (++Frames % 3) ? 0.45 : 0.07)
		{
			const double DY = 4.0 / 14 * std::cos((X - X0) / 14), L = std::hypot(1, DY);
			const Contact C = BoardContact(-std::sin((X - X0) / 14), 0, 0);
			if (Strips.empty()) { Strips.emplace_back(); P.Begin(X, PathY(X), 1 / L, DY / L, C); Show(); continue; }
			bool bFull = P.Go(X, PathY(X), 1 / L, DY / L, C);
			Show();
			while (bFull) { P.Next(); Strips.emplace_back(); bFull = P.Go(X, PathY(X), 1 / L, DY / L, C); Show(); }
		}
		CHECK(Strips.size() >= 3);
		double Bent = 0, Off = 0, Above = -1;
		for (size_t S = 0; S < Strips.size(); ++S)
		{
			const std::vector<Row>& Rows = Strips[S];
			if (S > 0)
			{
				const Row& End = Strips[S - 1].back();
				CHECK(std::hypot(End.X - Rows[0].X, End.Y - Rows[0].Y) < 1e-9 && End.Half == Rows[0].Half);
			}
			for (size_t K = 1; K < Rows.size(); ++K)
			{
				const Row &A = Rows[K - 1], &B = Rows[K];
				if (!HasCut(A, B) || std::hypot(B.X - A.X, B.Y - A.Y) < 1e-6) continue;
				Bent = std::max(Bent, std::abs(A.DX * B.DY - A.DY * B.DX));
				if (B.X > X0 && B.X < X0 + 39) Off = std::max(Off, std::abs(B.Y - PathY(B.X)));
				// The lowered snow, between its points, must be below the strip.
				for (int M = 0; M <= 20; ++M)
				{
					const double Side = (M / 10.0 - 1) * (B.Half + WallWidth(B.Depth) + 0.07);
					const double X = B.X - B.DY * Side, Y = B.Y + B.DX * Side;
					const auto Pf = Profile(B, Side < 0 ? -1 : 1);
					double Z = 0;
					for (size_t Q = 1; Q < Pf.size(); ++Q)
					{
						if (std::abs(Side) > Pf[Q][0] + 1e-9) continue;
						Z = Pf[Q - 1][1] + (Pf[Q][1] - Pf[Q - 1][1]) * (std::abs(Side) - Pf[Q - 1][0]) / (Pf[Q][0] - Pf[Q - 1][0]);
						break;
					}
					const SnowTrack::Tile& T = Tiles[{static_cast<int>(std::floor(X / 5)), static_cast<int>(std::floor(Y / 5))}];
					const double U = (X - T.X0) / SnowTrack::CellSize, V = (Y - T.Y0) / SnowTrack::CellSize;
					const int I = std::min(static_cast<int>(U), SnowTrack::Cells - 1), J = std::min(static_cast<int>(V), SnowTrack::Cells - 1);
					const double F = U - I, G = V - J;
					const auto Cut = [&](int A1, int B1) { return static_cast<double>(T.Cut[static_cast<size_t>(SnowTrack::Tile::Index(I + A1, J + B1))]); };
					const double Low = F + G < 1 ? Cut(0, 0) + (Cut(1, 0) - Cut(0, 0)) * F + (Cut(0, 1) - Cut(0, 0)) * G
						: Cut(1, 1) + (Cut(0, 1) - Cut(1, 1)) * (1 - F) + (Cut(1, 0) - Cut(1, 1)) * (1 - G);
					if (B.Depth > 0.08) Above = std::max(Above, -Low - Z);
				}
			}
		}
		std::printf("groove: bend %.4f, off the path %.1f mm, snow above it %.1f mm, %d strips\n", Bent, Off * 1000, Above * 1000, static_cast<int>(Strips.size()));
		CHECK(Bent < 0.02 && Off < 0.01 && Above < 0);
		const Points Flat = MakePoints(Strips[1][20]);
		CHECK(Flat.At[MiddlePoint].Z < Slope::Height(Flat.At[MiddlePoint].X, Flat.At[MiddlePoint].Y) - 0.08);
		// A second groove across the first one. From above, the visible snow must be as low as the deeper of the two, without a bridge or a step.
		for (const double Angle : {75.0, 40.0, 15.0, 4.0}) for (const double Steer : {0.0, 1.0})
		{
			Grooves G;
			SnowRibbon::Path Q;
			const double CX = 170, CY = Slope::Center(CX) + 3, C1 = std::cos(Angle * Rad), S1 = std::sin(Angle * Rad);
			const auto Line = [&](double DX, double DY, const Contact& C)
			{
				bool bNew = true;
				for (double T = -9; T <= 9; T += 0.31)
				{
					const double X = CX + DX * T, Y = CY + DY * T;
					if (bNew) { G.Begin(); Q.Begin(X, Y, DX, DY, C); G.Show(Q.Rows(), 0); G.Press(0); bNew = false; continue; }
					bool bFull = Q.Go(X, Y, DX, DY, C);
					G.Show(Q.Rows(), Q.FirstNew());
					G.Press(Q.FirstNew());
					while (bFull) { Q.Next(); G.Begin(); bFull = Q.Go(X, Y, DX, DY, C); G.Show(Q.Rows(), 0); G.Press(0); }
				}
			};
			const Contact First = BoardContact(0, 0, 0), Second = BoardContact(Steer, 0.25 * Steer, 0);
			Line(1, 0, First);
			Line(C1, S1, Second);
			const std::vector<int> Order = Triangles();
			// The height of the highest visible snow at a place.
			const auto Top = [&](double X, double Y)
			{
				double Best = -1e9;
				for (const Grooves::Strip& S : G.Strips) for (size_t K = 0; K < Order.size(); K += 3)
				{
					const Vec &A = S.At[static_cast<size_t>(Order[K])], &B = S.At[static_cast<size_t>(Order[K + 1])], &C = S.At[static_cast<size_t>(Order[K + 2])];
					if (std::abs(A.X - X) > 0.8 || std::abs(A.Y - Y) > 0.8) continue;
					const double D = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
					if (std::abs(D) < 1e-9) continue;
					const double U = ((X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (Y - A.Y)) / D, V = ((B.X - A.X) * (Y - A.Y) - (X - A.X) * (B.Y - A.Y)) / D;
					if (U >= 0 && V >= 0 && U + V <= 1) Best = std::max(Best, A.Z + (B.Z - A.Z) * U + (C.Z - A.Z) * V);
				}
				return Best;
			};
			double High = 0;
			for (double T = -2; T <= 2; T += 0.083)
			{
				// Along the middle of both grooves.
				const double Z1 = Top(CX + T, CY) - Slope::Height(CX + T, CY), Z2 = Top(CX + T * C1, CY + T * S1) - Slope::Height(CX + T * C1, CY + T * S1);
				High = std::max(High, Z2 + Second.Depth);
				// The bank of a hard turn can fall into the old groove, so that place has no fixed height.
				if (Steer == 0) High = std::max(High, Z1 + First.Depth);
			}
			std::printf("crossed grooves at %.0f deg, turn %.0f: at most %.1f mm above the floor\n", Angle, Steer, High * 1000);
			CHECK(High < 0.025);
		}
		SnowTrack::Tile A;
		CHECK(A.Lower(1, 2.5, 4, 2.5, 0.25, 0.16) && !A.Lower(1, 2.5, 4, 2.5, 0.25, 0.16) && !A.Lower(50, 50, 51, 50, 0.25, 0.16));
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
}

/** Without a word: all tests. "feel" = only the rider tests. A number = only that course. run.sh does these at the same time. */
int main(int Count, char** Words)
{
	const std::string Only = Count > 1 ? Words[1] : "";
	if (Only.empty() || Only == "feel") FeelTests();

	// Every course: features fit, and riders of different skill can finish.
	for (int Index = 0; Index < static_cast<int>(Slope::All().size()); ++Index)
	{
		if (!Only.empty() && Only != std::to_string(Index)) continue;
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
		const Result Easy = Run([&](const Rider& R) { Controls X; X.Steer = Follow(R, C.Lanes ? WaySide(1, R.Pos.X + 45) : 0); return X; });
		Print("easy", Easy);
		CHECK(Easy.R.bFinished && Easy.R.Crashes <= (C.Lanes ? 3 : 1)); // Rides off each edge without a look at the landing.
		double Best = 1e9, BestSide = 0;
		int BestScore = 0;
		for (unsigned Way = 0; Way < 5; ++Way)
		{
			const Result Fast = Run([&](const Rider& R) {
				Controls X = Jumper(R);
				X.Steer = Follow(R, WaySide(Way, R.Pos.X + 45));
				X.bTuck = !R.bAir;
				X.bBoost = !R.bAir;
				const double Up = R.Pos.Z - Slope::Height(R.Pos.X, R.Pos.Y);
				if (R.bAir && (R.Vel.Z > 0 || Up > 14)) { X.SpinYaw = 1; X.SpinFlip = R.AirTime < 0.7; X.bGrabRear = true; }
				return X;
			});
			Print("fast", Fast);
			CHECK(Fast.R.bFinished && Fast.R.Crashes <= 4);
			for (double A : Fast.Airs) CHECK(A < 6.5);
			if (Fast.R.Time < Best) { Best = Fast.R.Time; BestSide = Way; }
			BestScore = std::max(BestScore, Fast.R.Score);
		}
		std::printf("best %.1f s on way %.0f, best score %d\n", Best, BestSide, BestScore);
		CHECK(Best < Easy.R.Time);
		PrintHeightCost();
		CHECK(Easy.R.Time > 60 && Easy.R.Time < 100);
		if (Index == 0)
		{
			// The feel tests need exactly the same plane as before.
			for (double X = 0; X < C.Finish; X += 3.1)
				for (double Y = -75; Y <= 75; Y += 1.7)
					CHECK(std::abs(Slope::BaseHeight(X, Y) + 0.42 * X - 0.012 * std::pow(std::max(0.0, std::abs(Y) - 45), 2)) < 1e-9);
		}
		CHECK(Index == 0 || C.Routes.size() >= 3); // The main line and two choices.
		for (const Slope::Route& Line : C.Routes)
		{
			// Normal skill: jumps on the ramps of the route, one grab or half spin in each long air, and a tuck where the course is open.
			const auto Ride = [&](bool bHard, double Ahead = 45) {
				return Run([&](const Rider& R) {
					Controls X = Jumper(R);
					X.Steer = Follow(R, RouteSide(Line, R.Pos.X + Ahead));
					const double Up = R.Pos.Z - Slope::Height(R.Pos.X, R.Pos.Y);
					X.bGrabFront = R.bAir && Up > 3;
					if (R.bAir && R.Vel.Z > 0) X.SpinYaw = 1;
					X.bTuck = bHard && !R.bAir;
					X.bBoost = bHard && !R.bAir;
					return X;
				});
			};
			const Result Normal = Ride(false), Hard = Ride(true);
			if (C.Lanes)
			{
				// One run can fall by bad luck, so compare the average of riders who look a little more or less far ahead.
				double Falls = 0;
				std::string Where;
				for (int I = 0; I < 8; ++I)
				{
					const Result Now = Ride(false, 38 + 2 * I);
					Falls += Now.R.Crashes / 8.0;
					for (double X : Now.Falls) Where += " " + std::to_string(static_cast<int>(X));
				}
				std::printf("  %.2f falls for each normal run:%s\n", Falls, Where.c_str());
				CHECK(Falls <= 1.25);
			}
			std::printf("%s\n", Line.Name);
			Print("  normal", Normal);
			Print("  tuck+boost", Hard);
			for (const Result* Now : {&Normal, &Hard})
			{
				const Result& X = *Now;
				// The averages are above. The second rider holds tuck and boost in each bend and never slows down, so some falls are correct in a narrow lane.
				CHECK(X.R.bFinished && X.R.Crashes <= (!C.Lanes ? 1 : 3));
				for (double A : X.Airs) CHECK(A < 6.5);
			}
			CHECK(Normal.R.Time > 55 && Normal.R.Time < 100);
		}
		{
			// After the finish the rider stops on the snow, far before the end of the course, also with full speed and all keys held.
			for (const double Side : {-60.0, 0.0, 60.0})
			{
				Rider R;
				R.Pos = {C.Finish - 1, Slope::Center(C.Finish - 1) + Side, 0};
				R.Pos.Z = Slope::Height(R.Pos.X, R.Pos.Y);
				R.Vel = Vec{1, 0, -C.Grade}.Unit() * R.T.MaxSpeed;
				R.bRush = true;
				Controls X;
				X.bTuck = X.bBoost = true;
				for (int I = 0; I < 120 * 60; ++I) R.Step(X, 1 / 120.0);
				std::printf("stops %.0f m after the finish\n", R.Pos.X - C.Finish);
				CHECK(R.Vel.Size() < 0.5 && R.Crashes == 0 && R.Pos.X - C.Finish > 150 && R.Pos.X < C.Length() - 150);
			}
		}
		CheckLanes();
		CheckGround();
	}
	Slope::Select(0);
	std::printf(Failures ? "%d FAILED\n" : "All tests passed\n", Failures);
	return Failures != 0;
}
