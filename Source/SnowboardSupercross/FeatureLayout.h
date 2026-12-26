#pragma once

// The models of the mine railways, fallen trunks, wrecks and old trees. CourseFeatures.h has the places and the solid parts.
// Plain C++ with no Unreal types, so Tests/features.sh can examine it. Units: metres and degrees.
// The same course always gives the same result. Art/make_features.py makes the models.

#include "CourseFeatures.h"
#include "VenueLayout.h"

namespace FeatureLayout
{
namespace Slope = RiderSim::Slope;
using RiderSim::Vec;
using Item = VenueLayout::Item; // The directions are the same as in Unreal.

/** How the game shows one model. Art/make_features.py writes the same numbers to Art/features/features.json, and Scripts/import_features.py uses them. */
struct ModelRule
{
	const char* Name;
	double Cull;       // Metres. The model disappears at this distance.
	double Radius;     // For the detail levels.
	Vec Low, High;     // A simple box that shows the place if the model is missing.
	int Triangles[4];  // Of the detail levels, the near one first. 0 = the level does not exist.
	double Screen[3];  // Part of the screen height below which the second, third and fourth level start.

	/** Triangles at this size on the screen. */
	int At(double Size) const
	{
		int Level = 0;
		while (Level < 3 && Triangles[Level + 1] > 0 && Size < Screen[Level]) ++Level;
		return Triangles[Level];
	}
};

inline const std::vector<ModelRule>& Rules()
{
	static const std::vector<ModelRule> List = {
		{"mine_track_a", 420, 2.9, {-0.03, -1.9, -1.49}, {4.03, 1.9, 0}, {1700, 475, 76, 0}, {0.3, 0.09, 0}},
		{"mine_track_b", 420, 2.9, {-0.03, -1.9, -1.49}, {4.03, 1.9, 0}, {1640, 458, 75, 0}, {0.3, 0.09, 0}},
		{"mine_deck", 520, 2.3, {-0.12, -1.06, -0.6}, {4.12, 0.86, -0}, {1700, 475, 65, 0}, {0.3, 0.09, 0}},
		{"mine_end", 520, 1.8, {-0.13, -1.1, -1.02}, {2.8, 0.71, 0}, {1356, 384, 76, 0}, {0.3, 0.09, 0}},
		{"mine_bent", 600, 2.4, {-0.27, -1.59, -4.22}, {0.27, 1.58, -0.57}, {780, 215, 60, 0}, {0.3, 0.09, 0}},
		{"mine_bent_high", 700, 4.5, {-0.27, -2.29, -8.22}, {0.28, 2.28, -0.57}, {1600, 445, 122, 0}, {0.3, 0.09, 0}},
		{"mine_portal", 700, 5.4, {-0.2, -3.72, 5.9}, {0.22, 3.71, 6.38}, {1386, 385, 0, 0}, {0.3, 0, 0}},
		{"mine_cart", 350, 1.5, {-1.19, -0.6, -0.04}, {1.19, 0.59, 1.24}, {3199, 888, 155, 0}, {0.3, 0.09, 0}},
		{"mine_hopper", 900, 5.8, {-2.75, -2.35, -1.61}, {2.8, 2.83, 7.27}, {4200, 1161, 0, 0}, {0.3, 0, 0}},
		{"giant_trunk", 700, 17.7, {-0.67, -4.66, -5.98}, {33.08, 4.11, 0.41}, {13999, 4198, 931, 0}, {0.3, 0.09, 0}},
		{"hollow_log", 500, 8.4, {-7.26, -3.04, 3.2}, {7.39, 3.1, 4.22}, {7052, 1972, 491, 0}, {0.3, 0.09, 0}},
		{"wreck_bus", 700, 5.6, {-0.36, -1.32, -3.01}, {10.27, 1.32, 0.24}, {11971, 3323, 629, 0}, {0.3, 0.09, 0}},
		{"wreck_plane", 700, 7.9, {0, -2.26, -1.94}, {14, 5.08, 0.68}, {7668, 2143, 448, 0}, {0.3, 0.09, 0}},
		{"wreck_groomer", 600, 3.8, {-2.27, -2.09, -1.11}, {3.08, 1.99, 2.47}, {11996, 3356, 506, 0}, {0.3, 0.09, 0}},
		{"wreck_cabin", 500, 2.5, {-1.37, -0.92, -0.58}, {1.06, 1.32, 3.09}, {2516, 701, 138, 0}, {0.3, 0.09, 0}},
		{"big_tree_a", 1400, 28.5, {-1.4, -1.4, -1.4}, {1.4, 1.4, 42.12}, {13172, 3552, 943, 8}, {1.6, 0.7, 0.09}},
		{"big_tree_b", 1400, 23.8, {-1.4, -1.4, -1.4}, {1.4, 1.4, 34.24}, {12022, 3288, 1022, 8}, {1.6, 0.7, 0.09}},
		{"big_tree_c", 1400, 25.8, {-1.4, -1.4, -1.4}, {1.4, 1.4, 32.06}, {10864, 2148, 495, 8}, {1.6, 0.7, 0.09}},
		{"big_tree_d", 1400, 29.6, {-1.4, -1.4, -1.4}, {1.4, 1.4, 45.07}, {12764, 3396, 895, 8}, {1.6, 0.7, 0.09}},
	};
	return List;
}

/** Lengths of the models that a rider can grind, from the first to the last point of the line. */
constexpr double TrunkLength = 32.0, BusLength = 10.0, PlaneLength = 14.0;
constexpr double BentTall = 3.0, BentHighTall = 7.0; // The visible part of the supports. 1.2 m more are in the snow.
constexpr double CartSpace = 2.0;

inline Item Along(const char* Model, const Vec& A, const Vec& B, double Length)
{
	const Vec D = B - A;
	Item I;
	I.Model = Model;
	I.X = A.X; I.Y = A.Y; I.Z = A.Z;
	I.Yaw = std::atan2(D.Y, D.X) / RiderSim::Rad;
	I.Pitch = std::atan2(D.Z, std::hypot(D.X, D.Y)) / RiderSim::Rad;
	I.ScaleX = D.Size() / Length;
	return I;
}

/** Puts a model on the snow. bLie: it leans as the slope does. Trees stay vertical. */
inline Item OnSlope(const char* Model, double X, double Y, double Yaw, double Scale, bool bLie, double Reach = 2.5)
{
	Item I;
	I.Model = Model;
	I.X = X; I.Y = Y; I.Z = Slope::Height(X, Y);
	I.Yaw = Yaw;
	I.ScaleX = I.ScaleY = I.ScaleZ = Scale;
	if (std::string_view(Model).substr(0, 8) == "big_tree")
	{
		// On a steep rib the lower side of the trunk must reach the snow. The model has 1.4 m below its origin.
		double Low = I.Z;
		for (int K = 0; K < 8; ++K) Low = std::min(Low, Slope::Height(X + 2.2 * Scale * std::cos(K * RiderSim::Pi / 4), Y + 2.2 * Scale * std::sin(K * RiderSim::Pi / 4)));
		I.Z = std::min(I.Z, Low + 0.9);
	}
	if (bLie)
	{
		const double C = std::cos(Yaw * RiderSim::Rad) * Reach, S = std::sin(Yaw * RiderSim::Rad) * Reach;
		const double F = Slope::Height(X + C, Y + S), B = Slope::Height(X - C, Y - S), R = Slope::Height(X - S, Y + C), L = Slope::Height(X + S, Y - C);
		I.Pitch = std::atan2(F - B, 2 * Reach) / RiderSim::Rad;
		I.Roll = -std::atan2(R - L, 2 * Reach) / RiderSim::Rad;
		I.Z = I.Z / 3 + (F + B + R + L) / 6;
	}
	return I;
}

inline void AddLine(std::vector<Item>& Items, const Slope::GrindLine& L)
{
	using Slope::Grind;
	if (L.Kind != Grind::Mine)
	{
		const char* Model = L.Kind == Grind::Trunk ? "giant_trunk" : L.Kind == Grind::Bus ? "wreck_bus" : "wreck_plane";
		Item I = Along(Model, L.P.front(), L.P.back(), L.Kind == Grind::Trunk ? TrunkLength : L.Kind == Grind::Bus ? BusLength : PlaneLength);
		I.ScaleY = I.ScaleZ = I.ScaleX;
		Items.push_back(I);
		return;
	}
	const std::vector<Slope::Bent> Supports = Slope::Bents(L);
	for (size_t K = 0; K + 1 < L.P.size(); ++K)
	{
		const Vec &A = L.P[K], &B = L.P[K + 1];
		const bool bHigh = std::max(A.Z - Slope::Height(A.X, A.Y), B.Z - Slope::Height(B.X, B.Y)) > Slope::BentFrom;
		Items.push_back(Along(bHigh ? "mine_deck" : K % 3 == 1 ? "mine_track_b" : "mine_track_a", A, B, Slope::PieceLength));
	}
	const Vec End = L.P.back(), Way = L.Way.back();
	Items.push_back(Along("mine_end", End, End + Way * Slope::PieceLength, Slope::PieceLength));
	for (const Slope::Bent& S : Supports)
	{
		// The legs become longer with the height. A model changes its height only a little, so that its bars keep their form.
		const bool bTall = S.High > 4.4;
		Item I;
		I.Model = bTall ? "mine_bent_high" : "mine_bent";
		I.X = S.Top.X; I.Y = S.Top.Y; I.Z = S.Top.Z;
		I.Yaw = S.Yaw;
		I.ScaleZ = S.High / (bTall ? BentHighTall : BentTall);
		I.ScaleY = Slope::BentHalf(S.High) / Slope::BentHalf(bTall ? BentHighTall : BentTall);
		Items.push_back(I);
	}
	const Vec Start = Slope::GateAt(Slope::Active(), L);
	Item Gate;
	Gate.Model = "mine_portal";
	Gate.X = Start.X; Gate.Y = Start.Y; Gate.Z = Slope::Height(Start.X, Start.Y);
	Gate.Yaw = std::atan2(L.Way.front().Y, L.Way.front().X) / RiderSim::Rad;
	Gate.ScaleY = Slope::PortalHalf / 2.8; // The model is wider.
	Items.push_back(Gate);
}

inline std::vector<Item> Make()
{
	std::vector<Item> Items;
	for (const Slope::GrindLine& L : Slope::Features().Lines) AddLine(Items, L);
	for (const Slope::Landmark& M : Slope::Active().Marks)
	{
		const double Y = Slope::Center(M.X) + M.Y, Course = std::atan2(Slope::Center(M.X + 8) - Slope::Center(M.X - 8), 16.0) / RiderSim::Rad;
		const std::string_view Name = M.Model;
		if (Name == "mine_siding")
		{
			// A short track beside the main one, with two carts that nobody took away.
			const double Yaw = (Course + M.Turn) * RiderSim::Rad;
			const auto At = [&M, Y, Yaw](double S) {
				const double PX = M.X + S * std::cos(Yaw), PY = Y + S * std::sin(Yaw);
				return Vec{PX, PY, Slope::Height(PX, PY) + 0.3};
			};
			for (int K = -2; K < 2; ++K) Items.push_back(Along(K % 2 ? "mine_track_a" : "mine_track_b", At(K * 4.0), At(K * 4.0 + 4), Slope::PieceLength));
			for (const double S : {-CartSpace, CartSpace})
			{
				Item I = Along("mine_cart", At(S - 0.5), At(S + 0.5), 1.0);
				const Vec P = At(S);
				I.X = P.X; I.Y = P.Y; I.Z = P.Z;
				I.ScaleX = 1;
				Items.push_back(I);
			}
			continue;
		}
		const bool bStands = Name.substr(0, 8) == "big_tree" || Name == "mine_hopper";
		Items.push_back(OnSlope(M.Model, M.X, Y, Course + M.Turn, M.Scale, !bStands, Name == "hollow_log" ? 6.0 : 2.5));
	}
	return Items;
}
}
