#pragma once

// Original courses for Cornice Rush. Plain C++ with no Unreal types. Units: metres.
// Axes: X = downhill, Y = right, Z = up. All Y values in a course are measured from its centre line.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Mountains.h"

namespace RiderSim
{
constexpr double Pi = 3.14159265358979323846;
constexpr double Rad = Pi / 180.0;

struct Vec
{
	double X = 0, Y = 0, Z = 0;
	Vec operator+(const Vec& B) const { return {X + B.X, Y + B.Y, Z + B.Z}; }
	Vec operator-(const Vec& B) const { return {X - B.X, Y - B.Y, Z - B.Z}; }
	Vec operator*(double S) const { return {X * S, Y * S, Z * S}; }
	double Dot(const Vec& B) const { return X * B.X + Y * B.Y + Z * B.Z; }
	double Size() const { return std::sqrt(Dot(*this)); }
	Vec Unit() const { const double S = Size(); return S > 1e-9 ? *this * (1.0 / S) : Vec{1, 0, 0}; }
};

namespace Slope
{
	constexpr double HalfWidth = 62.0; // The rider cannot go farther from the centre line.
	constexpr double DropLength = 1.0; // The ice face below a lip.
	constexpr double RampFade = 8.0;   // Ramp sides.

	struct Ramp { double X, Y, Length = 35, Height = 17, HalfWidth = 11; double Lip() const { return X + Length; } };
	struct Rail { double X0, Y0, X1, Y1, Lift = 0.7; };
	enum class Grind : uint8_t { Mine, Trunk, Bus, Plane };
	struct LinePoint { double X, Y, Lift; };
	struct LinePlan { Grind Kind; std::vector<LinePoint> Points; double Kick; }; // A long rail with curves. See CourseFeatures.h.
	struct Landmark { const char* Model; double X, Y, Turn, Scale; };            // A large solid thing. Turn 0 = along the course.
	struct Stand { double X0, X1, Space, Deep; int Seed; }; // Giant trees beside all lanes. Space = metres from trunk to trunk, Deep = how far from a lane.
	struct Grove { double X0, X1, Y, HalfWidth; };             // Scenery that stands between two routes.
	struct Point { double X, Y; };
	struct Route { const char* Name; std::vector<Point> Points; }; // A line that a rider can choose.

	/** An ice tunnel below the snow. Tunnels.h has the places, the movement and all formulas. */
	struct Tunnel
	{
		const char* Name = "";
		double Mouth = 0, Exit = 0;                // X of both ends, whole metres.
		int Strand = -1;                           // The lane that it follows (CourseLanes.h): 0 = left, 1 = middle, 2 = right. -1 = it follows Path.
		std::vector<Point> Path{};                 // X and distance from the centre line. Not necessary with a strand.
		double Width = 12, High = 7, Deep = 0;     // Deep = the floor in the middle, below the snow. 0 = High + 2.
		double Kick = 1.5;                         // Height of the kicker at the exit.
		double Flare = 0.26;                       // The open cut becomes wider by this much on each side, for each metre before the mouth.
		double Reach = 0, Before = 0;              // More than 0: the main line. An ice wall leads to the mouth: its width to the right, and its length.
		double Left = 0;                           // Its width to the left.
		double First = 0;                          // Start of the tables. PlanTunnels() makes them.
		std::vector<double> Middle{}, Floor{};
	};
	enum class Scenery : uint8_t { None, Trees, IceSpires, Rocks };

	/**
	 * The ground of one mountain. Near is a grid of 4 m cells that follows the centre line: smooth, for riding.
	 * Far is one coarse mesh of all the mountains around it. Its rows and columns become wider with the distance.
	 * Peaks are the mountains with the detail of erosion. They take the place of Far from Mountains::Hole to the horizon.
	 */
	struct Terrain
	{
		static constexpr double Cell = 4.0, X0 = -32.0, Half = 112.0;
		static constexpr double Solid = 98.0, Fade = 10.0; // Near is exact up to Solid. It then changes to Far.
		int Rows = 0, Columns = 0;
		double Grade = 0;
		std::vector<float> Center, Near;        // Near = height above the plane -Grade * X.
		std::vector<double> FarX, FarY;
		std::vector<float> Far;                 // Full height, one row after the other.
		std::shared_ptr<const Mountains> Peaks;
	};

	struct LanePlan; // CourseLanes.h.

	struct Course
	{
		const char* Name = "";
		double Finish = 2400;
		double Runout = 200;   // Snow after the finish.
		double Grade = 0.42;   // Average steepness.
		double Edge = 45;      // Where the raised sides start.
		double Bank = 0;       // More than 0: the course is a plane with raised sides, and Land is only around it (Test Slope).
		Scenery Props = Scenery::None;
		double Density = 0;    // Scenery, 0 to 1.
		double Red = 0.95, Green = 0.98, Blue = 1.0; // Snow tint.
		std::vector<Ramp> Ramps;
		std::vector<Rail> Rails;
		std::vector<Grove> Groves;
		std::vector<LinePlan> Lines;
		std::vector<Landmark> Marks; // With the trees of all Stands.
		std::vector<Stand> Stands;
		std::vector<Route> Routes; // The first one is the main line.
		std::vector<Tunnel> Tunnels;
		std::shared_ptr<const Terrain> Land; // Always set.
		std::shared_ptr<const LanePlan> Lanes; // The narrow lanes. Empty on the Test Slope.
		double CloudSea = 0;                 // Height of a sea of cloud below the course. 0 = none.
		double Length() const { return Finish + Runout; }
	};

	/** Reads one group of numbers from CourseData.h. Each number is the difference from a guess of its neighbours. */
	inline std::vector<float> Unpack(const char* Text, int Rows, int Columns, double Unit)
	{
		const auto Value = [](char C) {
			return C >= 'a' ? C - 'a' + 26 : C >= 'A' ? C - 'A' : C >= '0' ? C - '0' + 52 : C == '+' ? 62 : 63;
		};
		std::vector<float> Out(static_cast<size_t>(Rows) * static_cast<size_t>(Columns));
		std::vector<int> Above(static_cast<size_t>(Columns), 0);
		size_t K = 0;
		for (int I = 0; I < Rows; ++I)
		{
			int Left = 0, Corner = 0;
			for (int& Up : Above)
			{
				unsigned Raw = 0;
				for (int Shift = 0; ; Shift += 5)
				{
					const unsigned Part = static_cast<unsigned>(Value(*Text++));
					Raw |= (Part & 31u) << Shift;
					if (Part < 32u) break;
				}
				const int Delta = (Raw & 1u) ? -static_cast<int>(Raw >> 1) - 1 : static_cast<int>(Raw >> 1);
				const int Now = Delta + Left + Up - Corner;
				Corner = Up;
				Left = Up = Now;
				Out[K++] = static_cast<float>(Now * Unit);
			}
		}
		return Out;
	}

	inline std::shared_ptr<const Terrain> MakeTerrain(int Rows, int Columns, double Unit, const char* Center, const char* Near,
		std::vector<double> FarX, std::vector<double> FarY, double FarUnit, const char* Far, double Grade)
	{
		const std::shared_ptr<Terrain> T = std::make_shared<Terrain>();
		T->Rows = Rows;
		T->Columns = Columns;
		T->Grade = Grade;
		T->Center = Unpack(Center, 1, Rows, Unit);
		T->Near = Unpack(Near, Rows, Columns, Unit);
		T->Far = Unpack(Far, static_cast<int>(FarX.size()), static_cast<int>(FarY.size()), FarUnit);
		T->FarX = std::move(FarX);
		T->FarY = std::move(FarY);
		return T;
	}
}
}

#include "CourseData.h" // The designs and the ground of all mountain courses.
#ifndef NO_MOUNTAINS    // mountains.py needs the ground without them.
#include "MountainData.h"
#endif

namespace RiderSim
{
namespace Slope
{
	inline void AddLanes(Course& C);
	inline void AddSnowShapes(Course& C);
	inline void OpenValley(Course& C);
	inline void AddPeaks(Course& C, size_t Index);
	inline void AddFeatures(Course& C, int Index);
	inline bool OnFeature(const Course& C, double X, double Off, double Free);
	inline void AddTunnels(Course& C);  // Tunnels.h
	inline void PlanTunnels(Course& C);
	inline double TunnelSnow(const Course& C, double X, double Y, double Land);
	inline bool IsTunnelHole(double X, double Y);
	inline bool NearTunnel(double X, double Off, double More);

	inline const std::vector<Course>& All()
	{
		static const std::vector<Course> Courses = [] {
			std::vector<Course> List;
			AddMountains(List);
			for (size_t Index = 0; Index < List.size(); ++Index)
			{
				Course& C = List[Index];
				OpenValley(C);
				AddLanes(C);
				AddTunnels(C); // Before the snow shapes, because the snow is smooth on the lines of the riders.
				AddSnowShapes(C);
				PlanTunnels(C);
				AddPeaks(C, Index);
				AddFeatures(C, static_cast<int>(&C - List.data()));
			}
			return List;
		}();
		return Courses;
	}

	inline int& Selected() { static int Index = 0; return Index; }
	inline const Course& Active() { return All()[static_cast<size_t>(Selected())]; }
	inline void Select(int Index) { Selected() = std::clamp(Index, 0, static_cast<int>(All().size()) - 1); }

	inline double Smooth(double T) { T = std::clamp(T, 0.0, 1.0); return T * T * (3 - 2 * T); }

}
}

#include "CourseLanes.h"

namespace RiderSim
{
namespace Slope
{
	/** Weights of a cubic B-spline. It has no corners, so the board does not feel the grid. */
	struct Spline
	{
		int First = 0;
		double W[4];
		Spline(double T, int Count)
		{
			T = std::clamp(T, 1.0, Count - 2.001);
			const int I = static_cast<int>(T);
			const double F = T - I, G = 1 - F;
			First = I - 1;
			W[0] = G * G * G / 6;
			W[1] = (4 - 6 * F * F + 3 * F * F * F) / 6;
			W[2] = (4 - 6 * G * G + 3 * G * G * G) / 6;
			W[3] = F * F * F / 6;
		}
	};

	inline double CenterOf(const Terrain& T, const Spline& S)
	{
		const float* P = T.Center.data() + S.First;
		return P[0] * S.W[0] + P[1] * S.W[1] + P[2] * S.W[2] + P[3] * S.W[3];
	}

	/** Y of the centre line. Starts straight. */
	inline double Center(double X)
	{
		const Terrain* T = Active().Land.get();
		return CenterOf(*T, Spline((X - Terrain::X0) / Terrain::Cell, T->Rows));
	}

	inline double RampY(const Ramp& R) { return Center(R.Lip()) + R.Y; }

	/** Y of a point at the distance Off from the centre line. In the distance, the bends of the line fade. */
	inline double FarOffset(double Off, double Middle) { return Off + Middle * (1.0 - Smooth((std::abs(Off) - 150) / 1500)); }

	/** Y of one column of the far mesh. The bends of the course fade in the distance, and the columns open like a fan at both ends. */
	inline double FarLine(const Terrain& T, double X, double Middle, size_t Column)
	{
		const double Last = static_cast<double>(T.FarY.size() - 1);
		const double U = 2 * static_cast<double>(Column) / Last - 1;
		const double End = Terrain::X0 + (T.Rows - 1) * Terrain::Cell;
		const double Fan = Smooth(std::max({0.0, -40 - X, X - End}) / 1800);
		const double Off = T.FarY[Column] + (7500 * U * (0.3 + 0.7 * U * U) - T.FarY[Column]) * Fan;
		return FarOffset(Off, Middle);
	}

	/** Height of the coarse mountains. Works everywhere, but it is only exact at the points of the far mesh. */
	inline double CoarseHeight(const Terrain& T, double X, double Middle, double Off)
	{
		const double Y = FarOffset(Off, Middle);
		const size_t Row = static_cast<size_t>(std::upper_bound(T.FarX.begin() + 1, T.FarX.end() - 1, X) - T.FarX.begin()) - 1;
		const double U = std::clamp((X - T.FarX[Row]) / (T.FarX[Row + 1] - T.FarX[Row]), 0.0, 1.0);
		size_t Low = 0, High = T.FarY.size() - 1;
		while (High - Low > 1)
		{
			const size_t Half = (Low + High) / 2;
			(FarLine(T, X, Middle, Half) <= Y ? Low : High) = Half;
		}
		const double Y0 = FarLine(T, X, Middle, Low), Y1 = FarLine(T, X, Middle, High);
		const double V = std::clamp((Y - Y0) / (Y1 - Y0), 0.0, 1.0);
		const float* A = T.Far.data() + Row * T.FarY.size() + Low;
		const float* B = A + T.FarY.size();
		return (A[0] * (1 - V) + A[1] * V) * (1 - U) + (B[0] * (1 - V) + B[1] * V) * U;
	}

	/** Distance from the centre line on the map of the mountains, where its bends fade as in FarLine. */
	inline double MapOff(double Middle, double Y)
	{
		double Off = Y - Middle;
		for (int I = 0; I < 6; ++I) Off = Y - Middle * (1.0 - Smooth((std::abs(Off) - 150) / 1500));
		return Off;
	}

	/** Height of the mountains around the course. */
	inline double FarHeight(const Terrain& T, double X, double Y)
	{
		const double Middle = Center(X), Off = MapOff(Middle, Y);
		if (!T.Peaks) return CoarseHeight(T, X, Middle, Off);
		const double Part = Smooth(T.Peaks->Outside(X, Off) / 10 + 1);
		if (Part >= 1) return T.Peaks->Height(X, Off);
		const double Z = CoarseHeight(T, X, Middle, Off);
		return Part > 0 ? Z + (T.Peaks->Height(X, Off) - Z) * Part : Z;
	}

	/** The ground from the elevation data, without ramps. */
	inline double LandHeight(const Terrain* T, double X, double Y)
	{
		const Spline A((X - Terrain::X0) / Terrain::Cell, T->Rows);
		const double Off = Y - CenterOf(*T, A);
		const double Last = Terrain::X0 + (T->Rows - 2) * Terrain::Cell;
		const double Out = std::max({std::abs(Off) - Terrain::Solid, Terrain::X0 + Terrain::Cell - X, X - Last + Terrain::Fade, 0.0});
		if (Out >= Terrain::Fade) return FarHeight(*T, X, Y);
		const Spline B((Off + Terrain::Half) / Terrain::Cell, T->Columns);
		const float* P = T->Near.data() + A.First * T->Columns + B.First;
		double Z = 0;
		for (int I = 0; I < 4; ++I, P += T->Columns)
		{
			Z += A.W[I] * (P[0] * B.W[0] + P[1] * B.W[1] + P[2] * B.W[2] + P[3] * B.W[3]);
		}
		Z -= T->Grade * X;
		return Out > 0 ? Z + (FarHeight(*T, X, Y) - Z) * Smooth(Out / Terrain::Fade) : Z;
	}

	/** The course without ramps. */
	inline double BaseHeight(double X, double Y)
	{
		const Course& C = Active();
		if (C.Bank <= 0) return LandHeight(C.Land.get(), X, Y);
		const double Out = std::max({std::abs(Y) - 80.0, -20.0 - X, X - C.Finish, 0.0}) / 12.0;
		if (Out >= 1) return LandHeight(C.Land.get(), X, Y);
		const double Side = std::max(0.0, std::abs(Y) - C.Edge);
		const double Plane = -C.Grade * X + C.Bank * Side * Side;
		return Out > 0 ? Plane + (LandHeight(C.Land.get(), X, Y) - Plane) * Smooth(Out) : Plane;
	}

	/** Part of the full ramp height across the ramp, 0 to 1. */
	inline double RampAcross(const Ramp& R, double Y)
	{
		return std::clamp(1.0 - (std::abs(Y - RampY(R)) - R.HalfWidth) / RampFade, 0.0, 1.0);
	}

	inline double Height(double X, double Y)
	{
		double Z = BaseHeight(X, Y);
		for (const Ramp& R : Active().Ramps)
		{
			const double U = X - R.X;
			if (U <= 0 || U >= R.Length + DropLength) continue;
			const double Along = U < R.Length ? (U / R.Length) * (U / R.Length) : 1.0 - (U - R.Length) / DropLength;
			Z += R.Height * Along * RampAcross(R, Y);
		}
		return Active().Tunnels.empty() ? Z : TunnelSnow(Active(), X, Y, Z);
	}

	/** True on the ice face below a lip and in the mouth of a tunnel. The snow mesh leaves these parts open. */
	inline bool IsDrop(double X, double Y)
	{
		for (const Ramp& R : Active().Ramps)
		{
			const double U = X - R.Lip();
			if (U > 0 && U < DropLength && RampAcross(R, Y) > 0) return true;
		}
		return IsTunnelHole(X, Y);
	}

	inline Vec Normal(double X, double Y)
	{
		constexpr double E = 0.25;
		return Vec{(Height(X - E, Y) - Height(X + E, Y)) / (2 * E),
			(Height(X, Y - E) - Height(X, Y + E)) / (2 * E), 1.0}.Unit();
	}

}
}

#include "Tunnels.h"

namespace RiderSim
{
namespace Slope
{
	struct RailLine { Vec A, B; };
	inline RailLine GetRail(const Rail& R)
	{
		const double YA = Center(R.X0) + R.Y0, YB = Center(R.X1) + R.Y1;
		RailLine L{{R.X0, YA, 0}, {R.X1, YB, 0}};
		// Lift the straight line until all of it is above the snow.
		L.A.Z = Height(R.X0, YA);
		L.B.Z = Height(R.X1, YB);
		double Up = 0;
		for (int I = 1; I < 40; ++I)
		{
			const Vec P = L.A + (L.B - L.A) * (I / 40.0);
			Up = std::max(Up, Height(P.X, P.Y) - P.Z);
		}
		L.A.Z += R.Lift + Up;
		L.B.Z += R.Lift + Up;
		return L;
	}

	constexpr double PropCell = 6.5;
	struct Prop { bool bExists = false; double X = 0, Y = 0, Size = 1, Turn = 0; };

	/** Soft random pattern between 0 and 1. */
	inline double Patches(double X, double Y)
	{
		const double IX = std::floor(X), IY = std::floor(Y);
		const auto At = [IX, IY](int DX, int DY) {
			uint32_t H = static_cast<uint32_t>(static_cast<int>(IX) + DX) * 73856093u ^ static_cast<uint32_t>(static_cast<int>(IY) + DY) * 19349663u;
			H = (H ^ (H >> 13)) * 1274126177u;
			return ((H ^ (H >> 16)) & 0xffffu) / 65535.0;
		};
		const double U = Smooth(X - IX), V = Smooth(Y - IY);
		return (At(0, 0) * (1 - V) + At(0, 1) * V) * (1 - U) + (At(1, 0) * (1 - V) + At(1, 1) * V) * U;
	}

	/** The side of a route at X. bInside is false before its start and after its end. */
	inline double RouteAt(const Route& R, double X, bool& bInside)
	{
		bInside = X >= R.Points.front().X && X <= R.Points.back().X;
		for (size_t I = 1; I < R.Points.size(); ++I)
		{
			const Point& A = R.Points[I - 1];
			const Point& B = R.Points[I];
			if (X <= B.X || I + 1 == R.Points.size()) return A.Y + (B.Y - A.Y) * std::clamp((X - A.X) / (B.X - A.X), 0.0, 1.0);
		}
		return 0;
	}

	/**
	 * How much the snow can have its own shape, 0 to 1. It is 0 on all routes, ramps, landings and rails, so these keep
	 * their exact form. The free distances have 8 m more than the board needs, because a spline mixes 4 points of the grid.
	 */
	inline double FreeSnow(const Course& C, double X, double Off)
	{
		double Free = Smooth((X - 50) / 60) * Smooth((C.Finish - 140 - X) / 60) * Smooth((94 - std::abs(Off)) / 12);
		// Fades in and out over 40 m along the course, so that no shape starts with a step.
		const auto Keep = [&Free, X, Off](double From, double To, double Middle, double Half) {
			const double Part = Smooth(std::min(X - From, To - X) / 40 + 1);
			if (Part > 0) Free *= 1 - Part * (1 - Smooth((std::abs(Off - Middle) - Half) / 9));
		};
		for (const Route& R : C.Routes)
		{
			// Looks a little to both ends, because a route can go across the slope.
			for (const double Ahead : {-12.0, 0.0, 12.0})
			{
				bool bInside = false;
				Keep(R.Points.front().X - 12, R.Points.back().X + 12, RouteAt(R, X + Ahead, bInside), 15);
			}
		}
		for (const Ramp& R : C.Ramps)
		{
			// The longest jumps are 400 m. Far jumps land near the main line.
			const double Later = Smooth((X - R.Lip() - 200) / 150);
			Keep(R.X - 70, R.Lip() + 430, R.Y * (1 - Later), R.HalfWidth + RampFade + 8 + (17 - R.HalfWidth - RampFade - 8) * Later);
		}
		for (const Rail& R : C.Rails)
		{
			Keep(R.X0 - 60, R.X1 + 80, R.Y0 + (R.Y1 - R.Y0) * std::clamp((X - R.X0) / (R.X1 - R.X0), 0.0, 1.0), 15);
		}
		return Free;
	}

	/** Height of the snow shapes beside the routes: rollers, wind drifts, small side banks and natural hits. */
	inline double SnowShape(const Course& C, double X, double Off)
	{
		const double Seed = C.Finish; // Each course is different.
		const double Side = std::abs(Off), Way = Off > 0 ? 1 : -1;
		// Soft rollers across the slope. They come in groups.
		const double Group = Smooth((Patches(X / 170 + Seed, Way * 2.5 + 7) - 0.35) / 0.3);
		double Z = 0.55 * Group * std::sin(2 * Pi * (X / 47 + 0.6 * Patches(X / 90 + 31, Off / 40 + Seed)));
		// Wind drifts: long backs with a steep side away from the wind.
		const double T = (Off * 0.85 + X * 0.35) / 27 + 1.6 * Patches(X / 60 + 11, Off / 45 + Seed);
		const double F = T - std::floor(T);
		Z += 1.1 * Smooth((Patches(X / 75 + 61, Off / 50 + Seed) - 0.35) / 0.35) * (F < 0.68 ? Smooth(F / 0.68) : Smooth((1 - F) / 0.32));
		// A low bank where the prepared snow ends.
		const double Bank = (Side - (C.Edge - 7) - 5 * Patches(X / 50 + Seed, Way + 5)) / 5.5;
		Z += 1.0 * std::exp(-Bank * Bank) * Smooth((Patches(X / 110 + 21, Way * 3 + Seed) - 0.3) / 0.3);
		// Natural hits: a long way up and a round top.
		for (int K = static_cast<int>(std::floor(X / 120)) - 1; K <= static_cast<int>(std::floor(X / 120)) + 1; ++K)
		{
			const double At = (K + 0.2 + 0.6 * Patches(K * 3.0, Way * 5 + Seed)) * 120;
			const double Where = Way * (C.Edge - 12 + 22 * Patches(K * 5.0, Way * 9 + Seed));
			const double Along = (X - At) / (X < At ? 15.0 : 8.0), Across = (Off - Where) / 8;
			Z += 1.9 * std::exp(-Along * Along - Across * Across);
		}
		return Z;
	}

	/** Puts the shapes into the grid at the start of the game, so Height() needs no more time. */
	inline void AddSnowShapes(Course& C)
	{
		if (C.Bank > 0 || C.Lanes) return; // The Test Slope stays flat. Lanes have their own shapes.
		const std::shared_ptr<Terrain> T = std::make_shared<Terrain>(*C.Land);
		for (int I = 0; I < T->Rows; ++I)
		{
			for (int J = 0; J < T->Columns; ++J)
			{
				const double X = Terrain::X0 + I * Terrain::Cell, Off = J * Terrain::Cell - Terrain::Half;
				const double Free = FreeSnow(C, X, Off);
				if (Free > 0) T->Near[static_cast<size_t>(I * T->Columns + J)] += static_cast<float>(Free * SnowShape(C, X, Off));
			}
		}
		C.Land = T;
	}

	/** Changes the ground near the centre line to lanes, ribs and walls, and puts the jumps and rails in the lanes. */
	inline void AddLanes(Course& C)
	{
		if (C.Bank > 0) return;
		const std::shared_ptr<LanePlan> P = std::make_shared<LanePlan>(MakeLanes(C.Name));
		if (P->Nodes.empty()) return;
		const std::shared_ptr<Terrain> T = std::make_shared<Terrain>(*C.Land);
		const int Middle = T->Columns / 2;
		const auto Near = [&T](int Row, int Column) -> float& { return T->Near[static_cast<size_t>(Row * T->Columns + Column)]; };
		// The normal ground: the centre line without its steps and hollows.
		std::vector<double> Floor(static_cast<size_t>(T->Rows));
		for (int I = 0; I < T->Rows; ++I)
		{
			double Sum = 0, Weight = 0;
			for (int K = std::max(0, I - 24); K <= std::min(T->Rows - 1, I + 24); ++K)
			{
				const double W = 1 + std::cos(Pi * (K - I) / 25.0);
				Sum += W * C.Land->Near[static_cast<size_t>(K * T->Columns + Middle)];
				Weight += W;
			}
			Floor[static_cast<size_t>(I)] = Sum / Weight;
		}
		const double Seed = C.Finish;
		for (int I = 0; I < T->Rows; ++I)
		{
			const double X = Terrain::X0 + I * Terrain::Cell;
			// The start and the finish area keep their own ground.
			const double Part = Smooth((X - 20) / 90) * Smooth((C.Finish + 40 - X) / 110);
			if (Part <= 0) continue;
			std::array<LanePlace, 3> Strands;
			for (int S = 0; S < 3; ++S) Strands[static_cast<size_t>(S)] = StrandAt(*P, S, X);
			const double Half = LaneHalf(*P, X);
			for (int J = 0; J < T->Columns; ++J)
			{
				const double Off = J * Terrain::Cell - Terrain::Half;
				double Sum = 0, Weight = 0, Gap = 1e9;
				for (const LanePlace& S : Strands)
				{
					const double Away = std::abs(Off - S.Off), W = std::pow(std::max(2.0, Away), -4.0);
					Sum += W * S.Lift;
					Weight += W;
					Gap = std::min(Gap, Away - Half);
				}
				// Ribs have towers and low places where a rider can change to the next lane.
				const double Rough = 0.55 + 0.75 * Patches(X / 34 + Seed, (Off + 200) / 22);
				const double Saddle = 1 - 0.75 * Smooth((Patches(X / 70 + 400, Off > 0 ? Seed + 0.5 : Seed + 5.5) - 0.72) / 0.12);
				const bool bInside = Off > Strands[0].Off && Off < Strands[2].Off;
				double Wall = P->Wall * Smooth((Gap + 1.5) / 10.5) * Rough * (bInside ? Saddle : 1.0);
				if (!bInside) Wall += std::min(15.0, 1.7 * std::max(0.0, Gap - 5)) * (0.7 + 0.6 * Patches(X / 55 + 90, Off > 0 ? Seed + 3.5 : Seed + 9.5));
				// The floor is a little hollow, so that it holds the rider in the lane.
				Wall += 0.9 * Smooth((Gap + 5) / 6);
				const double Own = Floor[static_cast<size_t>(I)] + Sum / Weight + Wall;
				// Outside, the walls go over into the real mountain.
				const double Keep = Part * (1 - Smooth((std::abs(Off) - 60) / 22));
				Near(I, J) += static_cast<float>(Keep * (Own - Near(I, J)));
			}
		}
		C.Land = T;
		C.Lanes = P;
		C.Edge = P->Half;
		C.Groves.clear();
		C.Ramps.clear();
		C.Rails.clear();
		C.Routes.clear();
		for (const LaneJump& J : P->Jumps) C.Ramps.push_back({J.Lip - J.Length, std::round(StrandAt(*P, J.Strand, J.Lip).Off), J.Length, J.Height, J.Height > 9 ? 9.0 : 4.0});
		for (const LaneRail& R : P->Rails) C.Rails.push_back({R.X0, StrandAt(*P, R.Strand, R.X0).Off + R.Side, R.X1, StrandAt(*P, R.Strand, R.X1).Off + R.Side});
		constexpr std::array<const char*, 3> Names{"Left strand", "Middle strand", "Right strand"};
		for (const int S : {1, 0, 2})
		{
			Route R;
			R.Name = Names[static_cast<size_t>(S)];
			for (double X = 0; X <= C.Finish; X += 25) R.Points.push_back({X, StrandAt(*P, S, X).Off});
			C.Routes.push_back(R);
		}
	}

	/**
	 * Hammer Ridge is a crest, so its right side and the land behind the finish fall into a deep valley. The far mountains
	 * stay as the horizon. Only the far mesh changes: the nearest point is 170 m from the centre line.
	 */
	inline void OpenValley(Course& C)
	{
		if (C.CloudSea >= 0) return;
		const std::shared_ptr<Terrain> T = std::make_shared<Terrain>(*C.Land);
		const double End = C.Length() + 160;
		for (size_t I = 0; I < T->FarX.size(); ++I)
		{
			const double X = T->FarX[I], Row = std::clamp((X - Terrain::X0) / Terrain::Cell, 1.0, T->Rows - 3.0);
			const double Middle = CenterOf(*T, Spline(Row, T->Rows));
			const size_t Near = static_cast<size_t>(std::clamp((std::min(X, End) - Terrain::X0) / Terrain::Cell, 0.0, T->Rows - 1.0));
			const double Crest = T->Near[Near * static_cast<size_t>(T->Columns) + static_cast<size_t>(T->Columns / 2)] - T->Grade * (Terrain::X0 + static_cast<double>(Near) * Terrain::Cell);
			for (size_t J = 0; J < T->FarY.size(); ++J)
			{
				const double Y = FarLine(*T, X, Middle, J), Right = Y - Middle - 170;
				const double Down = std::max(0.0, X - End) * Smooth((Y - Middle + 4200) / 4000);
				const double Away = std::hypot(std::max(0.0, Right), Down);
				if (Away <= 0) continue;
				// Ribs and gullies, larger with the distance, then the floor below the cloud, then the far mountains.
				// The far rows are wide, so the narrow ribs end before them.
				const double Rib = (1 - Smooth((Away - 900) / 900)) * std::abs(2 * Patches((X + 0.3 * Y) / 210 + 70, Away / 700 + 70) - 1) + 0.5 * (1 - Smooth((Away - 250) / 350)) * std::abs(2 * Patches(X / 90 + 170, Away / 260 + 70) - 1);
				const double Fall = Crest - 0.72 * Away * (0.75 + 0.35 * Rib) - 60 * Smooth(Away / 200) * Rib;
				float& Z = T->Far[I * T->FarY.size() + J];
				// No step where the land is higher than the course: 320 m on the side, up to 3 km behind the finish.
				const double Wall = std::max(0.0, Z - Crest) * (1 - Smooth(Away / (320 + 2700 * Down / (Down + std::max(0.0, Right) + 1))));
				const double Open = std::min<double>(Z, std::max(Fall + Wall, C.CloudSea - 260));
				Z = static_cast<float>(Open + (Z - Open) * Smooth((Away - 3000) / 4600)); // Slowly back to the real mountains.
			}
		}
		C.Land = T;
	}

	inline void AddPeaks([[maybe_unused]] Course& C, [[maybe_unused]] size_t Index)
	{
#ifndef NO_MOUNTAINS
		if (Index >= std::size(MountainTexts)) return;
		const std::shared_ptr<Terrain> T = std::make_shared<Terrain>(*C.Land);
		const std::shared_ptr<Mountains> Peaks = std::make_shared<Mountains>(MountainTexts[Index]);
		// A course with a new length needs new mountains (mountains.py). Until then it shows the coarse ones.
		if (Peaks->HoleEnd < C.Length() + 40 || Peaks->HoleEnd > C.Length() + 160) return;
		Peaks->Fit([&T](double X, double Off) {
			const Spline S((X - Terrain::X0) / Terrain::Cell, T->Rows);
			return CoarseHeight(*T, X, CenterOf(*T, S), Off);
		});
		T->Peaks = Peaks;
		C.Land = T;
#endif
	}

	/** True near a line that riders use. Scenery and buildings stay away from it. */
	inline bool OnRoute(double X, double Off, double Free = 10.0)
	{
		for (const Route& R : Active().Routes)
		{
			for (size_t I = 1; I < R.Points.size(); ++I)
			{
				const Point& A = R.Points[I - 1];
				const Point& B = R.Points[I];
				if (X >= A.X && X <= B.X && std::abs(Off - A.Y - (B.Y - A.Y) * (X - A.X) / (B.X - A.X)) < Free) return true;
			}
		}
		return false;
	}

	/** How far a rider can go from the centre line on one side (-1 or 1). Large cliffs stand behind this line. */
	inline double SideLimit(double X, double Side)
	{
		const Course& C = Active();
		if (!C.Lanes || X < 60 || X > C.Finish - 120) return HalfWidth;
		return std::min(HalfWidth, OuterEdge(*C.Lanes, X, Side) + 13.0);
	}

	/** Scenery at one grid cell. The same cell always gives the same result. CellY counts from the centre line. */
	inline Prop GetProp(int CellX, int CellY)
	{
		const Course& C = Active();
		uint32_t H = static_cast<uint32_t>(CellX) * 73856093u ^ static_cast<uint32_t>(CellY) * 19349663u;
		const auto Next = [&H] { H ^= H << 13; H ^= H >> 17; H ^= H << 5; H = H * 1664525u + 1013904223u; return (H >> 8) / 16777216.0; };
		Prop P;
		Next();
		const double Chance = Next();
		if (C.Props == Scenery::None) return P;
		P.X = (CellX + 0.15 + 0.7 * Next()) * PropCell;
		const double Off = (CellY + 0.15 + 0.7 * Next()) * PropCell;
		P.Size = 0.7 + 0.7 * Next();
		P.Turn = 360 * Next();
		if (P.X < 20 || P.X > C.Length()) return P;
		if (C.Lanes)
		{
			// Dense on the ribs and at the foot of the walls, right beside the lanes. Never in a lane.
			if (P.X > C.Finish - 60 || std::abs(Off) > 90) return P;
			const double Gap = LaneGap(*C.Lanes, P.X, Off);
			if (Gap < 2.2 + 1.3 * P.Size) return P;
			const double Thick = 0.55 + 0.9 * Patches(P.X / 40 + 40, Off / 25 + 40);
			P.bExists = Chance < C.Lanes->Trees * Thick * (Gap < 14 ? 1.0 : C.Props == Scenery::Rocks ? 0.15 : 0.6);
			for (const Ramp& R : C.Ramps)
			{
				if (P.X > R.X - 4 && P.X < R.Lip() + 6 && std::abs(Off - R.Y) < R.HalfWidth + 6) P.bExists = false;
				// More room where riders land.
				if (Gap < 5.5 && P.X > R.Lip() && P.X < R.Lip() + (R.Height > 9 ? 190 : 120) && std::abs(Off - R.Y) < 26) P.bExists = false;
			}
			for (const Rail& R : C.Rails)
			{
				const double T = std::clamp((P.X - R.X0) / (R.X1 - R.X0), 0.0, 1.0);
				if (P.X > R.X0 - 20 && P.X < R.X1 + 20 && std::abs(Off - R.Y0 - (R.Y1 - R.Y0) * T) < 5) P.bExists = false;
			}
			if (P.bExists && OnFeature(C, P.X, Off, 3.0 + P.Size)) P.bExists = false;
			if (P.bExists && NearTunnel(P.X, Off, 0)) P.bExists = false;
			if (P.bExists) P.Y = Center(P.X) + Off;
			return P;
		}
		for (const Grove& G : C.Groves)
		{
			if (P.X > G.X0 && P.X < G.X1 && std::abs(Off - G.Y) < G.HalfWidth) P.bExists = Chance < 0.55;
		}
		// Groups of scenery with open places between them. The main route stays open.
		double Clear = std::max(C.Edge + 5.0, 38.0) + 8 * Patches(P.X / 60, Off > 0 ? 3.5 : 9.5);
		if (P.X > C.Finish - 80) Clear = HalfWidth + 3; // Nothing to hit in the finish area.
		if (std::abs(Off) > Clear) P.bExists = Chance < C.Density * (0.35 + 1.3 * Patches(P.X / 45 + 40, Off / 30 + 40));
		if (P.bExists && (OnRoute(P.X, Off) || OnFeature(C, P.X, Off, 8.0) || NearTunnel(P.X, Off, 0))) P.bExists = false;
		if (P.bExists) P.Y = Center(P.X) + Off;
		return P;
	}
}
}

#include "CourseFeatures.h" // Long grind lines and large solid things.
