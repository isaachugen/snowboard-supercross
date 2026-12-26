#pragma once

// The narrow lanes of the mountain courses. Plain C++ with no Unreal types. Course.h includes this file.
// Each course has three strands: left, middle and right. They split, run beside each other and meet again, so a rider can
// choose a new way at each meeting. Ribs of rock and forest stand between the strands, and steep walls outside them.

namespace RiderSim
{
namespace Slope
{
	/** Which strands are together at a place. */
	enum class Meet : uint8_t { None, Left, Right, All }; // Left = left + middle, Right = middle + right.

	/** One place along the course. Between two places the strands move softly. Lift = height above or below the normal ground. */
	struct LaneNode { double X; Meet Kind; double Shift = 0, LiftL = 0, LiftM = 0, LiftR = 0; };
	struct LaneJump { int Strand; double Lip, Length, Height; };
	struct LaneRail { int Strand; double X0, X1, Side; };
	struct LanePlan
	{
		double Half = 7.5;   // Half width of the floor of a lane.
		double Wall = 14;    // Height of the ribs and of the first part of the outer walls.
		double Trees = 0.7;  // Chance of a tree or rock in each cell of a rib.
		std::vector<LaneNode> Nodes;
		std::vector<LaneJump> Jumps;
		std::vector<LaneRail> Rails;
	};

	inline LanePlan MakeLanes(const std::string& Name)
	{
		using enum Meet;
		LanePlan P;
		if (Name == "Larch Run")
		{
			// Forest: bright and forgiving. Three ways between the trees, and wide meetings.
			P.Half = 8.0; P.Wall = 16; P.Trees = 1.25;
			P.Nodes = {{0, All}, {110, All}, {270, None, 0, 3, -2, 2}, {470, Left, 0, 0, 0, 4}, {640, None, 4, 5, -3, 2}, {820, Right, 0, 4, 0, 0},
				{980, All}, {1150, None, -4, -4, 4, 0}, {1330, Left, -4, -2, -2, 4}, {1500, None, 0, 4, -3, 3}, {1670, Right, 4, -4, 0, 0}, {1850, None, 0, 3, 4, -4},
				{2020, All}, {2190, None, 0, -3, 3, 5}, {2370, Right, -4, 5, 0, 0}, {2540, Left, 4, 0, 0, -4}, {2700, None, 0, 4, -2, 3}, {2860, All}, {3050, All}};
			P.Jumps = {{1, 330, 24, 7}, {0, 400, 20, 5}, {2, 560, 22, 6}, {1, 700, 22, 6}, {0, 870, 24, 7}, {1, 1010, 34, 12}, {2, 1240, 22, 6}, {0, 1420, 22, 6},
				{1, 1560, 22, 6}, {2, 1590, 20, 5}, {0, 1760, 24, 7}, {1, 1930, 20, 5}, {1, 2060, 36, 13}, {0, 2280, 22, 6}, {2, 2440, 22, 6}, {0, 2620, 20, 5}, {1, 2828, 34, 11}};
			P.Rails = {{0, 560, 625, -3}, {2, 700, 770, 3}, {1, 1180, 1245, 0}, {2, 1390, 1460, 0}, {1, 1726, 1790, 4}, {2, 1860, 1930, 0}, {1, 2230, 2300, 0}, {0, 2440, 2505, 0}, {2, 2640, 2710, 0}};
		}
		else if (Name == "Blue Hollow")
		{
			// Ice canyon: the narrowest lanes and the highest walls.
			P.Half = 7.5; P.Wall = 19; P.Trees = 0.4;
			P.Nodes = {{0, All}, {100, All}, {250, Left, 4, 0, 0, 4}, {420, None, 0, 6, -4, 3}, {590, Right, 0, 7, 0, 0}, {760, None, -4, 3, -5, 6}, {930, All},
				{1090, None, 0, 7, -3, 2}, {1270, Right, 0, 5, -2, -2}, {1440, Left, -4, 0, 0, 6}, {1610, None, 0, -4, 5, 0}, {1780, All}, {1940, None, 0, -3, 2, 7},
				{2110, Left, 4, 0, 0, 8}, {2290, Right, 0, 6, 0, 0}, {2460, None, 0, 0, -5, 5}, {2640, All}, {2900, All}};
			P.Jumps = {{2, 330, 20, 5}, {1, 480, 22, 6}, {0, 520, 20, 5}, {2, 670, 22, 6}, {0, 700, 22, 7}, {1, 960, 34, 12}, {0, 1165, 20, 5}, {1, 1330, 22, 6}, {2, 1530, 22, 6},
				{0, 1700, 22, 6}, {1, 1810, 34, 12}, {2, 2030, 22, 7}, {0, 2190, 20, 5}, {0, 2370, 22, 6}, {2, 2540, 20, 5}, {1, 2640, 34, 12}};
			P.Rails = {{0, 300, 365, 0}, {2, 480, 545, 0}, {1, 800, 860, 0}, {2, 1130, 1200, 0}, {0, 1330, 1400, 0}, {1, 1640, 1705, 0}, {0, 2010, 2075, 0}, {2, 2170, 2240, 0}, {1, 2490, 2555, 0}};
		}
		else if (Name == "Hammer Ridge")
		{
			// Rock towers on a crest. Fast, with the largest jumps.
			P.Half = 8.0; P.Wall = 19; P.Trees = 0.55;
			P.Nodes = {{0, All}, {130, All}, {300, None, 0, 4, -3, 3}, {490, Right, 0, 6, 0, 0}, {670, All}, {850, None, -4, -4, 5, 2}, {1040, Left, 0, 0, 0, 6}, {1230, None, 0, 6, -5, 4},
				{1420, Right, 4, 5, 0, 0}, {1610, None, 0, 0, 6, -4}, {1790, All}, {1980, None, 4, 5, -4, 6}, {2170, Left, 0, 0, 0, 7}, {2350, Right, 0, 7, 0, 0}, {2540, None, -4, 4, -5, 3},
				{2720, All}, {2900, None, 0, -3, 5, 4}, {3080, All}, {3400, All}};
			P.Jumps = {{1, 380, 24, 7}, {0, 420, 22, 6}, {2, 580, 24, 7}, {1, 710, 38, 15}, {0, 940, 22, 6}, {2, 1130, 24, 7}, {1, 1160, 22, 6}, {0, 1330, 24, 7}, {1, 1510, 22, 6}, {2, 1690, 22, 6},
				{1, 1830, 38, 15}, {2, 2070, 22, 6}, {0, 2090, 24, 7}, {2, 2260, 24, 7}, {0, 2440, 24, 7}, {1, 2630, 22, 6}, {1, 2760, 36, 13}, {2, 2990, 20, 5}, {1, 3120, 40, 17}};
			P.Rails = {{2, 350, 420, 0}, {0, 560, 630, 0}, {1, 880, 950, 0}, {0, 1140, 1210, 0}, {2, 1300, 1370, 0}, {0, 1640, 1710, 0}, {1, 2010, 2080, 0}, {1, 2430, 2500, 0}, {2, 2590, 2660, 0}, {0, 2910, 2975, 0}};
		}
		else if (Name == "Lantern Cirque")
		{
			// Dusk: chutes between rock walls that end in open bowls.
			P.Half = 7.5; P.Wall = 20; P.Trees = 0.5;
			P.Nodes = {{0, All}, {120, All}, {290, Right, 0, 5, 0, 0}, {470, None, 0, 3, -4, 5}, {650, All}, {820, None, 4, 6, -4, 0}, {1000, Left, 0, 0, 0, 6}, {1180, None, -4, -4, 5, 2},
				{1360, All}, {1530, None, 0, 5, 0, 1}, {1710, Right, 4, 7, 0, 0}, {1890, Left, 0, 0, 0, 6}, {2060, None, 0, 4, -5, 3}, {2240, All}, {2410, None, 0, 1, 5, 6}, {2590, Left, 4, 0, 0, 5},
				{2770, None, 0, 6, -4, 2}, {2950, All}, {3250, All}};
			P.Jumps = {{0, 380, 24, 7}, {1, 560, 22, 6}, {2, 580, 20, 5}, {1, 690, 34, 12}, {0, 910, 22, 6}, {2, 1090, 22, 6}, {1, 1270, 22, 6}, {1, 1400, 34, 12}, {2, 1620, 22, 6}, {0, 1800, 24, 7},
				{2, 1970, 24, 7}, {1, 2150, 20, 5}, {1, 2280, 36, 13}, {0, 2500, 22, 6}, {2, 2680, 22, 6}, {0, 2860, 22, 6}, {1, 2990, 36, 14}};
			P.Rails = {{1, 340, 410, 0}, {0, 530, 595, 0}, {2, 850, 920, 0}, {0, 1080, 1150, 0}, {0, 1570, 1635, 0}, {1, 1760, 1830, 0}, {0, 2090, 2160, 0}, {1, 2440, 2510, 0}, {2, 2800, 2870, 0}};
		}
		return P;
	}

	/** Side, and lift, of one strand (0 = left, 1 = middle, 2 = right) at a node. */
	inline double NodeSide(const LaneNode& N, int Strand)
	{
		const double Way = Strand - 1.0;
		if (N.Kind == Meet::All) return N.Shift + 3.0 * Way;
		if (N.Kind == Meet::Left) return N.Shift + (Strand == 2 ? 24.0 : -15.0 + 1.5 * Way);
		if (N.Kind == Meet::Right) return N.Shift + (Strand == 0 ? -24.0 : 15.0 + 1.5 * (Way - 1));
		return N.Shift + 32.0 * Way;
	}
	inline double NodeLift(const LaneNode& N, int Strand) { return Strand == 0 ? N.LiftL : Strand == 1 ? N.LiftM : N.LiftR; }

	struct LanePlace { double Off = 0, Lift = 0; };

	inline LanePlace StrandAt(const LanePlan& P, int Strand, double X)
	{
		size_t K = 1;
		while (K + 1 < P.Nodes.size() && P.Nodes[K].X < X) ++K;
		const LaneNode &A = P.Nodes[K - 1], &B = P.Nodes[K];
		// The strands go quickly to their new side and are then straight, which gives room for jumps and rails.
		const double T = std::clamp((X - A.X) / (B.X - A.X), 0.0, 1.0), S = Smooth((T - 0.08) / 0.84);
		return {NodeSide(A, Strand) + (NodeSide(B, Strand) - NodeSide(A, Strand)) * S, NodeLift(A, Strand) + (NodeLift(B, Strand) - NodeLift(A, Strand)) * S};
	}

	/** Floor of a lane is wider at the start, at a meeting of all strands and in the finish area. */
	inline double LaneHalf(const LanePlan& P, double X)
	{
		double Wide = 6 * std::max(Smooth((150 - X) / 100), Smooth((X - P.Nodes[P.Nodes.size() - 2].X - 60) / 100) * 6);
		for (const LaneNode& N : P.Nodes) if (N.Kind == Meet::All) Wide = std::max(Wide, 4 * (1 - Smooth(std::abs(X - N.X - 20) / 90)));
		return P.Half + Wide;
	}

	/** Distance to the edge of the nearest lane. Less than 0 = in a lane. */
	inline double LaneGap(const LanePlan& P, double X, double Off)
	{
		double Gap = 1e9;
		for (int S = 0; S < 3; ++S) Gap = std::min(Gap, std::abs(Off - StrandAt(P, S, X).Off));
		return Gap - LaneHalf(P, X);
	}

	/** Distance from the centre line to the outer edge of the last lane on one side (-1 or 1). */
	inline double OuterEdge(const LanePlan& P, double X, double Side)
	{
		double Edge = -1e9;
		for (int S = 0; S < 3; ++S) Edge = std::max(Edge, Side * StrandAt(P, S, X).Off);
		return Edge + LaneHalf(P, X);
	}

	/** Side of the strand that is nearest. */
	inline double NearStrand(const LanePlan& P, double X, double Off)
	{
		double Best = StrandAt(P, 1, X).Off;
		for (const int S : {0, 2})
		{
			const double Side = StrandAt(P, S, X).Off;
			if (std::abs(Off - Side) < std::abs(Off - Best)) Best = Side;
		}
		return Best;
	}

	/** Number of different ways down: at each meeting, a rider can change to the other strand. */
	inline double CountWays(const LanePlan& P)
	{
		std::array<double, 3> Ways{1, 0, 0}; // All strands start together.
		bool bFirst = true;
		for (const LaneNode& N : P.Nodes)
		{
			if (N.Kind == Meet::None) { bFirst = false; continue; }
			const int From = N.Kind == Meet::Right ? 1 : 0, To = N.Kind == Meet::Left ? 1 : 2;
			double Sum = 0;
			for (int S = From; S <= To; ++S) Sum += Ways[static_cast<size_t>(S)];
			if (bFirst && N.Kind == Meet::All) { Ways = {1, 1, 1}; continue; }
			bFirst = false;
			for (int S = From; S <= To; ++S) Ways[static_cast<size_t>(S)] = Sum;
		}
		return Ways[1]; // All strands end together.
	}
}
}
