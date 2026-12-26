#pragma once

// The groove of the board. Plain C++ with no Unreal types, tested by Tests/run.sh. Units: metres.
// A groove is a strip of snow that follows the path of the board. Its rows lie across the path, so it is smooth
// along the path and has clear walls at the sides, and it is as wide as the part of the board that touches the snow.
// SnowTrack.h lowers the snow below the strip.

#include <array>

#include "CourseMesh.h"

namespace SnowRibbon
{
namespace Slope = RiderSim::Slope;
using CourseMesh::Color;
using RiderSim::Vec;

constexpr double Spacing = 0.2;    // Between two rows.
constexpr int RowsInStrip = 64;    // One mesh. The last rows are the soft end below the board.
constexpr int EndRows = 4;
constexpr int PointsAcross = 15;
constexpr double BankSide = 0.30;  // Width of the pushed-up snow at each side.

/** What the board does to the snow: half the width of the contact, and its depth. */
struct Contact
{
	double Half = 0.14, Depth = 0.12;
};

/** Steer: -1 to 1. Slip: angle between the board and its path, radians. Impact: 0 to 1, after a landing. */
inline Contact BoardContact(double Steer, double Slip, double Impact)
{
	const double Edge = std::min(std::abs(Steer), 1.0), Turn = std::min(std::abs(std::sin(Slip)), 1.0);
	// Flat, the full base touches. In a turn only one edge does, and it cuts deeper. Sideways, the length of the board counts.
	const double Wide = 0.28 - 0.13 * Edge;
	return {0.5 * (Wide * std::sqrt(1 - Turn * Turn) + 1.2 * Turn), 0.10 + 0.05 * Edge + 0.12 * std::clamp(Impact, 0.0, 1.0)};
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
	double Half = 0.14, Depth = 0;
	double Lift = 0;                     // The two ends of a groove go below the snow, so that no edge shows.
};

inline double WallWidth(double Depth) { return 0.03 + 0.35 * Depth; }
/** From the middle line to the last point of a row. */
inline double Reach(const Row& R) { return R.Half + WallWidth(R.Depth) + BankSide; }

/** One side of a row: distance from the middle line and height above the snow. */
inline std::array<std::array<double, 2>, 8> Profile(const Row& R)
{
	const double W = WallWidth(R.Depth), Out = R.Half + W, Bank = 0.32 * R.Depth;
	std::array<std::array<double, 2>, 8> P{{{0, -R.Depth}, {0.75 * R.Half, -R.Depth}, {R.Half, -0.90 * R.Depth}, {R.Half + 0.55 * W, -0.40 * R.Depth},
		{Out, 0.35 * Bank}, {Out + 0.07, Bank}, {Out + 0.16, 0.45 * Bank}, {Out + BankSide, -0.03}}};
	for (size_t K = 0; K < 7; ++K) P[K][1] += R.Lift;
	return P;
}

struct Points
{
	std::array<Vec, PointsAcross> At, Normal;
	std::array<Color, PointsAcross> Tint;
};

inline Points MakePoints(const Row& R)
{
	const auto Side = Profile(R);
	const Vec Across{-R.DY, R.DX, 0};
	const auto Place = [&](int K) { return (K < 7 ? -1.0 : 1.0) * Side[static_cast<size_t>(std::abs(K - 7))][0]; };
	const auto Rise = [&](int K) { return Side[static_cast<size_t>(std::abs(K - 7))][1]; };
	const double Middle = Slope::Height(R.X, R.Y);
	// Colour and light of the snow come from the middle and the two sides.
	struct Ground { double SX, SY; Color C; };
	const auto Look = [&](double S)
	{
		const double X = R.X + Across.X * S, Y = R.Y + Across.Y * S;
		const Vec N = CourseMesh::ShadeNormal(X, Y);
		return Ground{N.X / N.Z, N.Y / N.Z, CourseMesh::ShownColor(X, Y, N)};
	};
	const double Far = Side[7][0];
	const std::array<Ground, 3> G{Look(-Far), Look(0), Look(Far)};
	Points Out;
	for (int K = 0; K < PointsAcross; ++K)
	{
		const size_t Index = static_cast<size_t>(K);
		const double S = Place(K), X = R.X + Across.X * S, Y = R.Y + Across.Y * S;
		Out.At[Index] = {X, Y, (Slope::IsDrop(X, Y) ? Middle : Slope::Height(X, Y)) + Rise(K)};
		const int A = std::max(K - 1, 0), B = std::min(K + 1, PointsAcross - 1);
		// At the outer points the normal is that of the snow, so that the strip has no visible border.
		const double Slant = K == 0 || K == PointsAcross - 1 ? 0 : (Rise(B) - Rise(A)) / (Place(B) - Place(A));
		const Ground &P = S < 0 ? G[0] : G[1], &Q = S < 0 ? G[1] : G[2];
		const double T = S < 0 ? 1 + S / Far : S / Far;
		const auto Between = [T](double V, double W) { return V + (W - V) * T; };
		Out.Normal[Index] = Vec{Between(P.SX, Q.SX) - Across.X * Slant, Between(P.SY, Q.SY) - Across.Y * Slant, 1}.Unit();
		// Pressed snow is a little darker and more blue.
		const double Pressed = 0.6 * std::clamp(-Rise(K) / 0.16, 0.0, 1.0) * (std::abs(K - 7) == 7 ? 0 : 1);
		const auto Mix = [&](float V, float W, double To) { const double C = Between(V, W); return static_cast<float>(C + (To - C) * Pressed); };
		Out.Tint[Index] = {Mix(P.C.R, Q.C.R, 0.42), Mix(P.C.G, Q.C.G, 0.53), Mix(P.C.B, Q.C.B, 0.68), Mix(P.C.A, Q.C.A, 0)};
	}
	return Out;
}

/** The four rows that close a groove, in the direction Way: 1 = in front of the last row, -1 = behind the first row. */
inline std::array<Row, EndRows> MakeEnd(const Row& From, double Way)
{
	constexpr double Along[EndRows] = {0.18, 0.36, 0.50, 0.68}, Deep[EndRows] = {0.80, 0.35, 0, 0}, Lift[EndRows] = {0, 0, 0.012, -0.04};
	std::array<Row, EndRows> Rows;
	Row Last = From;
	bool bEdge = false;
	for (size_t K = 0; K < EndRows; ++K)
	{
		Row R = From;
		R.X += From.DX * Along[K] * Way;
		R.Y += From.DY * Along[K] * Way;
		R.Depth *= Deep[K];
		R.Lift = Lift[K];
		// No snow in the air in front of a lip.
		bEdge = bEdge || Slope::IsDrop(R.X, R.Y) || std::abs(Slope::Height(R.X, R.Y) - Slope::Height(Last.X, Last.Y)) > 0.6;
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
		const Row First{X, Y, DX, DY, C.Half, C.Depth, 0};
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
			R.X = A.X * H0 + A.DX * H1 + X * H2 + DX * H3;
			R.Y = A.Y * H0 + A.DY * H1 + Y * H2 + DY * H3;
			const double VX = A.DX + (DX - A.DX) * T, VY = A.DY + (DY - A.DY) * T, V = std::max(std::hypot(VX, VY), 1e-6);
			R.DX = VX / V; R.DY = VY / V;
			// Width and depth change softly along the path.
			const double Part = 1 - std::exp(-Long * T / 0.7);
			R.Half = A.Half + (C.Half - A.Half) * Part;
			R.Depth = A.Depth + (C.Depth - A.Depth) * Part;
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

/** Half the width of the snow that must go down below a row, and how far. The bank of the strip covers the step at its side. */
inline double CutHalf(const Row& R) { return R.Half + WallWidth(R.Depth) + 0.13; }
inline double CutDepth(const Row& R) { return R.Depth + 0.07; }
/** Only between two rows that are both pressed down, so that no hole shows at an end. */
inline bool HasCut(const Row& A, const Row& B) { return A.Depth > 0 && B.Depth > 0; }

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
