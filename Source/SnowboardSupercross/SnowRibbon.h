#pragma once

// The groove of the board. Plain C++ with no Unreal types, tested by Tests/run.sh. Units: metres.
// A groove is a strip of snow that follows the path of the board. Its rows lie across the path, so it is smooth
// along the path and has clear walls at the sides, and it is as wide as the part of the board that touches the snow.
// SnowTrack.h lowers the snow below the strip.

#include <array>

#include "CourseMesh.h"
#include "RiderSim.h"
#include "TunnelMesh.h"

namespace SnowRibbon
{
namespace Slope = RiderSim::Slope;
using CourseMesh::Color;
using RiderSim::Vec;

constexpr double Spacing = 0.2;    // Between two rows.
constexpr int RowsInStrip = 64;    // One mesh. The last rows are the soft end below the board.
constexpr int EndRows = 4;
constexpr int PointsAcross = 15;
constexpr double Border = 0.36;    // Flat snow at each side of the groove. It covers the step in the fine snow below.

/**
 * What the board does to the snow: half the width of the contact, its depth, and the height of the snow that it pushes
 * to one side. Bank: positive = to the right of the path, negative = to the left, 0 = the powder is only pressed down.
 */
struct Contact
{
	double Half = 0.14, Depth = 0.12, Bank = 0;
	int Tunnel = -1; // Index of the ice tunnel, or -1 on the normal snow. One groove is only in one place.
};

/** Steer: -1 to 1. Slip: angle between the board and its path, radians. Impact: 0 to 1, after a landing. */
inline Contact BoardContact(double Steer, double Slip, double Impact)
{
	const double Edge = std::min(std::abs(Steer), 1.0), Turn = std::min(std::abs(std::sin(Slip)), 1.0);
	// Flat, the full base touches. In a turn only one edge does, and it cuts deeper. Sideways, the length of the board counts.
	const double Wide = 0.28 - 0.13 * Edge;
	// Only a clear turn moves snow, and only to the outside. A right turn (positive) has its outside on the left.
	const double Push = std::copysign(0.05 * Slope::Smooth((Edge - 0.35) / 0.5), Steer) + 0.16 * std::copysign(Slope::Smooth((Turn - 0.08) / 0.5), Slip);
	return {0.5 * (Wide * std::sqrt(1 - Turn * Turn) + 1.2 * Turn), 0.10 + 0.05 * Edge + 0.12 * std::clamp(Impact, 0.0, 1.0), -Push};
}

/** The tunnel whose floor is below the board, or -1. */
inline int TunnelBelow(const RiderSim::Rider& R)
{
	return R.Tunnel >= 0 && R.Pos.X < Slope::ActiveTunnel(R.Tunnel).Exit ? R.Tunnel : -1;
}

/** Angle from the path to the board on the snow, degrees. */
inline double SlipAngle(double Heading, const Vec& Vel)
{
	if (std::hypot(Vel.X, Vel.Y) < 1) return 0;
	return std::remainder(Heading - std::atan2(Vel.Y, Vel.X) / RiderSim::Rad, 360.0);
}

/**
 * The angle that the player sees. In a normal turn it is the slip of the movement. In a hard turn the board comes round
 * up to three times more, so that the player sees a drift. Only for the picture: it does not change the movement.
 */
inline double ShownSlip(double Slip)
{
	const double Size = std::abs(Slip), Hard = Slope::Smooth((Size - 3) / 5);
	return std::copysign(std::max(Size, std::min(Size * (1 + 2 * Hard), 60.0)), Slip);
}

struct Row
{
	double X = 0, Y = 0, DX = 1, DY = 0; // A place on the path, and the direction of travel.
	double Half = 0.14, Depth = 0, Bank = 0;
	double Lift = 0;                     // The two ends of a groove go below the snow, so that no edge shows.
	int Tunnel = -1;
};

inline double WallWidth(double Depth) { return 0.03 + 0.35 * Depth; }
/** From the middle line to the last point of a row. */
inline double Reach(const Row& R) { return R.Half + WallWidth(R.Depth) + Border + std::abs(R.Bank); }

/** One side of a row (1 = right, -1 = left): distance from the middle line and height above the snow. */
inline std::array<std::array<double, 2>, 8> Profile(const Row& R, double Side)
{
	const double W = WallWidth(R.Depth), Out = R.Half + W, Bank = std::max(0.0, R.Bank * Side);
	std::array<std::array<double, 2>, 8> P{{{0, -R.Depth}, {0.75 * R.Half, -R.Depth}, {R.Half, -0.90 * R.Depth}, {R.Half + 0.55 * W, -0.40 * R.Depth},
		{Out, 0.45 * Bank}, {Out + 0.09 + 0.3 * Bank, Bank + 0.003}, {Out + 0.27 + 0.6 * Bank, 0.22 * Bank + 0.003}, {Out + Border + Bank, -0.03}}};
	// In a turn the board leans, so the inner side has no hard cut. The snow goes down in a long, soft curve.
	const double Soft = R.Bank * Side < 0 ? 0.9 * Slope::Smooth(std::abs(R.Bank) / 0.12) : 0.0;
	const double From = 0.40 * R.Half;
	for (size_t K = 1; K < 4; ++K)
	{
		const double T = (static_cast<double>(K) - 1) / 3;
		P[K][0] += (From + (Out - From) * T - P[K][0]) * Soft;
		P[K][1] += (-R.Depth * (1 - Slope::Smooth(T)) - P[K][1]) * Soft;
	}
	for (size_t K = 0; K < 7; ++K) P[K][1] += R.Lift;
	return P;
}

struct Points
{
	std::array<Vec, PointsAcross> At, Normal;
	std::array<Color, PointsAcross> Tint;
};

/**
 * A row on the floor of an ice tunnel. The visible floor is lower than the riding height, so the groove lies on it and needs no hole.
 * The strip shows its own light, as the floor does: its material is M_IceCave.
 */
inline Points MakeTunnelPoints(const Row& R)
{
	const auto Left = Profile(R, -1), Right = Profile(R, 1);
	const Slope::Tunnel& T = Slope::ActiveTunnel(R.Tunnel);
	const Vec Across{-R.DY, R.DX, 0};
	Points Out;
	for (int K = 0; K < PointsAcross; ++K)
	{
		const size_t Index = static_cast<size_t>(K);
		const auto& One = K < 7 ? Left[static_cast<size_t>(7 - K)] : Right[static_cast<size_t>(K - 7)];
		const double S = K < 7 ? -One[0] : One[0], X = R.X + Across.X * S, Y = R.Y + Across.Y * S;
		const Vec N = Slope::GroundNormal(R.Tunnel, X, Y);
		const bool bBorder = K == 0 || K == PointsAcross - 1;
		const double Rise = bBorder || R.Lift < 0 ? -0.05 : 0.012 + 0.45 * (One[1] + R.Depth);
		Out.At[Index] = {X, Y, Slope::GroundHeight(R.Tunnel, X, Y) - TunnelMesh::FloorStep(T, X) + Rise / std::max(0.45, N.Z)};
	}
	for (int K = 0; K < PointsAcross; ++K)
	{
		const size_t Index = static_cast<size_t>(K), A = static_cast<size_t>(std::max(K - 1, 0)), B = static_cast<size_t>(std::min(K + 1, PointsAcross - 1));
		const Vec Side = Out.At[B] - Out.At[A], Ahead{R.DX, R.DY, (Slope::TunnelFloor(T, R.X + 0.5) - Slope::TunnelFloor(T, R.X - 0.5)) * R.DX};
		const Vec Up = TunnelMesh::Cross(Ahead, Side).Unit();
		Out.Normal[Index] = Up.Z < 0 ? Up * -1 : Up;
		const double Pressed = R.Depth > 0 && std::abs(K - 7) < 4 ? 1.0 : 0.0;
		Out.Tint[Index] = TunnelMesh::SnowLight(R.Tunnel, Out.At[Index], Out.Normal[Index], Pressed);
	}
	return Out;
}

inline Points MakePoints(const Row& R)
{
	if (R.Tunnel >= 0) return MakeTunnelPoints(R);
	const auto Left = Profile(R, -1), Right = Profile(R, 1);
	const Vec Across{-R.DY, R.DX, 0};
	const auto Place = [&](int K) { return K < 7 ? -Left[static_cast<size_t>(7 - K)][0] : Right[static_cast<size_t>(K - 7)][0]; };
	const auto Rise = [&](int K) { return K < 7 ? Left[static_cast<size_t>(7 - K)][1] : Right[static_cast<size_t>(K - 7)][1]; };
	const double Middle = Slope::Height(R.X, R.Y);
	// Colour and light of the snow come from five places. The outer ones are exact, so that the border of the strip does not show.
	struct Ground { double SX, SY; Color C; };
	const auto Look = [&](double S)
	{
		const double X = R.X + Across.X * S, Y = R.Y + Across.Y * S;
		const Vec N = CourseMesh::ShadeNormal(X, Y);
		return Ground{N.X / N.Z, N.Y / N.Z, CourseMesh::ShownColor(X, Y, N)};
	};
	constexpr std::array<int, 5> Known{0, 2, 7, 12, 14};
	const std::array<Ground, 5> G{Look(Place(0)), Look(Place(2)), Look(0), Look(Place(12)), Look(Place(14))};
	Points Out;
	for (int K = 0; K < PointsAcross; ++K)
	{
		const size_t Index = static_cast<size_t>(K);
		const double S = Place(K), X = R.X + Across.X * S, Y = R.Y + Across.Y * S;
		Out.At[Index] = {X, Y, (Slope::IsDrop(X, Y) ? Middle : Slope::Height(X, Y)) + Rise(K)};
		const int A = std::max(K - 1, 0), B = std::min(K + 1, PointsAcross - 1);
		// At the border the normal is that of the snow.
		const bool bBorder = K == 0 || K == PointsAcross - 1;
		const double Slant = bBorder || (K == 1 && Left[6][1] < 0.004) || (K == PointsAcross - 2 && Right[6][1] < 0.004) ? 0 : (Rise(B) - Rise(A)) / (Place(B) - Place(A));
		size_t Next = 1;
		while (Known[Next] < K) ++Next;
		const Ground &P = G[Next - 1], &Q = G[Next];
		const double From = Place(Known[Next - 1]), T = (S - From) / (Place(Known[Next]) - From);
		const auto Between = [T](double V, double W) { return V + (W - V) * T; };
		Out.Normal[Index] = Vec{Between(P.SX, Q.SX) - Across.X * Slant, Between(P.SY, Q.SY) - Across.Y * Slant, 1}.Unit();
		// Pressed snow is a little darker and more blue.
		const double Pressed = bBorder ? 0 : 0.6 * std::clamp(-Rise(K) / 0.16, 0.0, 1.0);
		const auto Mix = [&](float V, float W, double To) { const double C = Between(V, W); return static_cast<float>(C + (To - C) * Pressed); };
		Out.Tint[Index] = {Mix(P.C.R, Q.C.R, 0.42), Mix(P.C.G, Q.C.G, 0.53), Mix(P.C.B, Q.C.B, 0.68), Mix(P.C.A, Q.C.A, 0)};
	}
	return Out;
}

/** The four rows that close a groove, in the direction Way: 1 = in front of the last row, -1 = behind the first row. */
inline std::array<Row, EndRows> MakeEnd(const Row& From, double Way)
{
	constexpr double Along[EndRows] = {0.18, 0.36, 0.50, 0.68}, Deep[EndRows] = {0.80, 0.35, 0, 0}, Lift[EndRows] = {0, 0, 0.004, -0.04};
	std::array<Row, EndRows> Rows;
	Row Last = From;
	bool bEdge = false;
	for (size_t K = 0; K < EndRows; ++K)
	{
		Row R = From;
		R.X += From.DX * Along[K] * Way;
		R.Y += From.DY * Along[K] * Way;
		R.Depth *= Deep[K];
		R.Bank *= Deep[K];
		R.Lift = Lift[K];
		// No snow in the air in front of a lip.
		if (R.Tunnel >= 0) bEdge = bEdge || R.X > Slope::ActiveTunnel(R.Tunnel).Exit || R.X < Slope::ActiveTunnel(R.Tunnel).Mouth - Slope::TunnelIn;
		else bEdge = bEdge || Slope::IsDrop(R.X, R.Y) || std::abs(Slope::Height(R.X, R.Y) - Slope::Height(Last.X, Last.Y)) > 0.6;
		if (bEdge) { R.X = Last.X; R.Y = Last.Y; }
		else Last = R;
		Rows[K] = R;
	}
	return Rows;
}

/**
 * The path of one groove. Go() adds the movement of one frame. Rows() are all rows of the current strip:
 * the fixed rows, the row below the board, and the soft end.
 */
class Path
{
public:
	/** Begins a groove, and closes it behind the board. */
	void Begin(double X, double Y, double DX, double DY, const Contact& C)
	{
		Fixed.clear();
		const Row First{X, Y, DX, DY, C.Half, C.Depth, C.Bank, 0, C.Tunnel};
		const auto Tail = MakeEnd(First, -1);
		for (size_t K = EndRows; K-- > 0;) Fixed.push_back(Tail[K]);
		Fixed.push_back(First);
		Live = First;
		NewFrom = 0;
	}

	/** Moves the board. DX, DY: direction of travel, length 1. Returns true if the strip is full: then show it, and call Next(). */
	bool Go(double X, double Y, double DX, double DY, const Contact& C)
	{
		const Row A = Fixed.back();
		const double Long = std::hypot(X - A.X, Y - A.Y);
		NewFrom = Fixed.size() - 1;
		const int Steps = std::max(1, static_cast<int>(Long / Spacing));
		// A soft curve from the last row to the board, with the correct direction at both ends.
		for (int K = 1; K <= Steps; ++K)
		{
			const double T = static_cast<double>(K) / Steps, U = 1 - T;
			const double H0 = U * U * (1 + 2 * T), H1 = T * U * U * Long, H2 = T * T * (3 - 2 * T), H3 = -T * T * U * Long;
			Row R;
			R.Tunnel = A.Tunnel;
			R.X = A.X * H0 + A.DX * H1 + X * H2 + DX * H3;
			R.Y = A.Y * H0 + A.DY * H1 + Y * H2 + DY * H3;
			const double VX = A.DX + (DX - A.DX) * T, VY = A.DY + (DY - A.DY) * T, V = std::max(std::hypot(VX, VY), 1e-6);
			R.DX = VX / V; R.DY = VY / V;
			// Width and depth change softly along the path.
			const double Part = 1 - std::exp(-Long * T / 0.7);
			R.Half = A.Half + (C.Half - A.Half) * Part;
			R.Depth = A.Depth + (C.Depth - A.Depth) * Part;
			R.Bank = A.Bank + (C.Bank - A.Bank) * Part;
			Live = R;
			if (Long >= Spacing && !Full()) Fixed.push_back(R);
		}
		return Full();
	}

	/** Continues in a new strip from the last fixed row. */
	void Next()
	{
		const Row Last = Fixed.back();
		Fixed.assign(1, Last);
		NewFrom = 0;
	}

	/** Always RowsInStrip rows. The rows after the end are all at one place, so they do not show. */
	std::vector<Row> Rows() const
	{
		std::vector<Row> Out = Fixed;
		if (!Full())
		{
			if (Live.X != Out.back().X || Live.Y != Out.back().Y) Out.push_back(Live);
			for (const Row& R : MakeEnd(Live, 1)) Out.push_back(R);
		}
		Out.resize(RowsInStrip, Out.back());
		return Out;
	}

	/** The first row that Go() can have changed. */
	size_t FirstNew() const { return NewFrom; }
	bool Full() const { return Fixed.size() + EndRows + 1 >= RowsInStrip; }

private:
	std::vector<Row> Fixed;
	Row Live;
	size_t NewFrom = 0;
};

/** Half the width of the snow that must go down below a row, and how far. The border of the strip covers the step at its side. */
inline double CutHalf(const Row& R) { return R.Half + WallWidth(R.Depth) + 0.13; }
inline double CutDepth(const Row& R) { return R.Depth + 0.07; }
/** Only between two rows that are both pressed down, so that no hole shows at an end. */
inline bool HasCut(const Row& A, const Row& B) { return A.Depth > 0 && B.Depth > 0 && A.Tunnel < 0 && B.Tunnel < 0; }

/** Triangles of one strip, with their upper side up. */
inline std::vector<int> Triangles()
{
	std::vector<int> Out;
	for (int I = 0; I + 1 < RowsInStrip; ++I)
	{
		for (int K = 0; K + 1 < PointsAcross; ++K)
		{
			const int A = I * PointsAcross + K, Down = A + PointsAcross;
			Out.insert(Out.end(), {A, A + 1, Down, A + 1, Down + 1, Down});
		}
	}
	return Out;
}
}
