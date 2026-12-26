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

/** The far mountains. The first triangles are the ground beside the bands, then groups of mountains that lie together. */
struct FarMesh : Mesh
{
	std::vector<int> Groups;            // Where each group ends in Triangles. The first one is the ground beside the bands.
	std::vector<Slope::Point> Pictures; // Place in the pictures of the mountains, -0.5 to 0.5: the engine keeps small numbers more exactly.
	std::vector<float> Detail;          // How much each point uses these pictures, 0 to 1. The ground beside the bands does not use them.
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

/** Prepared snow. Packed: 1 = groomed, 0 = deep. Lane: metres from the middle of the main line, in widths of the machine. */
struct Piste { double Packed = 0, Lane = 0; };

constexpr double LaneWidth = 5.5;

/** Old tracks of boards and skis: how deep (0 to 1) and the slope across. Wide enough for the 1 m cells of the bands. */
struct OldTracks { double Deep = 0, Across = 0; };

/** The snow details of one course for each metre along it. Made once, because each point of the snow needs them. */
struct DetailRow
{
	static constexpr int Tracks = 14;
	float Line = 0, Left = 0, Right = 0; // Middle of the prepared snow and its half width on each side.
	float Strand[3] = {}, Half = 0; // The lanes.
	float Track[Tracks] = {}, Thin[Tracks] = {}, Clear[Tracks] = {};
};

inline DetailRow MakeDetailRow(const Slope::Course& C, double X)
{
	DetailRow Row;
	// The machine follows the main line with soft bends.
	double Line = 0;
	bool bInside = false;
	for (const double Ahead : {-36.0, -18.0, 0.0, 18.0, 36.0}) Line += Slope::RouteAt(C.Routes.front(), X + Ahead, bInside) / 5;
	Row.Line = static_cast<float>(Line);
	const double Wide = std::min(C.Edge - 8, 17.0) + 45 * Slope::Smooth((X - C.Finish + 160) / 120) + 25 * Slope::Smooth((90 - X) / 60);
	// Riders and wind make the edge uneven.
	const auto Edge = [X, Wide](double Side) {
		return static_cast<float>(Wide + 7 * (Slope::Patches(X / 26 + 700, Side) - 0.5) + 2.5 * (Slope::Patches(X / 5 + 800, Side) - 0.5));
	};
	Row.Right = Edge(3.5);
	Row.Left = Edge(8.5);
	if (C.Lanes)
	{
		for (int S = 0; S < 3; ++S) Row.Strand[S] = static_cast<float>(Slope::StrandAt(*C.Lanes, S, X).Off);
		Row.Half = static_cast<float>(Slope::LaneHalf(*C.Lanes, X));
	}
	for (int K = 0; K < DetailRow::Tracks; ++K)
	{
		// Each rider has another line, another size of turns, and comes and goes.
		const double A = Slope::Patches(K * 7.3, 3.5), B = Slope::Patches(K * 11.9, 13.5);
		const double Wander = Slope::Patches(X / 160 + K * 5, K * 3.0 + 50) - 0.5;
		const double Middle = C.Lanes ? Row.Strand[K % 3] + 0.8 * Row.Half * Wander : (K - 6.5) / 6.5 * (C.Edge * 0.95) + 16 * Wander;
		const double Swing = C.Lanes ? (0.15 + 0.35 * A) * Row.Half : 2.5 + 7 * A, Long = 42 + 50 * B;
		const double Angle = 2 * RiderSim::Pi * (X / Long + A * 9 + 0.35 * Slope::Patches(X / 70 + K, 71));
		// The line goes across the slope in a turn, so measure at a right angle to it.
		const double Lean = Swing * 2 * RiderSim::Pi / Long * std::cos(Angle);
		Row.Track[K] = static_cast<float>(Middle + Swing * std::sin(Angle));
		Row.Thin[K] = static_cast<float>(1 / std::sqrt(1 + Lean * Lean));
		Row.Clear[K] = static_cast<float>(0.35 + 0.65 * Slope::Smooth((Slope::Patches(X / 45 + K * 9, K + 30.5) - 0.3) / 0.3));
	}
	return Row;
}

/** All details of one point. Only for the game thread. */
struct Detail
{
	double Off = 0;
	Piste Snow;
	OldTracks Old;
};

inline Detail DetailAt(double X, double Y)
{
	constexpr double First = -60;
	static std::vector<std::vector<DetailRow>> Courses(Slope::All().size());
	const Slope::Course& C = Slope::Active();
	std::vector<DetailRow>& Rows = Courses[static_cast<size_t>(Slope::Selected())];
	if (Rows.empty())
	{
		const int Count = static_cast<int>(C.Length() - First) + 60;
		for (int I = 0; I < Count; ++I) Rows.push_back(MakeDetailRow(C, First + I));
	}
	const double At = std::clamp(X - First, 0.0, static_cast<double>(Rows.size()) - 1.001);
	const size_t I = static_cast<size_t>(At);
	const double T = At - static_cast<double>(I);
	const DetailRow &A = Rows[I], &B = Rows[I + 1];
	const auto Between = [T](float V, float W) { return V + (W - V) * T; };

	Detail D;
	D.Off = Y - Slope::Center(X);
	const double Side = D.Off - Between(A.Line, B.Line), Edge = Side > 0 ? Between(A.Right, B.Right) : Between(A.Left, B.Left);
	D.Snow = {Slope::Smooth((Edge - std::abs(Side)) / 3.0 + 0.5) * Slope::Smooth((C.Finish + 260 - X) / 80), Side / LaneWidth};
	if (C.Lanes)
	{
		double Best = 1e9;
		for (int K = 0; K < 3; ++K)
		{
			const double Now = D.Off - Between(A.Strand[K], B.Strand[K]);
			if (std::abs(Now) < std::abs(Best)) Best = Now;
		}
		const double Uneven = 1.6 * (Slope::Patches(X / 9 + 700, Best > 0 ? 3.5 : 8.5) - 0.5);
		D.Snow = {Slope::Smooth((Between(A.Half, B.Half) - 0.5 + Uneven - std::abs(Best)) / 2.0 + 0.5) * Slope::Smooth((C.Finish + 260 - X) / 80), Best / LaneWidth};
	}
	constexpr double Width = 0.75;
	for (int K = 0; K < DetailRow::Tracks; ++K)
	{
		const double Away = (D.Off - Between(A.Track[K], B.Track[K])) * A.Thin[K] / Width;
		if (std::abs(Away) > 2.5) continue;
		const double Part = Between(A.Clear[K], B.Clear[K]) * std::exp(-Away * Away);
		D.Old.Deep = std::max(D.Old.Deep, Part);
		D.Old.Across += 0.42 * Away * Part / Width;
	}
	return D;
}

/** Slope of the small shapes of the machine: a low ridge between two lanes, and a step down to the prepared snow. Only for light. */
inline Vec PisteShape(double X, const Piste& P)
{
	const double Part = P.Lane + 0.5 - std::floor(P.Lane + 0.5) - 0.5; // -0.5 to 0.5, 0 in the middle of a lane.
	const double Near = std::max(0.0, 1 - (0.5 - std::abs(Part)) * LaneWidth / 1.2);
	const double Ridge = (Part > 0 ? 1 : -1) * 0.20 * Near * P.Packed * (0.4 + 0.9 * Slope::Patches(X / 14 + 900, std::floor(P.Lane + 0.5) + 900));
	const double Step = (P.Lane > 0 ? 1 : -1) * 0.75 * P.Packed * (1 - P.Packed);
	return {0, Ridge + Step, 0};
}

/** Prepared snow is a little darker, and each lane has another tone, because the machine goes up and down. Deep snow is bright with blue hollows. */
inline Color SnowDetail(double X, double Y, const Detail& D, const Color& In)
{
	const double Use = Slope::Smooth((100 - std::abs(D.Off)) / 20);
	if (Use <= 0) return In;
	const Piste& P = D.Snow;
	const int Lane = static_cast<int>(std::floor(P.Lane + 0.5));
	const double Tone = ((Lane & 1) ? 0.065 : -0.065) + 0.06 * (Slope::Patches(X / 60 + 40, Lane * 3.0) - 0.5);
	const double Packed = 0.85 + Tone;
	const double Hollow = Slope::Smooth((Slope::Patches(X / 9 + 300, Y / 6 + 700) * 0.6 + Slope::Patches(X / 31 + 300, Y / 19 + 700) * 0.4 - 0.45) / 0.25);
	const double Old = D.Old.Deep;
	const auto Part = [&](double PackedValue, double Low, double High, double Pressed) {
		return static_cast<float>((1 - Use * Pressed * Old) * (1 + Use * (PackedValue * P.Packed + (Low + (High - Low) * Hollow) * (1 - P.Packed) - 1)));
	};
	return {In.R * Part(Packed * 0.985, 0.80, 1.04, 0.30), In.G * Part(Packed, 0.87, 1.04, 0.23), In.B * Part(Packed * 1.02, 0.96, 1.02, 0.13), In.A};
}

/** Colour of the visible snow: tint, rock and the details of the course. */
inline Color SnowColor(double X, double Y, const Vec& Normal);
inline Color ShownColor(double X, double Y, const Vec& Normal) { return SnowDetail(X, Y, DetailAt(X, Y), SnowColor(X, Y, Normal)); }

/** Slope normal for display. It does not mix the ramp and the drop at a lip. */
inline Vec ShadeNormal(double X, double Y)
{
	for (const Slope::Ramp& Ramp : Slope::Active().Ramps)
	{
		const double U = X - Ramp.Lip();
		if (U > -0.3 && U <= 0.5) { X -= U + 0.3; break; }
		if (U > 0.5 && U < Slope::DropLength + 0.3) { X += Slope::DropLength + 0.3 - U; break; }
	}
	X = Slope::TunnelLightX(X, Y);
	const Vec N = Slope::Normal(X, Y);
	if (!Slope::Active().Land) return N;
	const Detail D = DetailAt(X, Y);
	const Piste& P = D.Snow;
	// The wind shapes the deep snow, and the machine makes the course smooth.
	const Vec W = WindShape(X, Y) * (1.9 - 1.5 * P.Packed) + PisteShape(X, P) + Vec{0, D.Old.Across * 1.1, 0};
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
	double Foot = Slope::Smooth((Off - 56) / 20);
	if (C.Lanes && Off < 76 && X > 0 && X < C.Finish) Foot = Slope::Smooth((Slope::LaneGap(*C.Lanes, X, Y - Slope::Center(X)) - 0.5) / 3);
	if (Steep < 0.7 || Foot <= 0) return Out;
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
	double Bare = Slope::Smooth((Steep - 1.75 + 1.6 * Break) / 0.35);
	// Beside the lanes, each place above 45 degrees can be rock and ice: the material puts snow on its ledges.
	if (C.Lanes) Bare = std::max(Bare, Slope::Smooth((Steep - 0.85) / 0.25) * (1 - Slope::Smooth((Off - 80) / 60)));
	Out.A = static_cast<float>(Bare * Foot);
	return Out;
}

inline void AddPoint(Mesh& M, double X, double Y)
{
	M.Points.push_back({X, Y, Slope::Height(X, Y)});
	M.Normals.push_back(ShadeNormal(X, Y));
	M.Colors.push_back(ShownColor(X, Y, M.Normals.back()));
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

/** The snow of a fine tile without tracks. */
struct TileGround
{
	std::vector<double> Heights, SlopesX, SlopesY;
	std::vector<Color> Colors;
};

/** Calculates each second point, and the points between them from their neighbours: a new tile must not stop the game. */
inline TileGround MakeTileGround(double X0, double Y0)
{
	using SnowTrack::Points;
	static_assert(SnowTrack::Cells % (2 * TileCells) == 0, "The 1 m points must be calculated points.");
	TileGround G;
	constexpr size_t Count = static_cast<size_t>(Points * Points);
	G.Heights.resize(Count); G.SlopesX.resize(Count); G.SlopesY.resize(Count); G.Colors.resize(Count);
	const auto At = [](int I, int J) { return static_cast<size_t>(I * Points + J); };
	const auto Middle = [&G](size_t To, size_t A, size_t B)
	{
		G.Heights[To] = (G.Heights[A] + G.Heights[B]) * 0.5;
		G.SlopesX[To] = (G.SlopesX[A] + G.SlopesX[B]) * 0.5;
		G.SlopesY[To] = (G.SlopesY[A] + G.SlopesY[B]) * 0.5;
		const Color &C = G.Colors[A], &D = G.Colors[B];
		G.Colors[To] = {(C.R + D.R) * 0.5f, (C.G + D.G) * 0.5f, (C.B + D.B) * 0.5f, (C.A + D.A) * 0.5f};
	};
	for (int I = 0; I < Points; I += 2)
	{
		for (int J = 0; J < Points; J += 2)
		{
			const double X = X0 + I * SnowTrack::CellSize, Y = Y0 + J * SnowTrack::CellSize;
			const Vec N = ShadeNormal(X, Y);
			G.Heights[At(I, J)] = TileHeight(X0, Y0, I, J);
			G.SlopesX[At(I, J)] = N.X / N.Z;
			G.SlopesY[At(I, J)] = N.Y / N.Z;
			G.Colors[At(I, J)] = ShownColor(X, Y, N);
		}
		for (int J = 1; J < Points; J += 2) Middle(At(I, J), At(I, J - 1), At(I, J + 1));
	}
	for (int I = 1; I < Points; I += 2)
	{
		for (int J = 0; J < Points; ++J) Middle(At(I, J), At(I - 1, J), At(I + 1, J));
	}
	return G;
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

/** Order of one group of mountains. The engine does not draw the groups behind the camera. */
inline int GroupOf(const Vec& A, const Vec& B, const Vec& C)
{
	const auto Part = [](double V, double First) { return std::clamp(static_cast<int>(std::floor((V / 3 - First) / 5120)), 0, 3); };
	return Part(A.X + B.X + C.X, Slope::Mountains::X0) * 4 + Part(A.Y + B.Y + C.Y, Slope::Mountains::Off0);
}

/** The mountains around the bands, down to the far horizon. Empty for a course without Land. */
inline FarMesh MakeFar()
{
	FarMesh M;
	const Slope::Course& C = Slope::Active();
	const Slope::Terrain* T = C.Land.get();
	if (!T) return M;
	const Slope::Mountains* Peaks = T->Peaks.get();
	const int Rows = static_cast<int>(T->FarX.size()), Columns = static_cast<int>(T->FarY.size());
	const int Bands = BandCount();
	const double EndX = StartX + Bands * BandCells;

	// The far cells from Row0 to Row1 and Column0 to Column1 make room for the bands.
	int Row0 = 0, Row1 = Rows - 1, Column0 = 0, Column1 = Columns - 1;
	while (T->FarX[static_cast<size_t>(Row0 + 1)] <= StartX - 15) ++Row0;
	while (T->FarX[static_cast<size_t>(Row1 - 1)] >= EndX + 15) --Row1;
	while (T->FarY[static_cast<size_t>(Column0 + 1)] <= -Slope::Terrain::Half + 3) ++Column0;
	while (T->FarY[static_cast<size_t>(Column1 - 1)] >= Slope::Terrain::Half - 3) --Column1;

	// The part of this grid that is used. With Peaks, it only fills their hole.
	int First0 = 0, Last0 = Rows - 1, First1 = 0, Last1 = Columns - 1;
	if (Peaks)
	{
		constexpr double Free = 9; // Room for the triangles between the two meshes.
		while (T->FarX[static_cast<size_t>(First0)] < Free - Slope::Mountains::Hole) ++First0;
		while (T->FarX[static_cast<size_t>(Last0)] > Peaks->HoleEnd - Free) --Last0;
		while (T->FarY[static_cast<size_t>(First1)] < Free - Slope::Mountains::Hole) ++First1;
		while (T->FarY[static_cast<size_t>(Last1)] > Slope::Mountains::Hole - Free) --Last1;
	}
	const int Wide = Last1 - First1 + 1;
	const auto Index = [Wide, First0, First1](int I, int J) { return (I - First0) * Wide + J - First1; };
	for (int I = First0; I <= Last0; ++I)
	{
		for (int J = First1; J <= Last1; ++J)
		{
			const double X = T->FarX[static_cast<size_t>(I)];
			M.Points.push_back({X, Slope::FarLine(*T, X, Slope::Center(X), static_cast<size_t>(J)), T->Far[static_cast<size_t>(I * Columns + J)]});
			const bool bHole = I >= Row0 && I < Row1 && J >= Column0 && J < Column1;
			if (bHole || I == Last0 || J == Last1) continue;
			const int A = Index(I, J), Down = A + Wide;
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

	const int EndPoints = static_cast<int>(M.Points.size()); // Up to here, all points belong to the ground beside the bands.
	if (Peaks)
	{
		for (const Slope::Mountains::Point& P : Peaks->Points)
		{
			const double X = Peaks->X(P);
			M.Points.push_back({X, Slope::FarOffset(Peaks->Off(P), Slope::Center(X)), Peaks->Z(P)});
		}
		// The border of the hole, and the triangles between it and the ground beside the bands.
		std::vector<int> HoleLeft, HoleRight, HoleTop, HoleBottom, GridLeft, GridRight, GridTop, GridBottom;
		constexpr double Hole = Slope::Mountains::Hole;
		for (size_t K = 0; K < Peaks->Points.size(); ++K)
		{
			const double X = Peaks->X(Peaks->Points[K]), Off = Peaks->Off(Peaks->Points[K]);
			const int Point = EndPoints + static_cast<int>(K);
			if (X >= -Hole && X <= Peaks->HoleEnd && std::abs(Off) == Hole) (Off < 0 ? HoleLeft : HoleRight).push_back(Point);
			if (std::abs(Off) <= Hole && (X == -Hole || X == Peaks->HoleEnd)) (X < 0 ? HoleTop : HoleBottom).push_back(Point);
		}
		for (int I = First0; I <= Last0; ++I) { GridLeft.push_back(Index(I, First1)); GridRight.push_back(Index(I, Last1)); }
		for (int J = First1; J <= Last1; ++J) { GridTop.push_back(Index(First0, J)); GridBottom.push_back(Index(Last0, J)); }
		const auto Fill = [&](std::vector<int>& Outer, const std::vector<int>& Inner, bool bAlongX, bool bFlip) {
			std::sort(Outer.begin(), Outer.end(), [&M, bAlongX](int A, int B) {
				const Vec &P = M.Points[static_cast<size_t>(A)], &Q = M.Points[static_cast<size_t>(B)];
				return bAlongX ? P.X < Q.X : P.Y < Q.Y;
			});
			Join(M, Outer, Inner, Keys(Outer, bAlongX), Keys(Inner, bAlongX), bFlip);
		};
		Fill(HoleLeft, GridLeft, true, false);
		Fill(HoleRight, GridRight, true, true);
		Fill(HoleTop, GridTop, false, true);
		Fill(HoleBottom, GridBottom, false, false);
		M.Groups.push_back(static_cast<int>(M.Triangles.size()));
		std::vector<std::vector<int>> Parts(16);
		for (const Slope::Mountains::Triangle& Face : Peaks->Triangles)
		{
			const int A = EndPoints + Face.A, B = EndPoints + Face.B, D = EndPoints + Face.C;
			const auto Place = [&M](int K) -> const Vec& { return M.Points[static_cast<size_t>(K)]; };
			std::vector<int>& Part = Parts[static_cast<size_t>(GroupOf(Place(A), Place(B), Place(D)))];
			Part.insert(Part.end(), {A, B, D});
		}
		for (const std::vector<int>& Part : Parts)
		{
			M.Triangles.insert(M.Triangles.end(), Part.begin(), Part.end());
			if (!Part.empty()) M.Groups.push_back(static_cast<int>(M.Triangles.size()));
		}
	}
	else
	{
		M.Groups.push_back(static_cast<int>(M.Triangles.size()));
	}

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
		const bool bBand = static_cast<int>(K) >= FarPoints && static_cast<int>(K) < EndPoints;
		N = bBand ? ShadeNormal(P.X, P.Y) : N.Size() > 0 ? N.Unit() : Vec{0, 0, 1};
		M.Colors.push_back(ShownColor(P.X, P.Y, N));
		M.Pictures.push_back({Slope::Mountains::PictureX(P.X) - 0.5, Slope::Mountains::PictureY(P.Y) - 0.5});
		M.Detail.push_back(static_cast<int>(K) < EndPoints ? 0.f : static_cast<float>(Slope::Smooth(Peaks->Outside(P.X, Peaks->Off(Peaks->Points[K - static_cast<size_t>(EndPoints)])) / 90)));
	}
	return M;
}

/**
 * One group of MakeFar as a mesh of its own. With bPictures, the alpha of a colour is Detail and not the amount of rock:
 * M_Mountain gets the rock, the snow and the ice from its pictures.
 */
inline Mesh FarGroup(const FarMesh& All, size_t Group, bool bPictures, std::vector<Slope::Point>& Pictures)
{
	Mesh M;
	Pictures.clear();
	std::vector<int> Known(All.Points.size(), -1);
	for (int K = Group == 0 ? 0 : All.Groups[Group - 1]; K < All.Groups[Group]; ++K)
	{
		const size_t From = static_cast<size_t>(All.Triangles[static_cast<size_t>(K)]);
		if (Known[From] < 0)
		{
			Known[From] = static_cast<int>(M.Points.size());
			M.Points.push_back(All.Points[From]);
			M.Normals.push_back(All.Normals[From]);
			M.Colors.push_back(All.Colors[From]);
			if (bPictures) M.Colors.back().A = All.Detail[From];
			Pictures.push_back(All.Pictures[From]);
		}
		M.Triangles.push_back(Known[From]);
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

/** Light of a low sun on a cloud, 0 to 1. Light goes through the cloud, so the dark side is soft. */
inline double CloudLight(const Vec& Normal, const Vec& ToSun)
{
	return std::clamp(0.10 + 1.5 * Normal.Dot(ToSun), 0.0, 1.0);
}

/**
 * The top of the cloud in the valley, if the course has one: soft hills of cloud. The alpha of the colour is the opacity:
 * it goes to 0 where the land comes out, and at the far end. R is a random tone. The far triangles come first, as seen from
 * the course, because a translucent mesh has no other order.
 */
inline Mesh MakeCloudSea()
{
	Mesh M;
	const Slope::Course& C = Slope::Active();
	if (C.CloudSea >= 0) return M;
	constexpr int Rings = 110, Spokes = 200;
	std::vector<int> Cells;
	const double MiddleX = C.Finish * 0.6, MiddleY = Slope::Center(MiddleX) + 1400;
	const auto Puff = [](double X, double Y, double Size, double Seed) {
		const double N = 2 * Slope::Patches(X / Size + Seed, Y / Size + Seed) - 1;
		return 1 - N * N; // Round tops with narrow valleys between them.
	};
	const auto Top = [&](double X, double Y) {
		const double Turned = 0.8 * X + 0.6 * Y, Other = 0.8 * Y - 0.6 * X;
		return C.CloudSea + 120 * (Slope::Patches(X / 1700 + 5, Y / 1300 + 5) - 0.5) + 110 * Puff(Turned, Other, 620, 20) + 60 * Puff(X, Y, 280, 40) - 110;
	};
	for (int I = 0; I <= Rings; ++I)
	{
		const double Part = static_cast<double>(Rings - I) / Rings, Away = 9500 * Part * (0.30 + 0.70 * Part);
		for (int J = 0; J <= Spokes; ++J)
		{
			const double Turn = 2 * RiderSim::Pi * (J % Spokes) / Spokes;
			const double X = MiddleX + Away * std::cos(Turn), Y = MiddleY + Away * std::sin(Turn), Z = Top(X, Y);
			const double E = 20 + Away / 200;
			M.Points.push_back({X, Y, Z});
			M.Normals.push_back(Vec{(Top(X - E, Y) - Top(X + E, Y)) / (2 * E), (Top(X, Y - E) - Top(X, Y + E)) / (2 * E), 1}.Unit());
			const double Over = Slope::Smooth((Z - Slope::Height(X, Y)) / 70) * Slope::Smooth((1 - Part) / 0.15);
			const float Tone = static_cast<float>(Slope::Patches(X / 600 + 90, Y / 450 + 90));
			M.Colors.push_back({Tone, Tone, Tone, static_cast<float>(Over)});
			if (I == Rings || J == Spokes) continue;
			Cells.push_back(I * (Spokes + 1) + J);
		}
	}
	// The valley is ahead and on the right.
	const auto Far = [&M](int K) { const Vec& P = M.Points[static_cast<size_t>(K)]; return 0.6 * P.X + 0.8 * P.Y; };
	std::sort(Cells.begin(), Cells.end(), [&Far](int A, int B) { return Far(A) > Far(B); });
	for (const int A : Cells)
	{
		const int In = A + Spokes + 1;
		M.Triangles.insert(M.Triangles.end(), {A, In, A + 1, A + 1, In, In + 1});
	}
	return M;
}
}
