// Tests the places of the race venue without Unreal. With a course number and "dump", it writes the places and the ground.
#include "../Source/SnowboardSupercross/VenueLayout.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>

namespace Slope = RiderSim::Slope;

static int Failures = 0;
static void Check(bool bGood, const std::string& What)
{
	if (bGood) return;
	if (++Failures <= 25) std::printf("  FAILED: %s\n", What.c_str());
}

static void Dump(int Course)
{
	Slope::Select(Course);
	std::printf("{\"finish\": %.1f, \"items\": [", Slope::Active().Finish);
	bool bFirst = true;
	for (const VenueLayout::Item& I : VenueLayout::Make())
	{
		std::printf("%s\n[\"%s\", %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.4f, %.4f, %.4f]", bFirst ? "" : ",", I.Model, I.X, I.Y, I.Z, I.Pitch, I.Yaw, I.Roll, I.ScaleX, I.ScaleY, I.ScaleZ);
		bFirst = false;
	}
	std::printf("],\n\"ground\": [");
	for (double X = -20; X <= Slope::Active().Length() + 60; X += 5)
	{
		std::printf("%s[%.1f, %.3f", X > -20 ? ",\n" : "", X, Slope::Center(X));
		for (double Off = -140; Off <= 140; Off += 5) std::printf(", %.3f", Slope::Height(X, Slope::Center(X) + Off));
		std::printf("]");
	}
	std::printf("]}\n");
}

int main(int Count, char** Values)
{
	if (Count > 2)
	{
		Dump(std::atoi(Values[1]));
		return 0;
	}
	const std::set<std::string> Allowed = {"start_house", "finish_arch", "jump_frame_wood", "jump_frame_steel", "rail_metal", "box_wood", "log_rail"};
	const std::set<std::string> Soft = {"flag_a", "flag_b", "flag_c", "marker_pole", "marker_disc"};
	// Distance from the origin to the nearest side.
	const std::map<std::string, double> Radius = {{"chalet_a", 2.4}, {"chalet_b", 7.0}, {"grandstand", 0.1}, {"light_tower", 1.0}, {"scoreboard", 0.6}, {"lift_tower", 3.5}, {"lift_station", 7.0},
		{"groomer", 2.7}, {"helicopter", 4.0}};
	for (int Course = 0; Course < static_cast<int>(Slope::All().size()); ++Course)
	{
		Slope::Select(Course);
		const std::vector<VenueLayout::Item> Items = VenueLayout::Make(), Again = VenueLayout::Make();
		Check(Items.size() == Again.size(), "the same number of objects each time");
		std::map<std::string, int> Kinds;
		for (size_t K = 0; K < Items.size() && K < Again.size(); ++K)
		{
			const VenueLayout::Item& I = Items[K];
			const std::string Name = I.Model;
			++Kinds[Name];
			const std::string Where = Name + " at " + std::to_string(I.X) + " " + std::to_string(I.Y);
			Check(Name == Again[K].Model && I.X == Again[K].X && I.Y == Again[K].Y && I.Z == Again[K].Z && I.Yaw == Again[K].Yaw, "the same place each time: " + Where);
			Check(std::isfinite(I.X + I.Y + I.Z + I.Yaw + I.Pitch + I.Roll + I.ScaleX + I.ScaleY + I.ScaleZ), "numbers are finite: " + Where);
			Check(I.ScaleX > (Name == "lift_cable" ? 0.05 : 0.3) && I.ScaleX < 2.5 && I.ScaleY > 0.3 && I.ScaleY < 2.5 && I.ScaleZ > 0.3 && I.ScaleZ < 2.5, "a normal scale: " + Where);
			if (!Allowed.count(Name) && !Soft.count(Name))
			{
				const auto Found = Radius.find(Name);
				Check(std::abs(I.Y - Slope::Center(I.X)) > Slope::HalfWidth + (Found == Radius.end() ? 0.5 : Found->second), "outside the rideable part: " + Where);
			}
			if (Name.rfind("lift_c", 0) != 0 && Name.rfind("jump_", 0) != 0 && Name.rfind("lift_t", 0) != 0 && !(Name == "rail_metal" || Name == "box_wood" || Name == "log_rail"))
			{
				const double Gap = I.Z - Slope::Height(I.X, I.Y);
				Check(Gap > -5 && Gap < 8.5, "near the snow: " + Where + " gap " + std::to_string(Gap));
			}
			// A rider must not see or hit the frame from the ramp.
			if (Name.rfind("jump_", 0) == 0) Check(I.Z + 0.3 < Slope::Height(I.X - 0.9, I.Y) || I.Pitch == 0 || I.Z < Slope::Height(I.X - 4, I.Y), "a frame below the lip: " + Where);
			if (Name == "lift_chair") Check(I.Z - 3.4 > Slope::Height(I.X, I.Y) || I.X < 60 || I.X > Slope::Active().Finish - 170, "a chair above the snow: " + Where);
		}
		// The feet of the finish arch: off the riding lines, and not above the snow.
		for (const VenueLayout::Item& I : Items)
		{
			if (std::string(I.Model) != "finish_arch") continue;
			for (const double Foot : {-33.2, 33.2})
			{
				const double Gap = I.Z - Slope::Height(I.X, I.Y + Foot);
				Check(!Slope::OnRoute(I.X, Foot, 8.0), "a foot of the arch is off the riding lines");
				Check(Gap < 2.4 && Gap > -4, "a foot of the arch is in the snow: gap " + std::to_string(Gap));
			}
			for (double Off = -30; Off <= 30; Off += 5) Check(I.Z + 11 - Slope::Height(I.X, I.Y + Off) > 8, "free height below the arch");
		}
		if (Course > 0) Check(Kinds["grandstand"] == 6 && Kinds["scoreboard"] == 1 && Kinds["chalet_a"] > 1 && Kinds["chalet_b"] > 0, "a complete finish area");
		Check(Kinds["start_house"] == 1 && Kinds["finish_arch"] == 1, "one start house and one finish arch");
		std::printf("%-16s %5zu objects:", Slope::Active().Name, Items.size());
		for (const auto& [Name, Number] : Kinds) std::printf(" %s %d,", Name.c_str(), Number);
		std::printf("\n");
	}
	if (Failures) { std::printf("%d venue checks FAILED\n", Failures); return 1; }
	std::printf("All venue checks passed.\n");
	return 0;
}
