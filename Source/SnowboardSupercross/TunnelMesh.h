#pragma once

// The look of the ice tunnels: points, triangles and light. Plain C++ with no Unreal types, tested by Tests/TunnelTest.cpp.
// Units: metres. Tunnels.h has the shape that a rider feels. The visible ice is always a little outside of it.
//
// It is dark below the snow, and the exposure of the game is fixed. So the cave has its own light: Light() calculates it for
// each point, and M_IceCave only shows it. The colour of a point is the root of its light / MaxLight, because Unreal keeps 8 bits.
// The parts outside use the normal materials M_Ice and M_Snow.

#include <array>

#include "CourseMesh.h"

namespace TunnelMesh
{
namespace Slope = RiderSim::Slope;
using CourseMesh::Color;
using CourseMesh::Mesh;
using RiderSim::Vec;

constexpr double MaxLight = 3.0;   // Scripts/make_materials.py and Tools/preview/scene.py have the same number.
constexpr double FloorDown = 0.11; // The visible floor is below the riding height: the board goes into the snow by this much.

/** The meshes of one tunnel. */
struct Parts
{
	Mesh Cave;  // M_IceCave. Colour: light. Alpha: 0 = ice, 1 = snow, paint or lamp.
	Mesh Beams; // Light in the air. M_FxStreak, or nothing.
	Mesh Ice;   // M_Ice, outside.
	Mesh Snow;  // M_Snow, outside.
};

inline Vec Cross(const Vec& U, const Vec& V) { return {U.Y * V.Z - U.Z * V.Y, U.Z * V.X - U.X * V.Z, U.X * V.Y - U.Y * V.X}; }

/** A fixed random number from 0 to 1. */
inline double Chance(int A, int B)
{
	uint32_t H = static_cast<uint32_t>(A) * 73856093u ^ static_cast<uint32_t>(B) * 83492791u ^ 2654435761u;
	H = (H ^ (H >> 15)) * 2246822519u;
	H = (H ^ (H >> 13)) * 3266489917u;
	return ((H ^ (H >> 16)) & 0xffffffu) / 16777216.0;
}

// ---------------------------------------------------------------- Colours and light

struct Tone
{
	double R = 0, G = 0, B = 0;
	Tone operator+(const Tone& O) const { return {R + O.R, G + O.G, B + O.B}; }
	Tone operator*(const Tone& O) const { return {R * O.R, G * O.G, B * O.B}; }
	Tone operator*(double K) const { return {R * K, G * K, B * K}; }
};

inline Color Shown(const Tone& L, double Kind)
{
	const auto Root = [](double V) { return static_cast<float>(std::sqrt(std::clamp(V / MaxLight, 0.0, 1.0))); };
	return {Root(L.R), Root(L.G), Root(L.B), static_cast<float>(Kind)};
}

/** The colours of the tunnels of a course. */
struct Style { Tone Dark, Thin, Lamp, PaintA, PaintB; };

inline Style StyleOf(int Course)
{
	switch (Course)
	{
	case 1: return {{0.030, 0.105, 0.175}, {0.16, 0.52, 0.62}, {1.00, 0.50, 0.15}, {1.00, 0.36, 0.04}, {1.00, 0.72, 0.10}}; // Warm lanterns below the wood.
	case 2: return {{0.018, 0.090, 0.200}, {0.08, 0.50, 0.78}, {0.12, 0.72, 1.00}, {0.00, 0.62, 1.00}, {1.00, 0.06, 0.42}}; // Cold and electric.
	case 3: return {{0.022, 0.085, 0.180}, {0.12, 0.44, 0.72}, {1.00, 0.40, 0.12}, {1.00, 0.12, 0.04}, {0.95, 0.90, 0.80}}; // Red lamps of the mountain rescue.
	default: return {{0.040, 0.070, 0.190}, {0.20, 0.42, 0.80}, {1.00, 0.56, 0.22}, {0.48, 0.14, 1.00}, {1.00, 0.50, 0.08}}; // Lanterns and violet evening light.
	}
}

struct Lamp { Vec At; Tone Light; double Side = 1; };
/** A place where the roof is thin and the sun comes in. To = where its light meets the floor. */
struct Window { Vec At, To; double Size = 1; };

struct Plan
{
	const Slope::Tunnel* T = nullptr;
	int Seed = 0;
	Style Look;
	std::vector<Lamp> Lamps;
	std::vector<Window> Windows;
};

/** A place in the cross-section of a tunnel. */
inline Vec Place(const Slope::Tunnel& T, double X, double A, double Up) { return {X, Slope::TunnelMiddle(T, X) + A, Slope::TunnelFloor(T, X) + Up}; }

inline Plan MakePlan(int Course, int Index)
{
	Plan P;
	const Slope::Tunnel& T = Slope::All()[static_cast<size_t>(Course)].Tunnels[static_cast<size_t>(Index)];
	P.T = &T;
	P.Seed = Course * 16 + Index;
	P.Look = StyleOf(Course);
	int Count = 0;
	// Lamps hang on the walls, on one side and then on the other.
	for (double X = T.Mouth + 9; X < T.Exit - 8; X += 11.5, ++Count)
	{
		const double Side = Count % 2 ? 1 : -1, Up = 3.5;
		P.Lamps.push_back({Place(T, X, Side * (Slope::TunnelSpace(T, Up) - 0.25), Up), P.Look.Lamp * 0.95, Side});
	}
	Count = 0;
	for (double X = T.Mouth + 21; X < T.Exit - 14; X += 17 + 8 * Chance(P.Seed, Count), ++Count)
	{
		// Beside the middle, so that the camera does not go through the light in the air.
		const double A = (Count % 2 ? 1 : -1) * (0.22 + 0.12 * Chance(P.Seed, 40 + Count)) * T.Width;
		const Vec At = Place(T, X, A, Slope::TunnelRoof(T, A));
		const double End = X + 2.6, B = A * (0.75 + 0.2 * Chance(P.Seed, 80 + Count));
		P.Windows.push_back({At, Place(T, End, B, 0), 1.0 + 0.7 * Chance(P.Seed, 60 + Count)});
	}
	return P;
}

/** The plans of the active course. */
inline const Plan& PlanOf(int Index)
{
	static const std::vector<std::vector<Plan>> List = [] {
		std::vector<std::vector<Plan>> Out;
		for (int Course = 0; Course < static_cast<int>(Slope::All().size()); ++Course)
		{
			Out.emplace_back();
			for (int K = 0; K < static_cast<int>(Slope::All()[static_cast<size_t>(Course)].Tunnels.size()); ++K) Out.back().push_back(MakePlan(Course, K));
		}
		return Out;
	}();
	return List[static_cast<size_t>(Slope::Selected())][static_cast<size_t>(Index)];
}

/** The light that arrives at a point. N = the direction that the surface looks to, length 1. */
inline Tone Arrives(const Plan& P, const Vec& At, const Vec& N)
{
	const Slope::Tunnel& T = *P.T;
	const auto Facing = [&N](const Vec& To, double Soft) { return Soft + (1 - Soft) * std::max(0.0, N.Dot(To.Unit())); };
	// Blue light comes through the ice from everywhere, and a little more from above.
	Tone L = P.Look.Dark * (0.36 + 0.20 * N.Z);
	// Day at the two ends.
	// As bright as snow in the shade: the roof keeps the sun out. So there is no bright edge at the mouth.
	const Tone Day{0.30, 0.37, 0.50};
	const double In = std::max(0.0, At.X - T.Mouth), Out = std::max(0.0, T.Exit - At.X);
	L = L + Day * ((At.X < T.Mouth ? 0.62 + 0.03 * std::min(8.0, T.Mouth - At.X) : 0.62 * std::exp(-In / 7)) * (0.72 + 0.28 * N.Z - 0.12 * N.X));
	L = L + Day * (0.70 * std::exp(-Out / 8) * (0.70 + 0.30 * N.X));
	for (const Window& W : P.Windows)
	{
		if (std::abs(At.X - W.At.X) > 16) continue;
		const Vec Way = W.To - W.At, D = At - W.At;
		const double Long = Way.Size(), Along = std::clamp(D.Dot(Way) / (Long * Long), 0.0, 1.0);
		const double Off = (D - Way * Along).Size(), Wide = W.Size * (0.75 + 0.35 * Along);
		// The spot of sun on the floor, and the soft light around it.
		L = L + Tone{1.05, 1.02, 0.88} * (1.35 * Slope::Smooth((1.35 - Off / Wide) / 0.6) * Slope::Smooth((Along - 0.45) / 0.4) * Facing(Way * -1, 0.1));
		const Vec Up = W.At - At, Down = W.To - At;
		L = L + Tone{0.45, 0.90, 1.0} * (0.40 * Facing(Up, 0.12) / (1 + Up.Dot(Up) / 5.0));
		L = L + Tone{0.85, 0.95, 1.0} * (0.34 * Facing(Down, 0.10) / (1 + Down.Dot(Down) / 4.0));
	}
	for (const Lamp& One : P.Lamps)
	{
		const Vec To = One.At - At;
		const double Square = To.Dot(To);
		if (Square < 400) L = L + One.Light * (1.00 * Facing(To, 0.12) / (1 + Square / 4.0) * Slope::Smooth((20 - std::sqrt(Square)) / 8));
	}
	return L;
}

/** Snow spreads the light, so it is less blue than the ice around it. */
inline Tone OnWhite(const Tone& L)
{
	const double Grey = 0.25 * L.R + 0.55 * L.G + 0.20 * L.B;
	return L * 0.62 + Tone{0.94, 1.0, 1.06} * (0.46 * Grey);
}

/** What the snow on the floor shows. Pressed: 0 to 1, in the groove of a board. */
inline Color SnowLight(int Index, const Vec& At, const Vec& N, double Pressed)
{
	const Tone White{1.10 - 0.28 * Pressed, 1.16 - 0.24 * Pressed, 1.22 - 0.16 * Pressed}; // As the snow in IceLight().
	return Shown(OnWhite(Arrives(PlanOf(Index), At, N)) * White, 1);
}

// ---------------------------------------------------------------- Helpers for meshes

inline int Point(Mesh& M, const Vec& P, const Vec& N, const Color& C)
{
	M.Points.push_back(P);
	M.Normals.push_back(N);
	M.Colors.push_back(C);
	return static_cast<int>(M.Points.size()) - 1;
}

/** A triangle with its front to the side of To. */
inline void Triangle(Mesh& M, int A, int B, int C, const Vec& To)
{
	const auto P = [&M](int K) { return M.Points[static_cast<size_t>(K)]; };
	const Vec Face = Cross(P(C) - P(A), P(B) - P(A));
	if (Face.Dot(Face) < 1e-12) return;
	if (Face.Dot(To) < 0) std::swap(B, C);
	M.Triangles.insert(M.Triangles.end(), {A, B, C});
}

inline void Quad(Mesh& M, int A, int B, int C, int D, const Vec& To)
{
	Triangle(M, A, B, C, To);
	Triangle(M, A, C, D, To);
}

/** Soft normals from the triangles, for the points from First on. */
inline void MakeNormals(Mesh& M, size_t First, size_t FirstTriangle)
{
	for (size_t K = First; K < M.Points.size(); ++K) M.Normals[K] = {};
	for (size_t K = FirstTriangle; K < M.Triangles.size(); K += 3)
	{
		const auto P = [&](size_t N) { return M.Points[static_cast<size_t>(M.Triangles[K + N])]; };
		const Vec Face = Cross(P(2) - P(0), P(1) - P(0));
		for (size_t N = 0; N < 3; ++N) { Vec& Out = M.Normals[static_cast<size_t>(M.Triangles[K + N])]; Out = Out + Face; }
	}
	for (size_t K = First; K < M.Points.size(); ++K) M.Normals[K] = M.Normals[K].Size() > 1e-9 ? M.Normals[K].Unit() : Vec{0, 0, 1};
}

/** Gives each triangle its own points, so that the ice has flat faces. */
inline void MakeFlat(Mesh& M)
{
	Mesh Out;
	for (size_t K = 0; K + 2 < M.Triangles.size(); K += 3)
	{
		const auto At = [&](size_t N) { return static_cast<size_t>(M.Triangles[K + N]); };
		const Vec N = Cross(M.Points[At(2)] - M.Points[At(0)], M.Points[At(1)] - M.Points[At(0)]).Unit();
		for (size_t C = 0; C < 3; ++C) Out.Triangles.push_back(Point(Out, M.Points[At(C)], N, M.Colors[At(C)]));
	}
	M = Out;
}

inline Color SnowOutside(double X, double Y, const Vec& N)
{
	Color C = CourseMesh::ShownColor(X, Y, N);
	C.A = 0;
	return C;
}

/** A sheet of points. At(I, J) gives the place, and To(I, J) the side that it looks to. */
template <typename Get, typename Side>
void Sheet(Mesh& M, int Rows, int Columns, const Get& At, const Side& To, const Color& C)
{
	const int Base = static_cast<int>(M.Points.size());
	const size_t First = M.Points.size(), FirstTriangle = M.Triangles.size();
	for (int I = 0; I <= Rows; ++I)
		for (int J = 0; J <= Columns; ++J) Point(M, At(I, J), {}, C);
	for (int I = 0; I < Rows; ++I)
		for (int J = 0; J < Columns; ++J)
		{
			const int A = Base + I * (Columns + 1) + J, B = A + Columns + 1;
			Quad(M, A, A + 1, B + 1, B, To(I, J));
		}
	MakeNormals(M, First, FirstTriangle);
}

// ---------------------------------------------------------------- The cave

/** Water and warm air melt round shells into the ice: 0 at the sharp edges, 1 in the middle of a shell. */
inline double Shells(double U, double V, int Seed)
{
	const double IU = std::floor(U), IV = std::floor(V);
	double Near = 9, Second = 9;
	for (int I = -1; I <= 1; ++I)
		for (int J = -1; J <= 1; ++J)
		{
			const int A = static_cast<int>(IU) + I, B = static_cast<int>(IV) + J;
			const double DU = A + 0.15 + 0.7 * Chance(A * 131 + Seed, B) - U, DV = B + 0.15 + 0.7 * Chance(A * 131 + Seed, B + 5000) - V;
			const double D = std::sqrt(DU * DU + DV * DV);
			if (D < Near) { Second = Near; Near = D; }
			else Second = std::min(Second, D);
		}
	return Slope::Smooth((Second - Near) / 0.75);
}

constexpr int RingFloor = 16, RingArc = 10, RingRoof = 34, RingPoints = RingFloor + 2 * RingArc + RingRoof;

constexpr double RingStep = 0.36;

/** One point of the cross-section. It starts at the left end of the flat floor and goes round to the right. */
struct RingPoint { double A = 0, Up = 0, NA = 0, NZ = 1, Wall = 0; }; // NA, NZ: into the tunnel. Wall: 0 = floor, 1 = ice that no board touches.

inline RingPoint RingAt(const Slope::Tunnel& T, int K)
{
	const double Flat = Slope::TunnelFlat(T), Round = Slope::TunnelRound(T);
	K = (K % RingPoints + RingPoints) % RingPoints;
	if (K <= RingFloor) return {-Flat + 2 * Flat * K / RingFloor, 0, 0, 1, 0};
	const auto Arc = [&](double Part, double Side) {
		const double Angle = Part * RiderSim::Pi / 2, S = std::sin(Angle), C = std::cos(Angle);
		return RingPoint{Side * (Flat + Round * S), Round * (1 - C), -Side * S, C, Slope::Smooth((Part - 0.66) / 0.3)};
	};
	if (K <= RingFloor + RingArc) return Arc(static_cast<double>(K - RingFloor) / RingArc, 1);
	if (K >= RingFloor + RingArc + RingRoof) return Arc(static_cast<double>(RingPoints - K) / RingArc, -1);
	const double Angle = RiderSim::Pi * (K - RingFloor - RingArc) / RingRoof, Tall = T.High - Round, Half = T.Width / 2;
	const double Long = std::hypot(Tall * std::cos(Angle), Half * std::sin(Angle));
	return {Half * std::cos(Angle), Round + Tall * std::sin(Angle), -Tall * std::cos(Angle) / Long, -Half * std::sin(Angle) / Long, 1};
}

/** A stronger N: the light then shows the small shapes of the ice. Even = the direction without them. */
inline Vec Bent(const Vec& N, const Vec& Even, double K) { return (Even + (N - Even) * K).Unit(); }

/** The colour of the ice at a place of the wall. Dish: from Shells(). The edges between the shells are thin and bright. */
inline Color IceLight(const Plan& P, const Vec& At, const Vec& N, double Up, double Dish, double& Kind)
{
	const Slope::Tunnel& T = *P.T;
	const Tone L = Arrives(P, At, N);
	const double Along = At.X + 100 * P.Seed;
	// Old ice lies in layers, clear blue and white with air.
	const double Layer = Slope::Patches(Along / 14, Up * 1.4 + 0.4 * Slope::Patches(Along / 5, 7.5) + 20);
	const double Milk = Slope::Smooth((Layer - 0.45) / 0.35);
	const Tone Clear{0.20, 0.50, 0.72}, White{0.62, 0.84, 0.98};
	Tone Out = L * (Clear * (1 - Milk) + White * Milk) * (0.62 + 0.22 * Dish + 1.1 * std::pow(1 - Dish, 4));
	// Thin places glow. There are more of them near the roof.
	const double High = std::clamp(Up / T.High, 0.0, 1.0);
	const double Thin = Slope::Smooth((Slope::Patches(Along / 6.5 + 40, Up / 3.2 + (At.Y - Slope::TunnelMiddle(T, At.X)) / 5 + 40) - 0.52 + 0.20 * High) / 0.35);
	Out = Out + P.Look.Thin * (Thin * (0.02 + 0.13 * High) * (0.55 + 1.2 * std::pow(1 - Dish, 3)));
	for (const Window& W : P.Windows)
	{
		const double D = (At - W.At).Size() / W.Size;
		if (D > 4) continue;
		Out = Out + Tone{0.75, 1.25, 1.30} * (Slope::Smooth((1.5 - D) / 0.8) * (0.62 + 0.38 * Dish)) + Tone{0.05, 0.42, 0.58} * (0.8 * std::exp(-D * D / 2.6) * (0.3 + 0.7 * Dish));
	}
	// Frost on the lower part of the walls and on edges.
	const double Frost = Slope::Smooth((Slope::Patches(Along / 1.7, Up / 0.9 + 60) - 0.35 - 0.24 * Up) / 0.25);
	Kind = std::max(Kind, 0.8 * Frost);
	// Snow: soft lumps, and long lines from the boards of other riders.
	const double Lumps = Slope::Patches(Along / 1.1, At.Y / 0.55 + 70), Lines = Slope::Patches(Along / 16, (At.Y - Slope::TunnelMiddle(T, At.X)) / 0.32 + 30);
	return Shown(Out * (1 - Kind) + OnWhite(L) * Tone{0.90, 0.95, 1.0} * (Kind * (0.80 + 0.46 * Lumps + 0.40 * Lines)), Kind);
}

/** The step between the normal snow and the floor of the cave: the board goes into the snow. */
inline double FloorStep(const Slope::Tunnel& T, double X) { return FloorDown * Slope::Smooth((X - T.Mouth + Slope::TunnelIn) / 1.5); }

/** How far the ice is behind the shape that a rider feels. V: number of the ring point, as in RingAt(). Never into the way. */
inline double Relief(const Plan& P, double X, double V, double Wall)
{
	const Slope::Tunnel& T = *P.T;
	const double End = Slope::Smooth(std::min(X - T.Mouth, T.Exit - X) / 2.5);
	return End * Wall * (0.32 * Shells(X / 2.3 + 0.3 * std::sin(V / 2), V / 4.4, P.Seed) + 0.22 * Slope::Patches(X / 7 + P.Seed * 9, V / 9));
}

/** A place on the visible wall. */
inline Vec OnWall(const Plan& P, double X, double Side, double Up)
{
	const Slope::Tunnel& T = *P.T;
	const double Round = Slope::TunnelRound(T), Tall = T.High - Round, Half = T.Width / 2;
	double V = RingFloor, NA = 0, NZ = 1, Wall = 0;
	if (Up < Round)
	{
		const double Angle = std::acos(1 - Up / Round), Part = Angle / (RiderSim::Pi / 2);
		V += RingArc * Part;
		NA = -std::sin(Angle);
		NZ = std::cos(Angle);
		Wall = Slope::Smooth((Part - 0.66) / 0.3);
	}
	else
	{
		const double Angle = std::asin(std::min(1.0, (Up - Round) / Tall)), Long = std::hypot(Tall * std::cos(Angle), Half * std::sin(Angle));
		V += RingArc + RingRoof * Angle / RiderSim::Pi;
		NA = -Tall * std::cos(Angle) / Long;
		NZ = -Half * std::sin(Angle) / Long;
		Wall = 1;
	}
	const double Out = Relief(P, X, Side < 0 ? RingPoints + RingFloor - V : V, Wall);
	return Place(T, X, Side * (Slope::TunnelSpace(T, Up) - NA * Out), Up - NZ * Out);
}

/** Walls, roof and floor below the snow. */
inline void AddTube(Mesh& M, const Plan& P)
{
	const Slope::Tunnel& T = *P.T;
	const int Rings = static_cast<int>(std::lround((T.Exit - T.Mouth) / RingStep));
	const int Base = static_cast<int>(M.Points.size());
	const size_t First = M.Points.size(), FirstTriangle = M.Triangles.size();
	std::vector<double> Dishes;
	for (int I = 0; I <= Rings; ++I)
	{
		const double X = T.Mouth + (T.Exit - T.Mouth) * I / Rings;
		for (int K = 0; K < RingPoints; ++K)
		{
			const RingPoint R = RingAt(T, K);
			const double V = K;
			const double Dish = Shells(X / 2.3 + 0.3 * std::sin(V / 2), V / 4.4, P.Seed);
			// Never into the way of the rider.
			const double Out = Relief(P, X, V, R.Wall) + (1 - R.Wall) * FloorStep(T, X) + (R.Wall < 0.5 ? 0.05 * Slope::Patches(X / 0.9, R.A / 0.8 + 90) : 0);
			Point(M, Place(T, X, R.A - R.NA * Out, R.Up - R.NZ * Out), {}, {});
			Dishes.push_back(1 + (Dish - 1) * R.Wall);
		}
	}
	for (int I = 0; I < Rings; ++I)
		for (int K = 0; K < RingPoints; ++K)
		{
			const int A = Base + I * RingPoints + K, B = Base + I * RingPoints + (K + 1) % RingPoints;
			const RingPoint R = RingAt(T, K);
			Quad(M, A, B, B + RingPoints, A + RingPoints, {0, R.NA, R.NZ});
		}
	MakeNormals(M, First, FirstTriangle);
	for (size_t K = First; K < M.Points.size(); ++K)
	{
		const RingPoint R = RingAt(T, static_cast<int>(K - First) % RingPoints);
		const Vec& At = M.Points[K];
		// Riders carry snow in. It lies on the floor, with an uneven edge at the walls.
		const double Off = std::abs(R.A) - Slope::TunnelFlat(T), Edge = 1.5 * (Slope::Patches(At.X / 3.1 + P.Seed, R.A > 0 ? 3.5 : 9.5) - 0.35);
		// The wind blows snow in at both ends, and it lies high on the sides there.
		const double Deep = std::min(At.X - T.Mouth, T.Exit - At.X), Drift = 1.9 * std::exp(-std::max(0.0, Deep) / 4.5);
		double Kind = R.Up > 2 + Drift ? 0 : 1 - Slope::Smooth((Off - Edge - Drift) / 0.9);
		M.Colors[K] = IceLight(P, At, Bent(M.Normals[K], {0, R.NA, R.NZ}, 2.0), R.Up, Dishes[K - First], Kind);
	}
}

/** The last part of the open cut. The sun lights it. The snow of the slope lies on the sides, and lower and lower to the mouth, so the ice comes out slowly. */
inline void AddCheeks(Mesh& Ice, Mesh& Snow, const Plan& P)
{
	const Slope::Tunnel& T = *P.T;
	constexpr int Rows = 20, Half = 26;
	const auto Rim = [&T](double X, int K) { return Slope::TunnelRim(T, X, K < 0 ? -1 : 1) + 0.15; };
	const auto Side = [&](double X, int K, double Deep) {
		// More points on the walls than on the floor.
		const double Flat = Slope::TunnelFlat(T), Part = std::abs(K) / static_cast<double>(Half);
		const double A = (Part < 0.3 ? Flat * Part / 0.3 : Flat + (Rim(X, K) - Flat) * (Part - 0.3) / 0.7) * (K < 0 ? -1 : 1), Up = Slope::TunnelRise(T, X, A);
		return Place(T, X, A, Up - FloorStep(T, X) * Slope::Smooth((2.5 - Up) / 1.5) - Deep);
	};
	const auto At = [&T](int I) { return T.Mouth - Slope::TunnelIn * (1 - static_cast<double>(I) / Rows); };
	Sheet(Ice, Rows, 2 * Half, [&](int I, int J) { return Side(At(I), J - Half, 0.05 + 0.10 * Slope::Patches(At(I) / 1.4, J / 3.0 + 20)); }, [](int, int) { return Vec{0, 0, 1}; }, Color{1, 1, 1, 0.8f});
	const size_t First = Snow.Points.size();
	Sheet(Snow, Rows, 2 * Half, [&](int I, int J) {
		const double X = At(I), Way = static_cast<double>(I) / Rows, Off = std::abs(J - Half) / static_cast<double>(Half);
		// Up to which part of the side the snow lies. At the mouth: the floor and a small bank at the wall.
		const double Edge = 1.12 - 0.66 * Slope::Smooth(Way * 1.15 - 0.1) + 0.16 * (Slope::Patches(X / 1.3 + 9, J < Half ? 3.5 : 8.5) - 0.5) * Slope::Smooth(Way * 4);
		return Side(X, J - Half, 0.35 * Slope::Smooth((Off - Edge) / 0.10) - 0.02 * Slope::Smooth(Way * 6) * Slope::Smooth((1 - Off) * 8));
	}, [](int, int) { return Vec{0, 0, 1}; }, Color{});
	for (size_t K = First; K < Snow.Points.size(); ++K) Snow.Colors[K] = SnowOutside(Snow.Points[K].X, Snow.Points[K].Y, {0, 0, 1});
}

/** A cone from the roof. The tip is thin, so it is bright. */
template <typename Paint>
void AddIcicle(Mesh& M, const Vec& Top, double Long, double Wide, const Paint& Look)
{
	constexpr int Sides = 6;
	const int Base = static_cast<int>(M.Points.size());
	for (int Row = 0; Row < 3; ++Row)
	{
		const double Part = Row / 3.0, Size = Wide * (1 - Part) * (1 - 0.25 * Part);
		for (int K = 0; K < Sides; ++K)
		{
			const double Angle = 2 * RiderSim::Pi * K / Sides + Row * 0.3;
			const Vec N{std::cos(Angle), std::sin(Angle), -0.1};
			const Vec At = Top + Vec{Size * std::cos(Angle), Size * std::sin(Angle), -Long * Part};
			Point(M, At, N.Unit(), Look(At, N.Unit(), Part));
		}
	}
	const Vec Tip = Top - Vec{0, 0, Long};
	const int Last = Point(M, Tip, {0, 0, -1}, Look(Tip, Vec{0, 0, -1}, 1.0));
	for (int Row = 0; Row < 2; ++Row)
		for (int K = 0; K < Sides; ++K)
		{
			const int A = Base + Row * Sides + K, B = Base + Row * Sides + (K + 1) % Sides;
			Quad(M, A, B, B + Sides, A + Sides, M.Normals[static_cast<size_t>(A)]);
		}
	for (int K = 0; K < Sides; ++K) Triangle(M, Base + 2 * Sides + K, Base + 2 * Sides + (K + 1) % Sides, Last, M.Normals[static_cast<size_t>(Base + 2 * Sides + K)]);
}

inline void AddIcicles(Mesh& M, const Plan& P)
{
	const Slope::Tunnel& T = *P.T;
	const auto Look = [&P](const Vec& At, const Vec& N, double Part) {
		return Shown(Arrives(P, At, N) * Tone{0.50, 0.80, 0.98} * (0.8 + 0.8 * Part) + P.Look.Thin * (0.10 + 0.35 * Part), 0.15);
	};
	int Key = 0;
	for (double X = T.Mouth + 0.6; X < T.Exit - 0.4; X += 0.35 + 0.9 * Chance(P.Seed, 900 + Key), ++Key)
	{
		// They come in groups. Many hang at the ends.
		const double End = std::min(X - T.Mouth, T.Exit - X);
		if (Slope::Patches(X / 5 + 11, P.Seed + 0.5) + (End < 4 ? 0.5 : 0) < 0.45) continue;
		const double A = (Chance(P.Seed, 2000 + Key) - 0.5) * T.Width * 0.86, Long = 0.25 + 0.95 * Chance(P.Seed, 3000 + Key) * Chance(P.Seed, 4000 + Key) + (End < 4 ? 0.25 : 0);
		AddIcicle(M, Place(T, X, A, Slope::TunnelRoof(T, A) + 0.45), Long + 0.45, 0.06 + 0.09 * Long, Look);
	}
}

/** Dark rocks that the ice holds. */
inline void AddRocks(Mesh& M, const Plan& P)
{
	const Slope::Tunnel& T = *P.T;
	int Key = 0;
	for (double X = T.Mouth + 5; X < T.Exit - 4; X += 3.5 + 8 * Chance(P.Seed, 5000 + Key), ++Key)
	{
		const double Side = Chance(P.Seed, 5100 + Key) < 0.5 ? -1 : 1, Up = 2.6 + 1.9 * Chance(P.Seed, 5200 + Key), Size = 0.40 + 0.70 * Chance(P.Seed, 5300 + Key);
		const Vec Middle = OnWall(P, X, Side, Up) + Vec{0, Side * 0.38 * Size, 0};
		constexpr int Rows = 6, Sides = 9;
		const int Base = static_cast<int>(M.Points.size());
		for (int I = 0; I <= Rows; ++I)
			for (int K = 0; K < Sides; ++K)
			{
				const double B = RiderSim::Pi * I / Rows, C = 2 * RiderSim::Pi * K / Sides;
				const Vec N{std::sin(B) * std::cos(C), std::sin(B) * std::sin(C), std::cos(B)};
				const bool bPole = I == 0 || I == Rows;
				const double Out = Size * (0.84 + 0.26 * Chance(P.Seed * 77 + Key, bPole ? I * 100 : I * 100 + K));
				const Vec At = Middle + Vec{N.X * Out * 1.35, N.Y * Out, N.Z * Out * 0.8};
				const double Frost = 0.75 * Slope::Smooth((N.Z - 0.35) / 0.4);
				Point(M, At, N, Shown(Arrives(P, At, N) * (Tone{0.24, 0.25, 0.28} * (1 - Frost) + Tone{0.75, 0.88, 1.0} * Frost), 0.6));
			}
		for (int I = 0; I < Rows; ++I)
			for (int K = 0; K < Sides; ++K)
			{
				const int A = Base + I * Sides + K, B = Base + I * Sides + (K + 1) % Sides;
				Quad(M, A, B, B + Sides, A + Sides, M.Normals[static_cast<size_t>(A)] + M.Normals[static_cast<size_t>(B + Sides)]);
			}
	}
}

/** A bar of light between two points. Out = the direction away from the wall. */
inline void AddBar(Mesh& M, const Vec& A, const Vec& B, const Vec& Away, double Wide, const Color& C)
{
	const Vec Out = Away.Unit(), Way = (B - A).Unit(), Side = Cross(Way, Out).Unit() * Wide;
	const Vec Top = Out * Wide;
	const int K = Point(M, A + Side, Out, C);
	for (const Vec& V : {A + Top, A - Side, B + Side, B + Top, B - Side}) Point(M, V, Out, C);
	Quad(M, K, K + 1, K + 4, K + 3, Side + Top);
	Quad(M, K + 1, K + 2, K + 5, K + 4, Top - Side);
}

/** Lamps, two lines of colour that swing along the walls, arrows in front of the mouth and in the bends, and the ring of the mouth. */
inline void AddLights(Mesh& M, const Plan& P)
{
	const Slope::Tunnel& T = *P.T;
	const auto Wall = [&P](double X, double Side, double Up) { return OnWall(P, X, Side, Up) - Vec{0, 0.03 * Side, 0}; };
	const Color A = Shown(P.Look.PaintA * 0.95 + Tone{0.02, 0.02, 0.02}, 1), B = Shown(P.Look.PaintB * 0.85 + Tone{0.02, 0.02, 0.02}, 1);
	for (const Lamp& One : P.Lamps)
	{
		// A round glass in a dark cage.
		const Vec Out{0, -One.Side, 0}, Base = OnWall(P, One.At.X, One.Side, 3.5);
		constexpr int Sides = 8;
		const int Middle = Point(M, Base + Out * 0.26, Out, Shown(One.Light * 1.5 + Tone{0.5, 0.4, 0.3}, 1));
		for (int Row = 0; Row < 3; ++Row)
			for (int K = 0; K < Sides; ++K)
			{
				const double Angle = 2 * RiderSim::Pi * K / Sides, Size = Row == 0 ? 0.20 : 0.25;
				const Color C = Row == 0 ? Shown(One.Light * 1.4 + Tone{0.25, 0.18, 0.12}, 1) : Shown(Tone{0.02, 0.025, 0.03}, 1);
				Point(M, Base + Out * (Row == 0 ? 0.18 : Row == 1 ? 0.16 : -0.35) + Vec{Size * std::cos(Angle), 0, Size * std::sin(Angle)}, Out, C);
			}
		for (int K = 0; K < Sides; ++K)
		{
			const int C = Middle + 1 + K, D = Middle + 1 + (K + 1) % Sides;
			Triangle(M, Middle, C, D, Out);
			Quad(M, C, D, D + Sides, C + Sides, Out);
			const double Angle = 2 * RiderSim::Pi * (K + 0.5) / Sides;
			Quad(M, C + Sides, D + Sides, D + 2 * Sides, C + 2 * Sides, {std::cos(Angle), 0, std::sin(Angle)});
		}
	}
	for (const double Side : {-1.0, 1.0})
	{
		const auto Up = [&](double X, double Shift) { return 2.55 + 0.38 * std::sin((X - T.Mouth) / 6.0 + Side + Shift) + 0.12 * std::sin((X - T.Mouth) / 2.3); };
		for (double X = T.Mouth + 1; X < T.Exit - 1.5; X += 0.5)
		{
			// Each line has gaps, like the paint of a spray can.
			const double Part = std::fmod(X - T.Mouth + (Side > 0 ? 9 : 0), 26.0);
			const Vec Out{0, -Side, 0.15};
			if (Part < 19) AddBar(M, Wall(X, Side, Up(X, 0)), Wall(X + 0.5, Side, Up(X + 0.5, 0)), Out, 0.055, A);
			if (Part > 4 && Part < 15) AddBar(M, Wall(X, Side, Up(X, 0.5) + 0.32), Wall(X + 0.5, Side, Up(X + 0.5, 0.5) + 0.32), Out, 0.04, B);
		}
		// Arrows on the outer wall of a bend.
		for (double X = T.Mouth + 6; X < T.Exit - 6; X += 4)
		{
			const double Bend = Slope::TunnelMiddle(T, X + 14) - 2 * Slope::TunnelMiddle(T, X) + Slope::TunnelMiddle(T, X - 14);
			if (Bend * Side > -0.55) continue;
			for (const double Way : {-1.0, 1.0}) AddBar(M, Wall(X, Side, 4.0 + 0.5 * Way), Wall(X + 0.55, Side, 4.0), {0, -Side, 0}, 0.085, B);
		}
		// Arrows on the walls of the open cut.
		for (double X = T.Mouth - 6.5; X < T.Mouth - 0.8; X += 1.9)
		{
			const auto Cut = [&](double Along, double High) {
				double Low = Slope::TunnelFlat(T), Far = Slope::TunnelRim(T, Along, Side);
				for (int K = 0; K < 20; ++K) { const double Mid = (Low + Far) / 2; (Slope::TunnelRise(T, Along, Mid) < High ? Low : Far) = Mid; }
				return Place(T, Along, Side * (Low - 0.10), High);
			};
			if (Slope::TunnelRise(T, X, Slope::TunnelRim(T, X, Side)) < 3.4) continue;
			for (const double Way : {-1.0, 1.0}) AddBar(M, Cut(X, 2.4 + 0.65 * Way), Cut(X + 0.7, 2.4), {0, -Side, 0.4}, 0.11, A);
		}
	}
	// A ring of light in the mouth shows the way in from far.
	for (int K = RingFloor + 3; K < RingPoints - 3; ++K)
	{
		const RingPoint R = RingAt(T, K), S = RingAt(T, K + 1);
		AddBar(M, Place(T, T.Mouth - 0.22, R.A - 0.10 * R.NA, R.Up - 0.10 * R.NZ), Place(T, T.Mouth - 0.22, S.A - 0.10 * S.NA, S.Up - 0.10 * S.NZ), {-1, 0, 0}, 0.13, A);
		AddBar(M, Place(T, T.Mouth - 0.22, R.A - 0.50 * R.NA, R.Up - 0.50 * R.NZ), Place(T, T.Mouth - 0.22, S.A - 0.50 * S.NA, S.Up - 0.50 * S.NZ), {-1, 0, 0}, 0.06, B);
	}
}

/** Light in the air below each thin place of the roof. Alpha is the strength. */
inline void AddBeams(Mesh& M, const Plan& P)
{
	for (const Window& W : P.Windows)
	{
		const Vec Way = (W.To - W.At).Unit();
		for (int Sheet3 = 0; Sheet3 < 3; ++Sheet3)
		{
			const double Angle = RiderSim::Pi * Sheet3 / 3 + 0.4;
			const Vec Side = Cross(Way, Vec{std::cos(Angle), std::sin(Angle), 0}).Unit();
			const int Base = static_cast<int>(M.Points.size());
			for (int Row = 0; Row <= 4; ++Row)
				for (int K = -3; K <= 3; ++K)
				{
					const double Part = Row / 4.0, Wide = W.Size * (0.80 + 0.50 * Part), Soft = 1 - std::abs(K) / 3.0;
					const double Alpha = 0.15 * Soft * Soft * (3 - 2 * Soft) * (1 - 0.75 * Part) * (Row == 0 ? 0.6 : 1);
					Point(M, W.At + (W.To - W.At) * Part + Side * (Wide * K / 3), Cross(Way, Side), {0.72f, 0.92f, 1.0f, static_cast<float>(Alpha)});
				}
			for (int Row = 0; Row < 4; ++Row)
				for (int K = 0; K < 6; ++K)
				{
					const int A = Base + Row * 7 + K;
					Quad(M, A, A + 1, A + 8, A + 7, Cross(Way, Side));
				}
		}
	}
}

// ---------------------------------------------------------------- Outside

/** The upright faces of ice at the mouth (Way = -1) and at the exit (Way = 1), with a roll of snow on their upper edge. */
inline void AddFace(Parts& Out, const Plan& P, double Way)
{
	const Slope::Tunnel& T = *P.T;
	const bool bExit = Way > 0;
	const double X = bExit ? T.Exit : T.Mouth, Foot = bExit ? T.Exit + Slope::DropLength : T.Mouth;
	const double Middle = Slope::TunnelMiddle(T, X), Floor = Slope::TunnelFloor(T, X), Half = T.Width / 2, Step = Half / 12;
	const auto Land = [&](double A) { return Slope::TunnelBed(T, Foot, A, Slope::BaseHeight(Foot, Middle + A)); };
	const auto Hill = [&](double A) { return Slope::TunnelHill(T, X, A, Slope::BaseHeight(X, Middle + A)); };
	const auto Lower = [&](double A) { return bExit ? Land(A) : Floor + Slope::TunnelRise(T, X, A); };
	// To the side, as far as the face is higher than the snow.
	int Left = -12, Right = 12;
	while (Left > -70 && Hill(Left * Step) - Lower(Left * Step) > 0.1) --Left;
	while (Right < 70 && Hill(Right * Step) - Lower(Right * Step) > 0.1) ++Right;
	constexpr int Rows = 7;
	const auto Bulge = [&](double A, double Z, double Edge) { return Way * Edge * (0.75 * Slope::Patches(A / 1.9 + P.Seed * 5 + 40, (Z - Floor) / 1.3 + 40) + 0.25 * Slope::Patches(A / 0.7, (Z - Floor) / 0.6 + 80)); };
	const Color Thick{1, 1, 1, 0.75f};
	const auto Front = [Way](int, int) { return Vec{Way, 0, 0}; };
	// Beside the opening the face goes down to the snow, and it comes forward below the height of the walls. No waves at the edges.
	const auto Forward = [&](double A, double Z) { return bExit ? Slope::DropLength * std::clamp((Floor + Slope::TunnelRound(T) - Z) / std::max(0.5, Floor + Slope::TunnelRound(T) - Land(A) + 0.3), 0.0, 1.0) : 0.0; };
	const auto FacePart = [&](int From, int To, bool bOver) {
		Sheet(Out.Ice, To - From, Rows, [&](int I, int J) {
			const int Column = From + I;
			const double A = Column * Step, Top = Hill(A) + 0.02;
			const double Low = bOver ? Floor + Slope::TunnelRoof(T, A) : std::min(Top, Lower(A) - (bExit ? 0.3 : 0.0)), Z = Top + (Low - Top) * J / Rows;
			return Vec{X + Forward(A, Z) + Bulge(A, Z, J == 0 || J == Rows || std::abs(Column) == 12 ? 0 : bExit ? 0.7 : 0.5), Middle + A, Z};
		}, Front, Thick);
	};
	FacePart(Left, -12, false);
	FacePart(-12, 12, true);
	FacePart(12, Right, false);
	if (bExit)
	{
		// Below the lip of the floor.
		Sheet(Out.Ice, 24, 5, [&](int I, int J) {
			const double A = (I - 12) * Step, Part = J / 5.0, Rise = Slope::TunnelRise(T, X, A) - FloorDown * Slope::Smooth((2.5 - Slope::TunnelRise(T, X, A)) / 1.5);
			const double Top = Floor + Rise, Z = Top + (Land(A) - 0.3 - Top) * Part;
			return Vec{X + Part * Slope::DropLength + Bulge(A, Z, J == 0 || J == 5 || I == 0 || I == 24 ? 0 : 0.35), Middle + A, Z};
		}, Front, Thick);
		// Snow over the lip.
		Sheet(Out.Snow, 24, 4, [&](int I, int J) {
			const double A = (I - 12) * Step * 0.9, Part = J / 4.0, Uneven = 0.6 + 0.8 * Slope::Patches(A / 0.8 + 7, P.Seed + 0.5);
			const double Rise = Slope::TunnelRise(T, X, A) - FloorDown;
			return Vec{X - 0.25 + 0.42 * std::sin(Part * RiderSim::Pi * 0.6), Middle + A, Floor + Rise + 0.03 - 0.55 * Uneven * Part * Part};
		}, Front, SnowOutside(X, Middle, {0.3, 0, 0.95}));
	}
	// Icicles above the opening.
	for (int K = 0; K < 26; ++K)
	{
		const double A = (Chance(P.Seed, 7000 + K + (bExit ? 50 : 0)) - 0.5) * T.Width * 0.95, Long = 0.35 + 1.0 * Chance(P.Seed, 7100 + K + (bExit ? 50 : 0)) * Slope::Smooth((Half - std::abs(A)) / 2.0);
		AddIcicle(Out.Ice, {X + Way * 0.12, Middle + A, Floor + Slope::TunnelRoof(T, A) + 0.35}, Long + 0.35, 0.07 + 0.07 * Long, [](const Vec&, const Vec&, double) { return Color{1, 1, 1, 0.12f}; });
	}
	// The snow of the hill hangs over the edge.
	Sheet(Out.Snow, 2 * (Right - Left), 9, [&](int I, int J) {
		const double A = (Left + 0.5 * I) * Step, Part = J / 9.0, End = Slope::Smooth(std::min(I, 2 * (Right - Left) - I) / 5.0);
		const double Thickness = End * (0.45 + 0.55 * Slope::Patches(A / 2.4 + P.Seed * 3, 5.5) + 0.2 * Slope::Patches(A / 0.8, 15.5));
		const double Angle = -0.35 + Part * 3.0; // From the hill behind the edge, over it, and back below it.
		const double Back = -1.6 * (1 - Part) * (1 - Part) * (1 - Part);
		const double XX = X + Way * (Back + 0.62 * Thickness * std::sin(std::clamp(Angle, 0.0, 3.0)) + 0.05), Shape = Thickness * (0.55 * std::cos(std::max(Angle, 0.0)) - 0.25);
		const double Hold = Slope::TunnelHill(T, bExit ? std::min(XX, X) : std::max(XX, X), A, Slope::BaseHeight(X, Middle + A));
		return Vec{XX, Middle + A, Hold + (J == 0 ? -0.12 : Shape)};
	}, [Way](int, int J) { return Vec{Way * (J < 3 ? 0.2 : 1.0), 0, J < 4 ? 1.0 : J < 7 ? 0.0 : -0.6}; }, Color{});
	for (size_t K = Out.Snow.Points.size() - static_cast<size_t>((2 * (Right - Left) + 1) * 10); K < Out.Snow.Points.size(); ++K)
		Out.Snow.Colors[K] = SnowOutside(Out.Snow.Points[K].X, Out.Snow.Points[K].Y, {0, 0, 1});
}

/** Rolls of snow along the upper edges of the open cut. They cover the steps in the snow mesh. */
inline void AddRims(Mesh& M, const Plan& P)
{
	const Slope::Tunnel& T = *P.T;
	constexpr int Rows = 24, Across = 8;
	for (const double Side : {-1.0, 1.0})
	{
		const size_t First = M.Points.size();
		Sheet(M, Rows, Across, [&](int I, int J) {
			const double X = T.Mouth - Slope::TunnelIn - 1.6 + (Slope::TunnelIn + 1.7) * I / Rows, Rim = Slope::TunnelRim(T, X, Side), Part = static_cast<double>(J) / Across;
			const double Tall = Slope::Smooth(I / 6.0) * (0.24 + 0.24 * Slope::Patches(X / 1.7 + 30, Side + 5.5));
			// From the ice wall, over the edge, to the snow on the hill.
			const double A = Side * (Rim - 0.30 - 0.14 * std::sin(Part * 2 * RiderSim::Pi) + 2.5 * Part * Part), Y = Slope::TunnelMiddle(T, X) + A;
			const double Snow = Slope::Height(std::min(X, T.Mouth - 0.01), Y), Edge = std::sin(RiderSim::Pi * std::min(1.0, 0.12 + 0.88 * Part));
			return Vec{X, Y, Snow - 0.10 + Tall * Edge * 1.6 + 0.12 * Edge};
		}, [Side](int, int J) { return Vec{0, J < 2 ? -Side : 0, 1}; }, Color{});
		for (size_t K = First; K < M.Points.size(); ++K) M.Colors[K] = SnowOutside(M.Points[K].X, M.Points[K].Y, {0, 0, 1});
	}
}

/** Where the ice wall of a main tunnel stands: A for the front of its foot. */
inline double BarrierFront(const Slope::Tunnel& T, double X, double Side)
{
	// It goes softly behind the rim of the open cut. A sudden step would turn a tower into the way.
	const double Way = Slope::BarrierWay(T, X, Side) + 0.7, Part = Slope::Smooth((X - T.Mouth + Slope::TunnelCut) / 14);
	return Part <= 0 ? Way : Way + Part * std::max(0.0, Slope::TunnelRim(T, std::min(X, T.Mouth - 0.01), Side) + 1.4 - Way);
}

/** Towers of old ice in a line from both sides to the mouth, and one row above it. Snow lies on them. */
inline void AddBarrier(Parts& Out, const Plan& P)
{
	const Slope::Tunnel& T = *P.T;
	if (T.Reach <= 0) return;
	struct Stop { Vec Foot, Back; double High; int Block; bool bEdge; };
	const auto Build = [&Out](const std::vector<Stop>& Line, int Key) {
		Mesh Ice, Cap;
		constexpr int Rows = 7;
		// Rows 0 to 4: the face. 5 and 6: the top and the back.
		const auto Shape = [&](int I, int J) {
			const Stop& S = Line[static_cast<size_t>(I)];
			const double Tall = 0.72 + 0.50 * Chance(Key, S.Block), Lean = 0.9 * Chance(Key, S.Block + 300), Part = std::min(J, 4) / 4.0;
			const double End = Slope::Smooth(std::min(I, static_cast<int>(Line.size()) - 1 - I) / 1.5 + 0.12);
			const double High = S.High * Tall * End * (S.bEdge ? 0.80 : 1.0);
			const double Rough = 0.9 * Chance(Key + I * 17, S.Block * 31 + J) + (S.bEdge ? 0.9 : 0.0) + Lean;
			const double Deep = J <= 4 ? Rough * (J == 0 ? 0.5 : 1.0) + 0.5 * Part : J == 5 ? 3.4 + Lean : 5.6 + Lean;
			const double Z = J <= 4 ? -1.2 + (High + 1.2) * Part : J == 5 ? High * (0.90 + 0.16 * Chance(Key, S.Block + 600)) : -1.5;
			return S.Foot + S.Back * Deep + Vec{0, 0, Z};
		};
		const int Count = static_cast<int>(Line.size()) - 1;
		const auto Side = [&](int I, int J) { return J < 4 ? Line[static_cast<size_t>(I)].Back * -1 + Vec{0, 0, 0.1} : J == 4 ? Vec{0, 0, 1} : Line[static_cast<size_t>(I)].Back + Vec{0, 0, 0.6}; };
		Sheet(Ice, Count, Rows - 1, Shape, Side, Color{1, 1, 1, 0.80f});
		MakeFlat(Ice);
		// Snow on the top: it starts a little in front of the edge and goes down at the back.
		const auto Lies = [&](int I, int J) {
			const Vec A = Shape(I, 4), B = Shape(I, 5), C = Shape(I, 6), Back = Line[static_cast<size_t>(I)].Back;
			const double Thick = 0.30 + 0.45 * Chance(Key + 5, Line[static_cast<size_t>(I)].Block + 40);
			switch (J)
			{
			case 0: return A - Back * 0.02 - Vec{0, 0, 0.25 + 0.5 * Chance(Key + 9, I)};
			case 1: return A - Back * 0.30 + Vec{0, 0, 0.05};
			case 2: return A - Back * 0.15 + Vec{0, 0, Thick * 0.85};
			case 3: return A + (B - A) * 0.35 + Vec{0, 0, Thick * 1.15};
			case 4: return B + Vec{0, 0, Thick};
			case 5: return (B + C) * 0.5 + Back * 0.9 + Vec{0, 0, 0.5};
			default: return C + Back * 3.0;
			}
		};
		Sheet(Cap, Count, 6, Lies, [&](int I, int J) { return J < 2 ? Line[static_cast<size_t>(I)].Back * -1 + Vec{0, 0, 0.1} : J < 4 ? Vec{0, 0, 1} : Line[static_cast<size_t>(I)].Back + Vec{0, 0, 0.8}; }, Color{});
		for (size_t K = 0; K < Cap.Points.size(); ++K) Cap.Colors[K] = SnowOutside(Cap.Points[K].X, Cap.Points[K].Y, {0, 0, 1});
		for (const auto& [From, To] : {std::pair<Mesh*, Mesh*>{&Ice, &Out.Ice}, {&Cap, &Out.Snow}})
		{
			const int Base = static_cast<int>(To->Points.size());
			To->Points.insert(To->Points.end(), From->Points.begin(), From->Points.end());
			To->Normals.insert(To->Normals.end(), From->Normals.begin(), From->Normals.end());
			To->Colors.insert(To->Colors.end(), From->Colors.begin(), From->Colors.end());
			for (const int K : From->Triangles) To->Triangles.push_back(Base + K);
		}
	};
	for (const double Side : {-1.0, 1.0})
	{
		std::vector<Stop> Line;
		double Along = 0, Next = 3.5;
		int Block = Side > 0 ? 100 : 0;
		double X = T.Mouth - T.Before;
		while (X < T.Mouth - 1.0)
		{
			const double A = BarrierFront(T, X, Side), B = BarrierFront(T, X - 1.5, Side), D = BarrierFront(T, X + 1.5, Side);
			const double Lean = std::clamp(Side * (D - B) / 3 + (Slope::TunnelMiddle(T, X + 1.5) - Slope::TunnelMiddle(T, X - 1.5)) / 3, -2.5, 2.5);
			const double Y = Slope::TunnelMiddle(T, X) + Side * A;
			// Away from the course, at a right angle to the line of the wall.
			const Vec Back = Vec{-Lean * Side, Side, 0}.Unit();
			const Vec Behind = Vec{X, Y, 0} + Back * 3;
			const double Ground = std::min(Slope::Height(X, Y), Slope::Height(Behind.X, Behind.Y));
			const bool bEdge = Along >= Next;
			Line.push_back({{X, Y, Ground}, Back, Slope::BarrierHigh(T, X) + 0.6, Block, bEdge});
			if (bEdge) { ++Block; Next = Along + 3.0 + 3.5 * Chance(P.Seed + 3, Block); }
			const double Step = 1.25 / std::sqrt(1 + Lean * Lean);
			X += std::max(0.35, Step);
			Along += 1.25;
		}
		Build(Line, P.Seed * 10 + (Side > 0 ? 1 : 2));
	}
	// Above the mouth.
	std::vector<Stop> Line;
	const double Left = -BarrierFront(T, T.Mouth - 0.5, -1) - 2.5, Right = BarrierFront(T, T.Mouth - 0.5, 1) + 2.5;
	int Block = 200, Count = 0;
	for (double A = Left; A <= Right; A += 1.25, ++Count)
	{
		const double X = T.Mouth + 2.6, Y = Slope::TunnelMiddle(T, T.Mouth) + A;
		const bool bEdge = Count % 4 == 3;
		Line.push_back({{X, Y, std::min(Slope::Height(X, Y), Slope::Height(X + 3, Y))}, {1, 0, 0}, 4.6, Block, bEdge});
		if (bEdge) ++Block;
	}
	Build(Line, P.Seed * 10 + 3);
}

/** All meshes of one tunnel of the active course. */
inline Parts Make(int Index)
{
	const Plan& P = PlanOf(Index);
	Parts Out;
	AddTube(Out.Cave, P);
	AddCheeks(Out.Ice, Out.Snow, P);
	AddIcicles(Out.Cave, P);
	AddRocks(Out.Cave, P);
	AddLights(Out.Cave, P);
	AddBeams(Out.Beams, P);
	AddFace(Out, P, -1);
	AddFace(Out, P, 1);
	AddRims(Out.Snow, P);
	AddBarrier(Out, P);
	return Out;
}
}
