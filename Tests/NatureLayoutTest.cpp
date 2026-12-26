// Tests the places of the natural scenery without Unreal.
#include "../Source/SnowboardSupercross/NatureLayout.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace Slope = RiderSim::Slope;
using RiderSim::Vec;

static int Failures = 0;
static void Check(bool bGood, const std::string& What)
{
	if (bGood) return;
	if (++Failures <= 25) std::printf("  FAILED: %s\n", What.c_str());
}

/** Writes the objects and the course for Tools/preview/top.py. */
static void Dump(int Course)
{
	Slope::Select(Course);
	std::printf("{\"name\":\"%s\",\"finish\":%g,\"items\":[", Slope::Active().Name, Slope::Active().Finish);
	bool bFirst = true;
	for (const NatureLayout::Item& I : NatureLayout::Make())
	{
		std::printf("%s[\"%s\",%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%.3f,%.2f,%d]", bFirst ? "" : ",", I.Model->Model, I.X, I.Y, I.Z, I.Pitch, I.Yaw, I.Roll, I.Scale,
			I.Model->Radius, static_cast<int>(I.Kind));
		bFirst = false;
	}
	std::printf("],\"venue\":[");
	bFirst = true;
	for (const VenueLayout::Item& I : VenueLayout::Make())
	{
		std::printf("%s[\"%s\",%.1f,%.1f]", bFirst ? "" : ",", I.Model, I.X, I.Y);
		bFirst = false;
	}
	std::printf("],\"ground\":[");
	for (double X = 0; X <= Slope::Active().Length(); X += 4)
	{
		std::printf("%s[%.2f", X > 0 ? "," : "", Slope::Center(X));
		for (int Off = -240; Off <= 240; Off += 4) std::printf(",%.1f", Slope::Height(X, Slope::Center(X) + Off));
		std::printf("]");
	}
	std::printf("]}\n");
}

int main(int Count, char** Values)
{
	if (Count > 2 && std::string(Values[1]) == "dump")
	{
		Dump(std::atoi(Values[2]));
		return 0;
	}
	for (int Course = 0; Course < static_cast<int>(Slope::All().size()); ++Course)
	{
		Slope::Select(Course);
		const auto Begin = std::chrono::steady_clock::now();
		const std::vector<NatureLayout::Item> Items = NatureLayout::Make();
		const double Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - Begin).count();
		const std::vector<NatureLayout::Item> Again = NatureLayout::Make();
		Check(Items.size() == Again.size(), "the same number of objects each time");
		const NatureLayout::Ground Snow;
		std::map<std::string, int> Kinds;
		std::vector<double> CliffX;
		for (size_t K = 0; K < Items.size() && K < Again.size(); ++K)
		{
			const NatureLayout::Item& I = Items[K];
			const std::string Where = std::string(I.Model->Model) + " at " + std::to_string(I.X) + " " + std::to_string(I.Y);
			++Kinds[I.Model->Model];
			Check(I.X == Again[K].X && I.Y == Again[K].Y && I.Z == Again[K].Z && I.Yaw == Again[K].Yaw, "the same place each time: " + Where);
			Check(std::isfinite(I.X + I.Y + I.Z + I.Pitch + I.Yaw + I.Roll) && I.Scale > 0.2 && I.Scale < 6.6, "a normal scale: " + Where);
			const NatureLayout::Turner Turn(I);
			for (const NatureLayout::Spot& S : I.Model->Hidden)
			{
				const Vec P = Turn(S) + Vec{I.X, I.Y, I.Z};
				Check(P.Z < Snow.At(P.X, P.Y), "an edge or a foot is in the snow: " + Where);
			}
			double Tall = -1e9;
			for (const NatureLayout::Spot& S : I.Model->Shown)
			{
				const Vec P = Turn(S) + Vec{I.X, I.Y, I.Z};
				const double Up = P.Z - Snow.At(P.X, P.Y);
				Tall = std::max(Tall, Up);
				const double Side = P.Y - Slope::Center(P.X);
				if (Up > 0) Check(std::abs(Side) > Slope::SideLimit(P.X, Side < 0 ? -1 : 1) + 2, "outside the rideable part: " + Where);
			}
			Check(Tall > 0.05, "visible: " + Where);
			if (I.Kind == NatureLayout::Class::Cliff) CliffX.push_back(I.X);
		}
		const std::vector<NatureLayout::Item> Rocks = NatureLayout::CourseRocks();
		Check((Slope::Active().Props == Slope::Scenery::Rocks) == !Rocks.empty(), "course rocks only on the rocky courses");
		for (const NatureLayout::Item& I : Rocks)
		{
			const std::string Where = std::string(I.Model->Model) + " at " + std::to_string(I.X) + " " + std::to_string(I.Y);
			const Slope::Prop P = Slope::GetProp(static_cast<int>(std::floor(I.X / Slope::PropCell)), static_cast<int>(std::floor((I.Y - Slope::Center(I.X)) / Slope::PropCell)));
			const NatureLayout::Turner Turn(I);
			// The crash circle of the rider ends inside the visible rock, in all directions.
			for (int A = 0; A < 360; A += 20)
			{
				double Wide = 0;
				for (const NatureLayout::Spot& S : I.Model->Shown)
				{
					const Vec Q = Turn(S);
					Wide = std::max(Wide, Q.X * std::cos(A * RiderSim::Rad) + Q.Y * std::sin(A * RiderSim::Rad));
				}
				Check(!P.bExists || Wide > 0.9 * P.Size, "a course rock covers its crash circle: " + Where);
			}
			for (const NatureLayout::Spot& S : I.Model->Hidden)
			{
				const Vec Q = Turn(S) + Vec{I.X, I.Y, I.Z};
				Check(Q.Z < Slope::Height(Q.X, Q.Y) + 0.001, "the foot of a course rock is in the snow: " + Where);
			}
		}
		// The strong pictures: 6 to 12, calm parts between them, and large cliffs.
		NatureLayout::Builder Plan;
		Plan.Build();
		Check(Plan.Moments.size() >= 6 && Plan.Moments.size() <= 12, "6 to 12 moments: " + std::to_string(Plan.Moments.size()));
		std::string Text;
		static const char* const Names[] = {"gate", "wall", "skyline", "boulders"};
		for (size_t K = 0; K < Plan.Moments.size(); ++K)
		{
			const auto& M = Plan.Moments[K];
			if (K > 0) Check(M.X - Plan.Moments[K - 1].X > 180, "space between two moments at " + std::to_string(M.X));
			for (const int Side : {-1, 1})
			{
				if (M.Side != 0 && M.Side != Side) continue;
				double Summit = 0;
				for (const NatureLayout::Item& I : Items)
				{
					if (I.Kind != NatureLayout::Class::Cliff || std::abs(I.X - M.X) > 150 || (I.Y - Slope::Center(I.X)) * Side < 0) continue;
					const NatureLayout::Turner Turn(I);
					for (const NatureLayout::Spot& S : I.Model->Shown)
					{
						const Vec P = Turn(S) + Vec{I.X, I.Y, I.Z};
						// Above the course, or above its own ground where the land rises.
						Summit = std::max(Summit, P.Z - std::max(Snow.At(P.X, P.Y), Slope::Height(P.X, Slope::Center(P.X))));
					}
				}
				Check(Summit > 9 && Summit < 45, "a large cliff, but not too high, at " + std::to_string(M.X));
				Text += std::string(" ") + Names[static_cast<int>(M.What)] + "@" + std::to_string(static_cast<int>(M.X)) + (Side < 0 ? "L" : "R") + std::to_string(static_cast<int>(Summit)) + "m";
			}
		}
		// Triangles in view, with the far version from the size that import_scans.py sets, and the distances of CourseNature.cpp.
		static const double Cull[] = {1800, 900, 500, 220, 260, 200, 1200};
		double Most = 0, MostAt = 0;
		for (double X = 0; X < Slope::Active().Finish; X += 40)
		{
			double Sum = 0;
			for (size_t K = 0; K < Items.size() + Rocks.size(); ++K)
			{
				const NatureLayout::Item& I = K < Items.size() ? Items[K] : Rocks[K - Items.size()];
				const double DX = I.X - X, DY = I.Y - Slope::Center(X), Far = std::hypot(DX, DY);
				if (DX < -10 || std::abs(DY) > 1.4 * DX + 40 || Far > Cull[static_cast<int>(I.Kind)]) continue;
				const bool bNear = 1.78 * I.Model->Radius * I.Scale / std::max(1.0, Far) > 0.15;
				Sum += bNear || I.Kind == NatureLayout::Class::Tree ? I.Model->Triangles : (I.Kind == NatureLayout::Class::Cliff ? 1100 : 450);
			}
			if (Sum > Most) { Most = Sum; MostAt = X; }
		}
		Check(Most < 450000, "at most 450000 triangles in view: " + std::to_string(Most));
		Check(Items.size() > 200 && Items.size() < 4000, "a normal number of objects");
		std::printf("%-15s %4zu objects, %.2f s, at most %.0fk triangles in view (at %.0f m):", Slope::Active().Name, Items.size(), Seconds, Most / 1000, MostAt);
		for (const auto& [Name, Number] : Kinds) std::printf(" %s %d,", Name.c_str(), Number);
		std::printf("\n   moments:%s\n", Text.c_str());
	}
	if (Failures) { std::printf("%d nature checks FAILED\n", Failures); return 1; }
	std::printf("All nature checks passed.\n");
	return 0;
}
