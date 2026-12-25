#pragma once

// Original courses for Cornice Rush. Plain C++ with no Unreal types. Units: metres.
// Axes: X = downhill, Y = right, Z = up. All Y values in a course are measured from its centre line.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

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
	constexpr double HalfWidth = 75.0; // The rider cannot go farther from the centre line.
	constexpr double DropLength = 1.0; // The ice face below a lip.
	constexpr double RampFade = 8.0;   // Ramp sides.

	struct Ramp { double X, Y, Length = 35, Height = 17, HalfWidth = 11; double Lip() const { return X + Length; } };
	struct Rail { double X0, Y0, X1, Y1, Lift = 0.7; };
	struct Drop { double X, Length, Height; };                 // A steep part that the rider can jump.
	struct Ridge { double X0, X1, Y, HalfWidth, Height; };     // Divides the course into two routes.
	enum class Scenery : uint8_t { None, Trees, IceSpires, Rocks };

	struct Course
	{
		const char* Name = "";
		double Finish = 2400;
		double Grade = 0.42;
		double Bend1 = 0, Bend1Length = 1000, Bend2 = 0, Bend2Length = 500;
		double Edge = 45;      // Where the raised sides start.
		double Bank = 0.012;   // How steep the raised sides are.
		double Roll = 0, RollLength = 120;
		Scenery Props = Scenery::None;
		double Density = 0;    // Scenery, 0 to 1.
		double Red = 0.95, Green = 0.98, Blue = 1.0; // Snow tint.
		std::vector<Ramp> Ramps;
		std::vector<Rail> Rails;
		std::vector<Drop> Drops;
		std::vector<Ridge> Ridges;
		double Length() const { return Finish + 200; }
	};

	inline const std::vector<Course>& All()
	{
		static const std::vector<Course> Courses = [] {
			std::vector<Course> List(4);

			Course& Test = List[0];
			Test.Name = "Test Slope";
			Test.Ramps = {{260, 0}, {610, -20}, {960, 18}, {1310, 0}, {1660, 24}, {2010, 0}};
			Test.Rails = {{400, 12, 460, 12}, {760, 16, 820, 12}, {1500, -10, 1570, -10}};

			// A fast forest valley. A ridge divides it two times: the left side has rails, the right side has jumps.
			Course& Larch = List[1];
			Larch.Name = "Larch Run";
			Larch.Finish = 3000;
			Larch.Grade = 0.38;
			Larch.Bend1 = 34; Larch.Bend1Length = 1500;
			Larch.Bend2 = 5; Larch.Bend2Length = 700;
			Larch.Roll = 1.1; Larch.RollLength = 130;
			Larch.Props = Scenery::Trees; Larch.Density = 0.55;
			Larch.Red = 0.98; Larch.Green = 0.97; Larch.Blue = 0.95;
			Larch.Ridges = {{560, 1000, 0, 7, 9}, {1750, 2230, 4, 7, 10}};
			Larch.Ramps = {{280, 0, 34, 14, 12}, {660, 25, 34, 16, 8}, {860, 25, 34, 16, 8}, {1180, -8, 36, 17, 12},
				{1480, 12, 36, 18, 11}, {1850, 27, 34, 16, 8}, {2060, 27, 36, 18, 8}, {2380, 0, 38, 20, 13}, {2720, -6, 34, 16, 12}};
			Larch.Rails = {{620, -22, 690, -24}, {740, -26, 810, -22}, {880, -22, 950, -24}, {1800, -20, 1880, -22},
				{1940, -24, 2010, -20}, {2070, -20, 2150, -24}, {2560, 14, 2630, 12}};

			// A narrow glacier canyon. The high sides make a natural pipe.
			Course& Blue = List[2];
			Blue.Name = "Blue Hollow";
			Blue.Finish = 2700;
			Blue.Grade = 0.40;
			Blue.Bend1 = 26; Blue.Bend1Length = 1250;
			Blue.Bend2 = 5; Blue.Bend2Length = 620;
			Blue.Edge = 15; Blue.Bank = 0.020;
			Blue.Props = Scenery::IceSpires; Blue.Density = 0.30;
			Blue.Red = 0.78; Blue.Green = 0.90; Blue.Blue = 1.0;
			Blue.Ramps = {{300, 0, 32, 14, 9}, {760, -8, 34, 16, 8}, {1120, 8, 34, 16, 8}, {1540, 0, 36, 18, 10}, {1980, 0, 34, 16, 9}, {2370, 0, 38, 20, 11}};
			Blue.Drops = {{520, 45, 14}, {1330, 50, 18}, {2180, 45, 14}};
			Blue.Rails = {{430, 10, 500, 8}, {920, -10, 990, -8}, {1000, 0, 1070, 2}, {1720, 9, 1800, 10}, {1840, -10, 1910, -8}};

			// A steep high ridge with large drops and the largest jumps.
			Course& Hammer = List[3];
			Hammer.Name = "Hammer Ridge";
			Hammer.Finish = 3300;
			Hammer.Grade = 0.47;
			Hammer.Bend1 = 26; Hammer.Bend1Length = 1500;
			Hammer.Edge = 52; Hammer.Bank = 0.016;
			Hammer.Roll = 1.4; Hammer.RollLength = 170;
			Hammer.Props = Scenery::Rocks; Hammer.Density = 0.40;
			Hammer.Red = 1.0; Hammer.Green = 0.94; Hammer.Blue = 0.88;
			Hammer.Ridges = {{1250, 1700, -4, 8, 12}};
			Hammer.Drops = {{480, 55, 26}, {1080, 60, 30}, {1900, 60, 34}, {2750, 55, 28}};
			Hammer.Ramps = {{250, 0, 38, 19, 13}, {720, -20, 38, 18, 11}, {760, 24, 34, 13, 9}, {1360, 26, 38, 17, 9}, {1540, -30, 36, 12, 9},
				{2120, 0, 42, 18, 15}, {2480, -18, 38, 16, 11}, {2500, 22, 38, 13, 11}, {3000, 0, 42, 22, 15}};
			Hammer.Rails = {{900, 0, 980, 4}, {1330, -30, 1410, -28}, {2350, 4, 2430, 0}, {2650, -14, 2720, -12}};
			return List;
		}();
		return Courses;
	}

	inline int& Selected() { static int Index = 0; return Index; }
	inline const Course& Active() { return All()[static_cast<size_t>(Selected())]; }
	inline void Select(int Index) { Selected() = std::clamp(Index, 0, static_cast<int>(All().size()) - 1); }

	inline double Smooth(double T) { T = std::clamp(T, 0.0, 1.0); return T * T * (3 - 2 * T); }

	/** Y of the centre line. Starts straight. */
	inline double Center(double X)
	{
		const Course& C = Active();
		const double In = Smooth(X / 200.0);
		return In * (C.Bend1 * std::sin(2 * Pi * X / C.Bend1Length) + C.Bend2 * std::sin(2 * Pi * X / C.Bend2Length));
	}

	inline double RampY(const Ramp& R) { return Center(R.Lip()) + R.Y; }

	/** The course without ramps. */
	inline double BaseHeight(double X, double Y)
	{
		const Course& C = Active();
		const double Off = Y - Center(X);
		const double Edge = std::max(0.0, std::abs(Off) - C.Edge);
		double Z = -C.Grade * X + C.Bank * Edge * Edge;
		if (C.Roll > 0) Z += C.Roll * Smooth(X / 200.0) * std::sin(2 * Pi * X / C.RollLength);
		for (const Drop& D : C.Drops) Z -= D.Height * Smooth((X - D.X) / D.Length);
		for (const Ridge& R : C.Ridges)
		{
			if (X <= R.X0 || X >= R.X1) continue;
			const double Along = Smooth((X - R.X0) / 70.0) * Smooth((R.X1 - X) / 70.0);
			Z += R.Height * Along * Smooth(1.5 - std::abs(Off - R.Y) / R.HalfWidth);
		}
		return Z;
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
		return Z;
	}

	/** True on the ice face below a lip. The snow mesh leaves this part open. */
	inline bool IsDrop(double X, double Y)
	{
		for (const Ramp& R : Active().Ramps)
		{
			const double U = X - R.Lip();
			if (U > 0 && U < DropLength && RampAcross(R, Y) > 0) return true;
		}
		return false;
	}

	inline Vec Normal(double X, double Y)
	{
		constexpr double E = 0.25;
		return Vec{(Height(X - E, Y) - Height(X + E, Y)) / (2 * E),
			(Height(X, Y - E) - Height(X, Y + E)) / (2 * E), 1.0}.Unit();
	}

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

	constexpr double PropCell = 9.0;
	struct Prop { bool bExists = false; double X = 0, Y = 0, Size = 1, Turn = 0; };

	/** Scenery at one grid cell. The same cell always gives the same result. */
	inline Prop GetProp(int CellX, int CellY)
	{
		const Course& C = Active();
		uint32_t H = static_cast<uint32_t>(CellX) * 73856093u ^ static_cast<uint32_t>(CellY) * 19349663u;
		const auto Next = [&H] { H ^= H << 13; H ^= H >> 17; H ^= H << 5; H = H * 1664525u + 1013904223u; return (H >> 8) / 16777216.0; };
		Prop P;
		Next();
		if (C.Props == Scenery::None || Next() > C.Density) return P;
		P.X = (CellX + 0.15 + 0.7 * Next()) * PropCell;
		P.Y = (CellY + 0.15 + 0.7 * Next()) * PropCell;
		P.Size = 0.7 + 0.7 * Next();
		P.Turn = 360 * Next();
		// Keep the main route open. The narrow canyon has scenery only high on its sides.
		const double Clear = std::max(C.Edge + 5.0, 38.0);
		P.bExists = P.X > 20 && P.X < C.Length() && std::abs(P.Y - Center(P.X)) > Clear;
		return P;
	}
}
}
