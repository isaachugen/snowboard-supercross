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

/** How the game shows one model. Triangles of the detail levels, 0 = the level does not exist. */
struct ModelRule
{
	const char* Name;
	double Cull;           // Metres. The model disappears at this distance.
	bool bShadow;
	double Radius;         // For the detail levels.
	int Near, Middle, Far; // Triangles.
};

// The screen sizes of the detail levels. Scripts/import_features.py has the same numbers.
constexpr double MiddleSize = 0.30, FarSize = 0.09;

inline const std::vector<ModelRule>& Rules()
{
	static const std::vector<ModelRule> List = {
		{"mine_track_a", 420, true, 2.2, 1500, 300, 60}, {"mine_track_b", 420, true, 2.2, 1500, 300, 60}, {"mine_deck", 520, true, 2.3, 1500, 300, 60},
		{"mine_end", 520, true, 2.5, 1500, 400, 0}, {"mine_bent", 600, true, 3.0, 1000, 250, 60}, {"mine_bent_high", 700, true, 5.0, 1500, 400, 80},
		{"mine_portal", 700, true, 4.0, 1500, 300, 0}, {"mine_cart", 350, true, 1.2, 3000, 700, 150}, {"mine_hopper", 900, true, 5.5, 4000, 900, 0},
		{"giant_trunk", 700, true, 16.0, 12000, 3500, 800}, {"wreck_bus", 700, true, 5.0, 12000, 3500, 700}, {"wreck_plane", 700, true, 7.0, 12000, 3500, 700},
		{"wreck_groomer", 600, true, 4.0, 12000, 3500, 700}, {"wreck_cabin", 500, true, 2.2, 8000, 2500, 500}, {"hollow_log", 500, true, 7.0, 9000, 2500, 500},
		{"big_tree_a", 1400, true, 20.0, 9000, 2500, 40}, {"big_tree_b", 1400, true, 18.0, 9000, 2500, 40}, {"big_tree_c", 1400, true, 16.0, 9000, 2500, 40},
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
	const Vec Start = L.P.front();
	Item Gate;
	Gate.Model = "mine_portal";
	Gate.X = Start.X; Gate.Y = Start.Y; Gate.Z = Slope::Height(Start.X, Start.Y);
	Gate.Yaw = std::atan2(L.Way.front().Y, L.Way.front().X) / RiderSim::Rad;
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
