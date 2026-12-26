#pragma once

// The groove of the board. Plain C++ with no Unreal types, tested by Tests/run.sh. Units: metres.
// A groove is a strip of snow that follows the path of the board. Its rows lie across the path, so it is smooth
// along the path and has clear walls at the sides, and it is as wide as the part of the board that touches the snow.
// SnowTrack.h lowers the snow below the strip.

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include "CourseMesh.h"
#include "RiderSim.h"
#include "TunnelMesh.h"

namespace SnowRibbon
{
namespace Slope = RiderSim::Slope;
using CourseMesh::Color;
using RiderSim::Vec;

constexpr double Spacing = 0.09;   // Between two rows. Small, because a groove can cross an older one.
constexpr int RowsInStrip = 140;   // One mesh. The last rows are the soft end below the board.
constexpr int EndRows = 4;
constexpr int PointsAcross = 17, MiddlePoint = 8;
constexpr double Border = 0.36;    // Flat snow at each side of the groove. It covers the step in the fine snow below.

/**
 * What the board does to the snow: half the width of the contact, its depth, and the height of the snow that it pushes
 * to one side. Bank: positive = to the right of the path, negative = to the left, 0 = the powder is only pressed down.
 */
struct Contact
{
	double Half = 0.14, Depth = 0.12, Bank = 0;
	int Tunnel = -1; // Index of the ice tunnel, or -1 on the normal snow. One groove is only in one place.
	bool bCave = false; // Below the roof, where the snow shows the light of the cave and not of the sun.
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
	bool bCave = false;
	double S = 0;                        // Metres that the board made until here. A new groove starts 100 m later.
};

inline double WallWidth(double Depth) { return 0.03 + 0.35 * Depth; }
/** From the middle line to the last point of a row. */
inline double Reach(const Row& R) { return R.Half + WallWidth(R.Depth) + Border + std::abs(R.Bank); }

/** One side of a row (1 = right, -1 = left): distance from the middle line and height above the snow. */
inline std::array<std::array<double, 2>, 9> Profile(const Row& R, double Side)
{
	const double W = WallWidth(R.Depth), Out = R.Half + W, Bank = std::max(0.0, R.Bank * Side);
	std::array<std::array<double, 2>, 9> P{{{0, -R.Depth}, {0.75 * R.Half, -R.Depth}, {R.Half, -0.90 * R.Depth}, {R.Half + 0.55 * W, -0.40 * R.Depth},
		{Out, 0.45 * Bank}, {Out + 0.09 + 0.3 * Bank, Bank + 0.003}, {Out + 0.18 + 0.45 * Bank, 0.61 * Bank + 0.003}, {Out + 0.27 + 0.6 * Bank, 0.22 * Bank + 0.003}, {Out + Border + Bank, -0.03}}};
	// In a turn the board leans, so the inner side has no hard cut. The snow goes down in a long, soft curve.
	const double Soft = R.Bank * Side < 0 ? 0.9 * Slope::Smooth(std::abs(R.Bank) / 0.12) : 0.0;
	const double From = 0.40 * R.Half;
	for (size_t K = 1; K < 4; ++K)
	{
		const double T = (static_cast<double>(K) - 1) / 3;
		P[K][0] += (From + (Out - From) * T - P[K][0]) * Soft;
		P[K][1] += (-R.Depth * (1 - Slope::Smooth(T)) - P[K][1]) * Soft;
	}
	for (size_t K = 0; K < 8; ++K) P[K][1] += R.Lift;
	return P;
}

struct Points
{
	std::array<Vec, PointsAcross> At, Normal;
	std::array<Color, PointsAcross> Tint;
	std::array<double, PointsAcross> Ground{}; // Height of the snow without grooves.
};

/**
 * A row on the floor of an ice tunnel. The visible floor is lower than the riding height, so the groove lies on it and needs no hole.
 * Below the roof the strip shows its own light, as the floor does: its material is M_IceCave.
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
		const auto& One = K < MiddlePoint ? Left[static_cast<size_t>(MiddlePoint - K)] : Right[static_cast<size_t>(K - MiddlePoint)];
		const double S = K < MiddlePoint ? -One[0] : One[0], X = R.X + Across.X * S, Y = R.Y + Across.Y * S;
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
		const double Pressed = R.Depth > 0 && std::abs(K - MiddlePoint) < 4 ? 1.0 : 0.0;
		if (R.bCave) { Out.Tint[Index] = TunnelMesh::SnowLight(R.Tunnel, Out.At[Index], Out.Normal[Index], Pressed); continue; }
		const Color C = TunnelMesh::SnowOutside(Out.At[Index].X, Out.At[Index].Y, {0, 0, 1});
		const auto Mix = [Pressed](float V, double To) { return static_cast<float>(V + (To - V) * 0.45 * Pressed); };
		Out.Tint[Index] = {Mix(C.R, 0.42), Mix(C.G, 0.53), Mix(C.B, 0.68), 0};
	}
	return Out;
}

/** One straight part of an older groove. */
using Piece = std::pair<Row, Row>;
using Pieces = std::vector<Piece>;

/** Height of a groove above the snow at this distance from its middle line. Side: 1 = right, -1 = left. */
inline double HeightBeside(const Row& R, double Side, double Off)
{
	const auto P = Profile(R, Side);
	const bool bFlat = R.Bank * Side <= 0;
	const auto High = [&](size_t K) { return K + 1 == P.size() || (bFlat && K >= 4) ? 0.0 : P[K][1]; };
	for (size_t K = 1; K < P.size(); ++K)
		if (Off <= P[K][0]) return High(K - 1) + (High(K) - High(K - 1)) * (Off - P[K - 1][0]) / std::max(1e-9, P[K][0] - P[K - 1][0]);
	return 0;
}

/** What the older grooves made of the snow at a place: below 0 = pressed down, above 0 = a bank. */
inline double OlderHeight(const Pieces& Older, double X, double Y)
{
	double Low = 0, High = 0;
	for (const auto& [A, B] : Older)
	{
		const double LX = B.X - A.X, LY = B.Y - A.Y, Square = LX * LX + LY * LY;
		if (Square < 1e-10) continue;
		const double T = ((X - A.X) * LX + (Y - A.Y) * LY) / Square;
		if (T < -0.05 || T > 1.05) continue;
		const double Long = std::sqrt(Square), S = ((Y - A.Y) * LX - (X - A.X) * LY) / Long, U = std::clamp(T, 0.0, 1.0);
		Row R = A;
		R.Half += (B.Half - A.Half) * U;
		R.Depth += (B.Depth - A.Depth) * U;
		R.Bank += (B.Bank - A.Bank) * U;
		R.Lift = 0;
		const double Z = HeightBeside(R, S < 0 ? -1 : 1, std::abs(S));
		Low = std::min(Low, Z);
		High = std::max(High, Z);
	}
	return Low < -0.002 ? Low : High; // A groove went through the bank.
}

/** Older: the grooves that this one crosses. Its sides follow them, and its floor is never higher than theirs. */
inline Points MakePoints(const Row& R, const Pieces& Older = {})
{
	if (R.Tunnel >= 0) return MakeTunnelPoints(R);
	const auto Left = Profile(R, -1), Right = Profile(R, 1);
	const Vec Across{-R.DY, R.DX, 0};
	const auto Own = [&](int K) -> const std::array<double, 2>& { return K < MiddlePoint ? Left[static_cast<size_t>(MiddlePoint - K)] : Right[static_cast<size_t>(K - MiddlePoint)]; };
	const auto Place = [&](int K) { return K < MiddlePoint ? -Own(K)[0] : Own(K)[0]; };
	const double Middle = Slope::Height(R.X, R.Y);
	// Colour and light of the snow come from five places. The outer ones are exact, so that the border of the strip does not show.
	struct Ground { double SX, SY; Color C; };
	const auto Look = [&](double S)
	{
		const double X = R.X + Across.X * S, Y = R.Y + Across.Y * S;
		const Vec N = CourseMesh::ShadeNormal(X, Y);
		return Ground{N.X / N.Z, N.Y / N.Z, CourseMesh::ShownColor(X, Y, N)};
	};
	constexpr std::array<int, 5> Known{0, 2, MiddlePoint, PointsAcross - 3, PointsAcross - 1};
	const std::array<Ground, 5> G{Look(Place(0)), Look(Place(2)), Look(0), Look(Place(PointsAcross - 3)), Look(Place(PointsAcross - 1))};
	Points Out;
	std::array<double, PointsAcross> Rise;
	std::array<bool, PointsAcross> Follows{}; // The older groove gives the shape here.
	for (int K = 0; K < PointsAcross; ++K)
	{
		const size_t Index = static_cast<size_t>(K);
		Rise[Index] = Own(K)[1];
		if (Older.empty()) continue;
		const double S = Place(K), Before = OlderHeight(Older, R.X + Across.X * S, R.Y + Across.Y * S);
		if (Before == 0) continue;
		const bool bFloor = std::abs(K - MiddlePoint) < 4 && R.Depth > 0;
		const double Mine = Own(K)[1];
		if (bFloor) { Follows[Index] = Before < Mine; Rise[Index] = std::min(Mine, Before); }
		else
		{
			const double Bank = std::max(0.0, Mine - 0.003), Rest = Mine - Bank;
			Follows[Index] = std::abs(Before) > Bank;
			Rise[Index] = Rest + (Before < 0 ? Before + 0.6 * Bank : std::max(Before, Bank));
		}
	}
	for (int K = 0; K < PointsAcross; ++K)
	{
		const size_t Index = static_cast<size_t>(K);
		const double S = Place(K), X = R.X + Across.X * S, Y = R.Y + Across.Y * S;
		const double Snow = Slope::IsDrop(X, Y) ? Middle : Slope::Height(X, Y);
		Out.At[Index] = {X, Y, Snow + Rise[Index]};
		Out.Ground[Index] = Snow;
		const int A = std::max(K - 1, 0), B = std::min(K + 1, PointsAcross - 1);
		// At the border the normal is that of the snow.
		const bool bBorder = K == 0 || K == PointsAcross - 1;
		const bool bFlat = bBorder || (std::abs(K - MiddlePoint) > 5 && R.Bank * (K < MiddlePoint ? -1 : 1) < 0.004);
		double Slant = bFlat ? 0 : (Rise[static_cast<size_t>(B)] - Rise[static_cast<size_t>(A)]) / (Place(B) - Place(A)), Along = 0;
		if (Follows[Index])
		{
			constexpr double Step = 0.05;
			const auto Change = [&](double DX, double DY) { return (OlderHeight(Older, X + DX * Step, Y + DY * Step) - OlderHeight(Older, X - DX * Step, Y - DY * Step)) / (2 * Step); };
			Along = Change(R.DX, R.DY);
			if (bFlat) Slant = Change(Across.X, Across.Y);
		}
		size_t Next = 1;
		while (Known[Next] < K) ++Next;
		const Ground &P = G[Next - 1], &Q = G[Next];
		const double From = Place(Known[Next - 1]), T = (S - From) / (Place(Known[Next]) - From);
		const auto Between = [T](double V, double W) { return V + (W - V) * T; };
		Out.Normal[Index] = Vec{Between(P.SX, Q.SX) - Across.X * Slant - R.DX * Along, Between(P.SY, Q.SY) - Across.Y * Slant - R.DY * Along, 1}.Unit();
		// Pressed snow is a little darker and more blue.
		const double Pressed = 0.6 * std::clamp(-(Rise[Index] - (bBorder ? Own(K)[1] : 0)) / 0.16, 0.0, 1.0);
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
		R.S += Along[K] * Way;
		// No snow in the air in front of a lip.
		if (R.Tunnel >= 0) bEdge = bEdge || R.X > Slope::ActiveTunnel(R.Tunnel).Exit || R.X < Slope::ActiveTunnel(R.Tunnel).Mouth - (R.bCave ? 0 : Slope::TunnelIn) || (!R.bCave && R.X > Slope::ActiveTunnel(R.Tunnel).Mouth);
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
		const Row First{X, Y, DX, DY, C.Half, C.Depth, C.Bank, 0, C.Tunnel, C.bCave, Live.S + 100};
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
			R.bCave = A.bCave;
			R.S = A.S + Long * T;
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

/** All grooves that the player can see, in the order in which they were made. */
class Grooves
{
public:
	struct Strip
	{
		std::vector<Row> Rows;
		std::vector<Vec> At, Normal;
		std::vector<Color> Tint;
		std::vector<double> Ground;
		double X0 = 1e9, X1 = -1e9, Y0 = 1e9, Y1 = -1e9; // Only grows.
	};
	std::vector<Strip> Strips;

	void Begin() { Strips.emplace_back(); }
	void RemoveFirst() { if (!Strips.empty()) Strips.erase(Strips.begin()); }

	/** Makes the points of the last strip again, from this row on. */
	void Show(const std::vector<Row>& Rows, size_t From)
	{
		Strip& S = Strips.back();
		const size_t Before = S.Rows.empty() ? 0 : From, Count = Rows.size() * PointsAcross;
		S.Rows = Rows;
		S.At.resize(Count); S.Normal.resize(Count); S.Tint.resize(Count); S.Ground.resize(Count);
		for (size_t K = Before; K < Rows.size(); ++K)
		{
			const Row& R = Rows[K];
			const bool bSame = K > 0 && R.X == Rows[K - 1].X && R.Y == Rows[K - 1].Y;
			Points P;
			if (!bSame)
			{
				P = MakePoints(R, Near(R));
				const double Wide = Reach(R) + 0.3;
				S.X0 = std::min(S.X0, R.X - Wide); S.X1 = std::max(S.X1, R.X + Wide);
				S.Y0 = std::min(S.Y0, R.Y - Wide); S.Y1 = std::max(S.Y1, R.Y + Wide);
			}
			for (size_t Q = 0; Q < PointsAcross; ++Q)
			{
				const size_t To = K * PointsAcross + Q, Same = To - PointsAcross;
				S.At[To] = bSame ? S.At[Same] : P.At[Q];
				S.Normal[To] = bSame ? S.Normal[Same] : P.Normal[Q];
				S.Tint[To] = bSame ? S.Tint[Same] : P.Tint[Q];
				S.Ground[To] = bSame ? S.Ground[Same] : P.Ground[Q];
			}
		}
	}

	/** Moves older grooves down below the last strip, so that they do not show through it. Returns the strips that changed. */
	std::vector<size_t> Press(size_t From)
	{
		std::vector<size_t> Changed;
		const std::vector<Row> New = Strips.back().Rows;
		for (size_t N = 0; N < Strips.size(); ++N)
		{
			Strip& Old = Strips[N];
			bool bChanged = false;
			for (size_t K = From + 1; K < New.size(); ++K)
			{
				const Row &A = New[K - 1], &B = New[K];
				if (!HasCut(A, B)) continue;
				const double LX = B.X - A.X, LY = B.Y - A.Y, Long = std::hypot(LX, LY), Half = std::max(CutHalf(A), CutHalf(B)), Depth = std::max(CutDepth(A), CutDepth(B));
				if (Long < 1e-6 || B.X < Old.X0 - Half || B.X > Old.X1 + Half || B.Y < Old.Y0 - Half || B.Y > Old.Y1 + Half) continue;
				for (size_t M = 0; M < Old.Rows.size(); ++M)
				{
					const Row& R = Old.Rows[M];
					if (R.Tunnel >= 0 || R.S > A.S - Apart || std::hypot(R.X - B.X, R.Y - B.Y) > Reach(R) + Half + Long) continue;
					for (size_t Q = M * PointsAcross; Q < (M + 1) * PointsAcross; ++Q)
					{
						const double PX = Old.At[Q].X - A.X, PY = Old.At[Q].Y - A.Y, T = (PX * LX + PY * LY) / Long;
						if (T < -0.05 || T > Long + 0.05 || std::abs(PY * LX - PX * LY) > Half * Long) continue;
						const double Low = Old.Ground[Q] - Depth - Deeper(Old, Q);
						if (Old.At[Q].Z <= Low + 1e-6) continue;
						Old.At[Q].Z = Low;
						bChanged = true;
					}
				}
			}
			if (bChanged) Changed.push_back(N);
		}
		return Changed;
	}

private:
	static constexpr double Apart = 3.0; // Nearer parts of the same path are not another groove.

	/** The older floor can be the deeper one. Then its mesh goes below that floor. */
	static double Deeper(const Strip& Old, size_t Q)
	{
		const Row& R = Old.Rows[Q / PointsAcross];
		return std::max(0.0, R.Depth - 0.04);
	}

	Pieces Near(const Row& R) const
	{
		Pieces Out;
		if (R.Tunnel >= 0) return Out;
		const double Wide = Reach(R);
		for (const Strip& Old : Strips)
		{
			if (R.X < Old.X0 - Wide || R.X > Old.X1 + Wide || R.Y < Old.Y0 - Wide || R.Y > Old.Y1 + Wide) continue;
			for (size_t K = 1; K < Old.Rows.size(); ++K)
			{
				const Row &A = Old.Rows[K - 1], &B = Old.Rows[K];
				if (A.Tunnel >= 0 || B.S > R.S - Apart || (A.X == B.X && A.Y == B.Y)) continue;
				if (std::hypot(B.X - R.X, B.Y - R.Y) < Wide + Reach(B) + 0.3) Out.emplace_back(A, B);
			}
		}
		return Out;
	}
};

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
