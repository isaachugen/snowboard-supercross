#pragma once

// Points and triangles of the snow. Plain C++ with no Unreal types, tested by Tests/run.sh. Units: metres.
// - Bands: cells of 1 m that follow the centre line and cover the full rideable width.
// - Tiles: fine squares that replace a part of a band where a rider touches the snow. See SnowTrack.h.
// - Far mesh: the mountains around the bands. It shares all border points with the bands, so there is no gap.

#include "Course.h"
#include "SnowTrack.h"

namespace CourseMesh
{
namespace Slope = RiderSim::Slope;
using RiderSim::Vec;

constexpr double StartX = -20.0;
constexpr double StartY = -300.0;
constexpr int Total = 600;         // Coarse cells of 1 m across the full area.
constexpr int Across = 180;        // Cells in one band.
constexpr int BandCells = 20;
constexpr int TileCells = 5;       // One tile covers 5 x 5 coarse cells.
constexpr int TilesAcross = Total / TileCells;

/** R, G, B = snow tint. A = rock: 0 is snow, 1 is rock. The snow material mixes both. */
struct Color { float R = 0, G = 0, B = 0, A = 0; };

struct Mesh
{
	std::vector<Vec> Points, Normals;
	std::vector<Color> Colors;
	std::vector<int> Triangles;
};

inline int BandCount() { return static_cast<int>(std::ceil((Slope::Active().Length() - StartX) / BandCells)); }

/** First column of a band. A multiple of the tile size, so that all bands use the same grid. */
inline int FirstColumn(int Band)
{
	const double Middle = Slope::Center(StartX + (Band + 0.5) * BandCells);
	const int First = static_cast<int>(std::lround((Middle - Across * 0.5 - StartY) / TileCells)) * TileCells;
	return std::clamp(First, 0, Total - Across);
}

/**
 * Slope of the small ridges that the wind makes in the snow. Only for light: they are a few centimetres high,
 * and a real shape of this size would shake the board at 200 km/h.
 */
inline Vec WindShape(double X, double Y)
{
	// Long ridges across the wind, steep on one side. They come in groups.
	const double Group = Slope::Smooth((Slope::Patches(X / 41.0 + 200, Y / 33.0 + 200) - 0.30) / 0.45);
	const double Bend = 2.4 * Slope::Patches(X / 13.0 + 400, Y / 9.0 + 400) + 1.3 * Slope::Patches(X / 4.5 + 500, Y / 3.5 + 500);
	const double T = (X * 0.80 + Y * 0.60) / 5.5 + Bend;
	const double Saw = std::sin(2 * RiderSim::Pi * T) + 0.45 * std::sin(4 * RiderSim::Pi * T + 0.9);
	const double Tall = 0.13 * Group * (0.4 + Slope::Patches(X / 7.0 + 600, Y / 12.0 + 600));
	return {Saw * Tall * 0.80, Saw * Tall * 0.60, 0};
}

/** Slope normal for display. It does not mix the ramp and the drop at a lip. */
inline Vec ShadeNormal(double X, double Y)
{
	for (const Slope::Ramp& Ramp : Slope::Active().Ramps)
	{
		const double U = X - Ramp.Lip();
		if (U > -0.3 && U <= 0.5) { X -= U + 0.3; break; }
		if (U > 0.5 && U < Slope::DropLength + 0.3) { X += Slope::DropLength + 0.3 - U; break; }
	}
	const Vec N = Slope::Normal(X, Y);
	if (!Slope::Active().Land) return N;
	const Vec W = WindShape(X, Y);
	return Vec{N.X - W.X * N.Z, N.Y - W.Y * N.Z, N.Z}.Unit();
}

/** Where trees stand on the far slopes, 0 to 1. */
inline double Forest(double X, double Y)
{
	return Slope::Patches(X / 90.0 + 50, Y / 70.0 + 50) * 0.7 + Slope::Patches(X / 21.0 + 80, Y / 17.0 + 80) * 0.3;
}

/** Soft patches and wind lines help the player to see the speed. Steep sides show rock. */
inline Color SnowColor(double X, double Y, const Vec& Normal)
{
	const Slope::Course& C = Slope::Active();
	const double Shade = 0.80 + 0.13 * (2 * Slope::Patches(X / 23.0, Y / 17.0) - 1) + 0.11 * (2 * Slope::Patches(X / 5.0 + 300, Y / 19.0 + 300) - 1);
	const auto Mix = [](double A, double B, double T) { return static_cast<float>(A + (B - A) * T); };
	Color Out{Mix(0, C.Red, Shade), Mix(0, C.Green, Shade), Mix(0, C.Blue, Shade), 0.f};
	if (!C.Land) return Out;

	const double Off = std::max({std::abs(Y - Slope::Center(X)), StartX - X, X - C.Length()});
	const double Steep = std::hypot(Normal.X, Normal.Y) / std::max(Normal.Z, 0.05);
	if (C.Props == Slope::Scenery::Trees && Off > 84)
	{
		// The ground below far trees is darker.
		const double Wood = 0.6 * Slope::Smooth((Off - 84) / 40) * Slope::Smooth((Forest(X, Y) - 0.40) / 0.10);
		Out = {Mix(Out.R, 0.05, Wood), Mix(Out.G, 0.085, Wood), Mix(Out.B, 0.065, Wood), 0.f};
	}
	if (Steep < 0.7 || Off < 56) return Out;
	// Snow stays in the gullies, which run down the side, and on the ledges, which follow one height.
	const double Z = Slope::Height(X, Y), Beside = Y - Slope::Center(X);
	const double Chute = Slope::Patches((X + 0.25 * Beside) / 31.0 + 20, Beside / 150.0 + 20);
	const double Ledge = Slope::Patches(X / 160.0 + 60, Z / 13.0 + 600);
	const double Small = 0.6 * Slope::Patches(X / 12.0 + 90, Z / 7.0 + 900) + 0.4 * Slope::Patches(X / 4.1 + 90, Y / 3.7 + 90);
	const double Close = 0.42 * Chute + 0.30 * Ledge + 0.28 * Small;
	// Far away, small patches look like brush strokes. There, only large areas of rock and snow stay.
	const double Wide = 0.5 * Slope::Patches((X + 0.25 * Beside) / 330.0 + 20, Beside / 900.0 + 20)
		+ 0.5 * Slope::Patches(X / 900.0 + 60, Z / 160.0 + 600);
	const double Break = Close + (Wide - Close) * Slope::Smooth((Off - 160) / 200);
	Out.A = static_cast<float>(Slope::Smooth((Steep - 1.75 + 1.6 * Break) / 0.35) * Slope::Smooth((Off - 56) / 20));
	return Out;
}

inline void AddPoint(Mesh& M, double X, double Y)
{
	M.Points.push_back({X, Y, Slope::Height(X, Y)});
	M.Normals.push_back(ShadeNormal(X, Y));
	M.Colors.push_back(SnowColor(X, Y, M.Normals.back()));
}

/** All points of one band, row by row. It has no triangles, because holes for tiles change them. */
inline Mesh BandPoints(int Band)
{
	Mesh M;
	const int First = FirstColumn(Band);
	const size_t Count = static_cast<size_t>((BandCells + 1) * (Across + 1));
	M.Points.reserve(Count);
	M.Normals.reserve(Count);
	M.Colors.reserve(Count);
	for (int I = 0; I <= BandCells; ++I)
	{
		for (int J = 0; J <= Across; ++J) AddPoint(M, StartX + Band * BandCells + I, StartY + First + J);
	}
	return M;
}

/** True where a band has no snow below a lip. */
inline bool IsDropCell(int CellX, int CellY) { return Slope::IsDrop(StartX + CellX + 0.5, StartY + CellY + 0.5); }

/**
 * Height of a tile point without tracks. On the border of the tile it follows the straight edges
 * of the 1 m cells next to it, so that no gap can open there.
 */
inline double TileHeight(double X0, double Y0, int I, int J)
{
	constexpr int Sub = SnowTrack::Cells / TileCells;
	const double X = X0 + I * SnowTrack::CellSize, Y = Y0 + J * SnowTrack::CellSize;
	const bool bAlongY = I == 0 || I == SnowTrack::Cells, bAlongX = J == 0 || J == SnowTrack::Cells;
	if (bAlongY && J % Sub != 0)
	{
		const int J0 = J / Sub;
		const double T = static_cast<double>(J % Sub) / Sub;
		return Slope::Height(X, Y0 + J0) * (1 - T) + Slope::Height(X, Y0 + J0 + 1) * T;
	}
	if (bAlongX && I % Sub != 0)
	{
		const int I0 = I / Sub;
		const double T = static_cast<double>(I % Sub) / Sub;
		return Slope::Height(X0 + I0, Y) * (1 - T) + Slope::Height(X0 + I0 + 1, Y) * T;
	}
	return Slope::Height(X, Y);
}

/**
 * Fills the space between the far mesh and one side of the bands. Both lines go in the same direction.
 * The keys give the order along the lines. bFlip turns the triangles, so that they show their upper side.
 */
inline void Join(Mesh& M, const std::vector<int>& Outer, const std::vector<int>& Inner, const std::vector<double>& OuterKey,
	const std::vector<double>& InnerKey, bool bFlip)
{
	size_t I = 0, J = 0;
	while (I + 1 < Outer.size() || J + 1 < Inner.size())
	{
		const bool bOuter = J + 1 >= Inner.size() || (I + 1 < Outer.size() && OuterKey[I + 1] <= InnerKey[J + 1]);
		const int A = Outer[I], B = Inner[J], C = bOuter ? Outer[I + 1] : Inner[J + 1];
		if (bFlip) M.Triangles.insert(M.Triangles.end(), {B, A, C});
		else M.Triangles.insert(M.Triangles.end(), {A, B, C});
		if (bOuter) ++I; else ++J;
	}
}

/** The mountains around the bands, down to the far horizon. Empty for a course without Land. */
inline Mesh MakeFar()
{
	Mesh M;
	const Slope::Course& C = Slope::Active();
	const Slope::Terrain* T = C.Land.get();
	if (!T) return M;
	const int Rows = static_cast<int>(T->FarX.size()), Columns = static_cast<int>(T->FarY.size());
	const int Bands = BandCount();
	const double EndX = StartX + Bands * BandCells;

	// The far cells from Row0 to Row1 and Column0 to Column1 make room for the bands.
	int Row0 = 0, Row1 = Rows - 1, Column0 = 0, Column1 = Columns - 1;
	while (T->FarX[static_cast<size_t>(Row0 + 1)] <= StartX - 15) ++Row0;
	while (T->FarX[static_cast<size_t>(Row1 - 1)] >= EndX + 15) --Row1;
	while (T->FarY[static_cast<size_t>(Column0 + 1)] <= -Slope::Terrain::Half + 3) ++Column0;
	while (T->FarY[static_cast<size_t>(Column1 - 1)] >= Slope::Terrain::Half - 3) --Column1;

	const auto Index = [Columns](int I, int J) { return I * Columns + J; };
	for (int I = 0; I < Rows; ++I)
	{
		for (int J = 0; J < Columns; ++J)
		{
			const double X = T->FarX[static_cast<size_t>(I)];
			M.Points.push_back({X, Slope::FarLine(*T, X, Slope::Center(X), static_cast<size_t>(J)), T->Far[static_cast<size_t>(Index(I, J))]});
			const bool bHole = I >= Row0 && I < Row1 && J >= Column0 && J < Column1;
			if (bHole || I + 1 == Rows || J + 1 == Columns) continue;
			const int A = Index(I, J), Down = A + Columns;
			M.Triangles.insert(M.Triangles.end(), {A, A + 1, Down, A + 1, Down + 1, Down});
		}
	}

	// The border of all bands. Each point is also a point of a band.
	const int FarPoints = static_cast<int>(M.Points.size());
	const auto Add = [&M](int CellX, int CellY) {
		const double X = StartX + CellX, Y = StartY + CellY;
		M.Points.push_back({X, Y, Slope::Height(X, Y)});
		return static_cast<int>(M.Points.size()) - 1;
	};
	struct Border { std::vector<int> Points; std::vector<double> Keys; };
	const auto Side = [&](int Shift) {
		Border Line;
		double Least = -1e9;
		for (int Band = 0; Band < Bands; ++Band)
		{
			const int Column = FirstColumn(Band) + Shift;
			for (int I = Band == 0 ? 0 : 1; I <= BandCells; ++I)
			{
				Line.Points.push_back(Add(Band * BandCells + I, Column));
				Line.Keys.push_back(std::max(Least, StartX + Band * BandCells + I));
			}
			// The next band can start at a different column. Join it to a far point on the open side of the step.
			const int Next = Band + 1 < Bands ? FirstColumn(Band + 1) + Shift : Column;
			const double Key = StartX + (Band + 1) * BandCells + ((Next > Column) == (Shift == 0) ? 10 : -9.5);
			Least = Next == Column ? -1e9 : Key;
			if (Next != Column) for (double& Before : Line.Keys) Before = std::min(Before, Key);
			for (int K = Column; K != Next;)
			{
				K += Next > K ? 1 : -1;
				Line.Points.push_back(Add((Band + 1) * BandCells, K));
				Line.Keys.push_back(Key);
			}
		}
		return Line;
	};
	const Border Left = Side(0), Right = Side(Across);
	const auto End = [&](int Band, int CellX, int From, int To) {
		std::vector<int> Line{From};
		for (int J = 1; J < Across; ++J) Line.push_back(Add(CellX, FirstColumn(Band) + J));
		Line.push_back(To);
		return Line;
	};
	const std::vector<int> Top = End(0, 0, Left.Points.front(), Right.Points.front());
	const std::vector<int> Bottom = End(Bands - 1, Bands * BandCells, Left.Points.back(), Right.Points.back());

	std::vector<int> OuterLeft, OuterRight, OuterTop, OuterBottom;
	for (int I = Row0; I <= Row1; ++I) { OuterLeft.push_back(Index(I, Column0)); OuterRight.push_back(Index(I, Column1)); }
	for (int J = Column0; J <= Column1; ++J) { OuterTop.push_back(Index(Row0, J)); OuterBottom.push_back(Index(Row1, J)); }
	const auto Keys = [&M](const std::vector<int>& Line, bool bAlongX) {
		std::vector<double> Out;
		for (const int K : Line) Out.push_back(bAlongX ? M.Points[static_cast<size_t>(K)].X : M.Points[static_cast<size_t>(K)].Y);
		return Out;
	};
	Join(M, OuterLeft, Left.Points, Keys(OuterLeft, true), Left.Keys, false);
	Join(M, OuterRight, Right.Points, Keys(OuterRight, true), Right.Keys, true);
	Join(M, OuterTop, Top, Keys(OuterTop, false), Keys(Top, false), true);
	Join(M, OuterBottom, Bottom, Keys(OuterBottom, false), Keys(Bottom, false), false);

	// Normals: the average of the faces. Border points use the normal of the band, so that the light is equal.
	M.Normals.assign(M.Points.size(), Vec{});
	for (size_t K = 0; K < M.Triangles.size(); K += 3)
	{
		const Vec& P = M.Points[static_cast<size_t>(M.Triangles[K])];
		const Vec U = M.Points[static_cast<size_t>(M.Triangles[K + 1])] - P, V = M.Points[static_cast<size_t>(M.Triangles[K + 2])] - P;
		const Vec Face{V.Y * U.Z - V.Z * U.Y, V.Z * U.X - V.X * U.Z, V.X * U.Y - V.Y * U.X};
		for (size_t Corner = 0; Corner < 3; ++Corner)
		{
			Vec& N = M.Normals[static_cast<size_t>(M.Triangles[K + Corner])];
			N = N + Face;
		}
	}
	for (size_t K = 0; K < M.Points.size(); ++K)
	{
		const Vec& P = M.Points[K];
		Vec& N = M.Normals[K];
		N = static_cast<int>(K) >= FarPoints ? ShadeNormal(P.X, P.Y) : N.Size() > 0 ? N.Unit() : Vec{0, 0, 1};
		M.Colors.push_back(SnowColor(P.X, P.Y, N));
	}
	return M;
}

struct FarTree { Vec Foot; double Size; };

/** Trees on the slopes outside the course. For display only: a rider never comes there. */
inline std::vector<FarTree> FarTrees()
{
	std::vector<FarTree> Out;
	const Slope::Course& C = Slope::Active();
	if (!C.Land || C.Props != Slope::Scenery::Trees) return Out;
	constexpr double Cell = 17.0;
	for (int I = -10; I * Cell < C.Length() + 500; ++I)
	{
		for (int J = -26; J <= 26; ++J)
		{
			const double A = Slope::Patches(I * 3.0, J * 5.0), B = Slope::Patches(I * 5.0 + 1000, J * 3.0 + 1000);
			const double X = (I + A) * Cell, Off = (J + B) * Cell;
			if (std::abs(Off) < Slope::HalfWidth + 9 && X > StartX - 60 && X < C.Length() + 40) continue;
			const double Y = Slope::Center(X) + Off;
			if (Forest(X, Y) < 0.44 + 0.16 * std::abs(Off) / 440) continue;
			const Vec N = Slope::Normal(X, Y);
			if (std::hypot(N.X, N.Y) > 1.1 * N.Z) continue; // Too steep.
			Out.push_back({{X, Y, Slope::Height(X, Y)}, 1.0 + 0.7 * Slope::Patches(I * 7.0, J * 7.0 + 500)});
		}
	}
	return Out;
}
}
