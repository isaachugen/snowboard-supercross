// Writes one view of a course for scene.py: the camera, the snow, the ice and all props.
// It compiles against the real Course.h and RiderSim.h of a source folder:
//   c++ -std=c++20 -O2 -I<folder with Course.h> dump.cpp -o dump
//   ./dump <output folder> <course> <start|jump|bend|drift|finish|mine|grind|wreck|bigtree|tunnel|inside|exit|metres> [models, with commas] [metres side]...
// Each pair at the end is a place for one more model: its position on the snow goes into scene.json.
// A simple autopilot rides the course with the real movement code, so the speed, the view angle and the
// track in the snow are the same as in the game. The layout of the props follows CourseProps.cpp, the snow
// follows SnowField.cpp and the camera follows SnowRiderPawn.cpp. Change this file when those files change.
// Output: Unreal axes (X forward, Y right, Z up) in metres.

#include "RiderSim.h"
#include "SnowRibbon.h"
#include "SnowFx.h"
#include "SnowTrack.h"
#include "CourseMesh.h"
#if __has_include("RiderPose.h")
#include "RiderPose.h"
#define HAS_POSE 1
#else
#define HAS_POSE 0
#endif
#if __has_include("VenueLayout.h")
#include "VenueLayout.h"
#define HAS_VENUE 1
#else
#define HAS_VENUE 0
#endif
#if __has_include("NatureLayout.h")
#include "NatureLayout.h"
#define HAS_NATURE 1
#else
#define HAS_NATURE 0
#endif

#include "FeatureLayout.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>

using RiderSim::Vec;
namespace Slope = RiderSim::Slope;

namespace Snow = CourseMesh;

/** Gradient noise like FMath::PerlinNoise2D. The random table is different, so the patches have other places. */
static double Perlin(double X, double Y)
{
	const double IX = std::floor(X), IY = std::floor(Y), U = X - IX, V = Y - IY;
	const auto Corner = [&](int DX, int DY) {
		uint32_t H = static_cast<uint32_t>(static_cast<int>(IX) + DX) * 73856093u ^ static_cast<uint32_t>(static_cast<int>(IY) + DY) * 19349663u;
		H = (H ^ (H >> 13)) * 1274126177u;
		static const double G[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
		const double* D = G[(H >> 16) & 7u];
		return D[0] * (U - DX) + D[1] * (V - DY);
	};
	const auto Fade = [](double T) { return T * T * T * (T * (T * 6 - 15) + 10); };
	const double A = Corner(0, 0) + (Corner(1, 0) - Corner(0, 0)) * Fade(U), B = Corner(0, 1) + (Corner(1, 1) - Corner(0, 1)) * Fade(U);
	return A + (B - A) * Fade(V);
}

/** The same numbers as FRandomStream. */
struct Stream
{
	uint32_t Seed;
	explicit Stream(int S) : Seed(static_cast<uint32_t>(S)) {}
	double Range(double A, double B)
	{
		Seed = Seed * 196314165u + 907633515u;
		return A + (B - A) * ((Seed >> 9) / 8388608.0);
	}
};

// ------------------------------------------------------------------ Output

static std::string Folder;
static std::FILE* Json = nullptr;
static bool bFirstItem = true;
static std::set<std::string> Models;

static std::FILE* Open(const std::string& Name)
{
	std::FILE* F = std::fopen((Folder + "/" + Name).c_str(), "wb");
	if (!F) { std::perror(Name.c_str()); std::exit(1); }
	return F;
}

static void Next() { std::fprintf(Json, bFirstItem ? "\n" : ",\n"); bFirstItem = false; }

/** kind: snow or ice. near: Unreal draws shadows on this part. */
static void WriteMesh(const std::string& Name, const char* Kind, const Snow::Mesh& M, bool bCast, const std::vector<Slope::Point>& Uvs = {})
{
	if (M.Triangles.empty()) return;
	std::FILE* F = Open(Name + ".bin");
	std::vector<float> V;
	V.reserve(M.Points.size() * 10);
	for (size_t K = 0; K < M.Points.size(); ++K)
	{
		const Vec &P = M.Points[K], &N = M.Normals[K];
		const Snow::Color C = K < M.Colors.size() ? M.Colors[K] : Snow::Color{};
		for (double D : {P.X, P.Y, P.Z, N.X, N.Y, N.Z}) V.push_back(static_cast<float>(D));
		for (float D : {C.R, C.G, C.B, C.A}) V.push_back(D);
	}
	std::fwrite(V.data(), 4, V.size(), F);
	std::fwrite(M.Triangles.data(), 4, M.Triangles.size(), F);
	for (const Slope::Point& P : Uvs)
	{
		const float Uv[2] = {static_cast<float>(P.X), static_cast<float>(P.Y)};
		std::fwrite(Uv, 4, 2, F);
	}
	std::fclose(F);
	Next();
	std::fprintf(Json, "{\"type\":\"mesh\",\"name\":\"%s\",\"kind\":\"%s\",\"points\":%zu,\"triangles\":%zu,\"uvs\":%s,\"cast\":%s}",
		Name.c_str(), Kind, M.Points.size(), M.Triangles.size() / 3, Uvs.empty() ? "false" : "true", bCast ? "true" : "false");
}

struct Turn { double Pitch = 0, Yaw = 0, Roll = 0; };
struct Placed { double M[12]; }; // X axis, Y axis, Z axis, position.

static Placed At(const Vec& P, const Vec& S, const Turn& T = {})
{
	const double SP = std::sin(T.Pitch * RiderSim::Rad), CP = std::cos(T.Pitch * RiderSim::Rad), SY = std::sin(T.Yaw * RiderSim::Rad),
		CY = std::cos(T.Yaw * RiderSim::Rad), SR = std::sin(T.Roll * RiderSim::Rad), CR = std::cos(T.Roll * RiderSim::Rad);
	return {{CP * CY * S.X, CP * SY * S.X, SP * S.X,
		(SR * SP * CY - CR * SY) * S.Y, (SR * SP * SY + CR * CY) * S.Y, -SR * CP * S.Y,
		-(CR * SP * CY + SR * SY) * S.Z, (CY * SR - CR * SP * SY) * S.Z, CR * CP * S.Z, P.X, P.Y, P.Z}};
}

/** One instanced set: an engine shape with a colour, or a model. */
struct Set
{
	std::string Shape;
	Vec Color;
	const char* Material = "block"; // block, ice or model.
	bool bCast = true;
	std::vector<Placed> Items;
	void Add(const Vec& P, const Vec& S, const Turn& T = {}) { Items.push_back(At(P, S, T)); }
	~Set()
	{
		if (Items.empty()) return;
		static int Count = 0;
		const std::string Name = "set" + std::to_string(Count++);
		std::FILE* F = Open(Name + ".bin");
		std::fwrite(Items.data(), sizeof(Placed), Items.size(), F);
		std::fclose(F);
		Next();
		std::fprintf(Json, "{\"type\":\"set\",\"name\":\"%s\",\"shape\":\"%s\",\"material\":\"%s\",\"color\":[%g,%g,%g],\"count\":%zu,\"cast\":%s}",
			Name.c_str(), Shape.c_str(), Material, Color.X, Color.Y, Color.Z, Items.size(), bCast ? "true" : "false");
	}
};

static Set Shape(const char* Name, const Vec& Color, const char* Material = "block") { return {Name, Color, Material, true, {}}; }
static bool HasModel(const char* Name) { return Models.count(Name) > 0; }
static Set Model(const char* Name) { return {Name, {1, 1, 1}, "model", true, {}}; }

// ------------------------------------------------------------------ Props, as in CourseProps.cpp

static Vec Ground(double X, double Y, double Up = 0) { return {X, Y, Slope::Height(X, Y) + Up}; }

static void WritePoles()
{
	const Slope::Course& C = Slope::Active();
	const bool bEdge = HasModel("marker_edge"), bLip = HasModel("marker_ramp");
	Set Edge = bEdge ? Model("marker_edge") : Shape("Cube", {0.02, 0.1, 0.5});
	Set Lip = bLip ? Model("marker_ramp") : Shape("Cube", {0.8, 0.1, 0.02});
	const auto Pole = [](Set& S, bool bModel, double X, double Y, double Inward) {
		if (bModel) S.Add(Ground(X, Y), {1, 1, 1}, {0, Inward > 0 ? 0.0 : 180.0, 0});
		else S.Add(Ground(X, Y, 1.5), {0.2, 0.2, 3});
	};
	const double Side = std::max(C.Edge, 33.0);
	for (double X = 0; X < C.Finish; X += 60)
	{
		if (!Slope::NearTunnel(X, -Side, 1)) Pole(Edge, bEdge, X, Slope::Center(X) - Side, 1);
		if (!Slope::NearTunnel(X, Side, 1)) Pole(Edge, bEdge, X, Slope::Center(X) + Side, -1);
	}
	for (const Slope::Ramp& R : C.Ramps)
	{
		Pole(Lip, bLip, R.Lip() - 1, Slope::RampY(R) - R.HalfWidth, -1);
		Pole(Lip, bLip, R.Lip() - 1, Slope::RampY(R) + R.HalfWidth, 1);
	}
	if (HasModel("venue_finish_arch")) return; // The venue has its own start house and finish arch.
	if (HasModel("start_gate"))
	{
		Set Gate = Model("start_gate");
		Gate.Add(Ground(14, Slope::Center(14)), {1.35, 1.35, 1.35});
	}
	const double GateY = Slope::Center(C.Finish);
	if (HasModel("finish_arch"))
	{
		Set Arch = Model("finish_arch");
		Arch.Add(Ground(C.Finish, GateY), {1, 1, 1});
		return;
	}
	Set Goal = Shape("Cube", {0.02, 0.5, 0.05});
	for (double Y : {GateY - 32, GateY + 32}) Goal.Add(Ground(C.Finish, Y, 8), {0.2, 0.2, 16});
	Goal.Add(Ground(C.Finish, GateY, 14), {0.6, 64, 3});
}

static void WriteRails()
{
	if (HasModel("venue_rail_metal")) return; // The venue has rails with the same hit line.
	const bool bBar = HasModel("rail_bar"), bPost = HasModel("rail_post");
	Set Bars = bBar ? Model("rail_bar") : Shape("Cube", {0.9, 0.45, 0.02});
	Set Posts = bPost ? Model("rail_post") : Shape("Cube", {0.08, 0.08, 0.10});
	for (const Slope::Rail& Rail : Slope::Active().Rails)
	{
		const Slope::RailLine L = Slope::GetRail(Rail);
		const Vec A = L.A - Vec{0, 0, 0.1}, B = L.B - Vec{0, 0, 0.1}, D = B - A;
		const Turn T{std::atan2(D.Z, std::hypot(D.X, D.Y)) / RiderSim::Rad, std::atan2(D.Y, D.X) / RiderSim::Rad, 0};
		Bars.Add((A + B) * 0.5, bBar ? Vec{D.Size(), 1, 1} : Vec{D.Size(), 0.22, 0.16}, T);
		for (double Along = 0; Along <= 1; Along += 0.125)
		{
			const Vec Top = A + D * Along;
			const double Bottom = Slope::Height(Top.X, Top.Y) - 0.5;
			if (bPost) Posts.Add(Top, {1, 1, Top.Z - Bottom}, {0, T.Yaw, 0});
			else Posts.Add({Top.X, Top.Y, (Top.Z + Bottom) * 0.5}, {0.12, 0.12, Top.Z - Bottom});
		}
	}
}

template <typename Function>
static void EachProp(Function Use)
{
	const int LastX = static_cast<int>(std::ceil(Slope::Active().Length() / Slope::PropCell));
	const int LastY = static_cast<int>(std::ceil((Slope::HalfWidth + 60) / Slope::PropCell));
	for (int X = 0; X <= LastX; ++X)
	{
		for (int Y = -LastY; Y <= LastY; ++Y)
		{
			const Slope::Prop P = Slope::GetProp(X, Y);
			if (P.bExists && std::abs(P.Y - Slope::Center(P.X)) <= Slope::HalfWidth + 6) Use(P);
		}
	}
}

/** ACourseNature puts scanned rocks in the places of the simple rocks. */
static bool HasCourseRocks()
{
#if HAS_NATURE
	return HasModel("scan_rock_dome") && HasModel("scan_rock_block") && HasModel("scan_rock_mossy_b");
#else
	return false;
#endif
}

static void WriteScenery()
{
	const Slope::Scenery Kind = Slope::Active().Props;
	if (Kind == Slope::Scenery::None || (Kind == Slope::Scenery::Rocks && HasCourseRocks())) return;
	const bool bTrees = Kind == Slope::Scenery::Trees, bIce = Kind == Slope::Scenery::IceSpires;
	std::vector<Set> Sets;
	Sets.reserve(6); // Set writes itself when it ends, so it must not move.
	// The scanned firs look best near the course. The scales make them about 10 m high at size 1.
	const bool bFirs = bTrees && HasModel("scan_fir_tall") && HasModel("scan_fir_mid");
	if (bFirs)
	{
		Sets.push_back(Model("scan_fir_tall"));
		Sets.push_back(Model("scan_fir_mid"));
	}
	const std::string Stem = bTrees ? "tree_" : bIce ? "ice_" : "rock_";
	for (const char* End : {"a", "b", "c", "d", "e", "f"})
	{
		if (!bFirs && HasModel((Stem + End).c_str())) Sets.push_back(Model((Stem + End).c_str()));
	}
	if (!Sets.empty())
	{
		EachProp([&](const Slope::Prop& P) {
			const size_t Pick = static_cast<size_t>(std::floor(P.Turn * 10)) % Sets.size();
			const double S = P.Size * (!bFirs ? 1.0 : Pick == 0 ? 0.80 : 1.10);
			Sets[Pick].Add(Ground(P.X, P.Y), {S, S, S}, {0, P.Turn, 0});
		});
		return;
	}
	Set Trunks = Shape("Cylinder", {0.10, 0.05, 0.03});
	Set Snowy = Shape(bTrees || bIce ? "Cone" : "Sphere", {0.80, 0.84, 0.90});
	Set Main = bTrees ? Shape("Cone", {0.02, 0.09, 0.05}) : bIce ? Shape("Cone", {0.16, 0.45, 0.70}, "ice") : Shape("Sphere", {0.13, 0.12, 0.12});
	EachProp([&](const Slope::Prop& P) {
		const Turn T{0, P.Turn, 0};
		const double S = P.Size;
		const auto Up = [&P, S](double Z) { return Ground(P.X, P.Y, Z * S); };
		if (bTrees)
		{
			Trunks.Add(Up(1), Vec{0.4, 0.4, 3} * S);
			Main.Add(Up(4.5), Vec{4.2, 4.2, 6} * S, T);
			Main.Add(Up(7.5), Vec{3, 3, 5} * S, T);
			Snowy.Add(Up(9.4), Vec{1.5, 1.5, 2} * S, T);
		}
		else if (bIce)
		{
			Main.Add(Up(4), Vec{2.2, 1.8, 10} * S, {std::sin(P.Turn) * 8, P.Turn, 0});
			Snowy.Add(Up(0.3), Vec{4, 4, 1.6} * S, T);
		}
		else
		{
			Main.Add(Up(0.8), Vec{3.4, 2.6, 3.2} * S, T);
			Snowy.Add(Up(1.5), Vec{2.8, 2.1, 2.2} * S, T);
		}
	});
}

static void WriteForest()
{
	if (HasModel("scan_fir_tall_far") && HasModel("scan_fir_mid_far"))
	{
		Set Tall = Model("scan_fir_tall_far"), Mid = Model("scan_fir_mid_far");
		Tall.bCast = Mid.bCast = false;
		int Index = 0;
		for (const Snow::FarTree& T : Snow::FarTrees())
		{
			(Index % 2 ? Mid : Tall).Add(T.Foot - Vec{0, 0, 0.2}, Vec{1, 1, 1} * (T.Size * (Index % 2 ? 1.10 : 0.80)), {0, std::fmod(Index * 137.5, 360.0), 0});
			++Index;
		}
		return;
	}
	const char* const Names[] = {"tree_a_lod2", "tree_b_lod2", "tree_c_lod2"};
	if (HasModel(Names[0]) && HasModel(Names[1]) && HasModel(Names[2]))
	{
		std::vector<Set> Sets;
		Sets.reserve(3);
		for (const char* Name : Names)
		{
			Sets.push_back(Model(Name));
			Sets.back().bCast = false;
		}
		size_t Index = 0;
		for (const Snow::FarTree& T : Snow::FarTrees())
		{
			Sets[Index % 3].Add(T.Foot - Vec{0, 0, 0.2}, Vec{1, 1, 1} * T.Size, {0, std::fmod(Index * 137.5, 360.0), 0});
			++Index;
		}
		return;
	}
	Set Trees = Shape("Cone", {0.03, 0.09, 0.06});
	Trees.bCast = false;
	for (const Snow::FarTree& T : Snow::FarTrees()) Trees.Add(T.Foot + Vec{0, 0, 5 * T.Size}, Vec{4.8, 4.8, 10} * T.Size);
}

/** The race venue, as in CourseVenue.cpp. Cull distances are the same as there. */
static void WriteVenue(const Vec& Eye)
{
#if HAS_VENUE
	struct Rule { const char* Name; double Cull; bool bShadow; };
	static const Rule Rules[] = {
		{"start_house", 900, true}, {"finish_arch", 0, true}, {"inflatable_arch", 600, true}, {"banner_fence", 380, true},
		{"flag_a", 350, true}, {"flag_b", 350, true}, {"flag_c", 350, true}, {"marker_pole", 280, false}, {"marker_disc", 220, false},
		{"net_10m", 320, true}, {"crash_pad", 320, true}, {"jump_frame_wood", 260, false}, {"jump_frame_steel", 260, false},
		{"rail_metal", 420, true}, {"box_wood", 420, true}, {"log_rail", 420, true},
		{"lift_tower", 1400, true}, {"lift_station", 1000, true}, {"lift_chair", 500, true}, {"lift_cable", 700, false},
		{"groomer", 700, true}, {"chalet_a", 1600, true}, {"chalet_b", 1600, true}, {"grandstand", 900, true},
		{"person_a", 240, true}, {"person_b", 240, true}, {"person_c", 240, true}, {"person_d", 240, true},
		{"person_e", 240, true}, {"person_f", 240, true}, {"person_g", 240, true}, {"person_h", 240, true},
		{"light_tower", 1200, true}, {"scoreboard", 1400, true}, {"trail_sign", 350, true}, {"helicopter", 800, true}};
	const std::vector<VenueLayout::Item> Items = VenueLayout::Make();
	for (const Rule& One : Rules)
	{
		const std::string Name = std::string("venue_") + One.Name;
		if (!HasModel(Name.c_str())) continue;
		Set S = Model(Name.c_str());
		S.bCast = One.bShadow;
		for (const VenueLayout::Item& I : Items)
		{
			if (std::strcmp(I.Model, One.Name) != 0 || (One.Cull > 0 && (Vec{I.X, I.Y, I.Z} - Eye).Size() > One.Cull)) continue;
			S.Add({I.X, I.Y, I.Z}, {I.ScaleX, I.ScaleY, I.ScaleZ}, {I.Pitch, I.Yaw, I.Roll});
		}
	}
#else
	(void)Eye;
#endif
}

/** Mine railways, trunks, wrecks and old trees, as in CourseFeaturesActor.cpp. */
static void WriteFeatures(const Vec& Eye)
{
	const std::vector<FeatureLayout::Item> Items = FeatureLayout::Make();
	for (const FeatureLayout::ModelRule& Rule : FeatureLayout::Rules())
	{
		const std::string Name = std::string("feature_") + Rule.Name;
		const bool bModel = HasModel(Name.c_str());
		Set S = bModel ? Model(Name.c_str()) : Shape("Cube", {0.10, 0.06, 0.04});
		for (const FeatureLayout::Item& I : Items)
		{
			if (std::strcmp(I.Model, Rule.Name) != 0 || (Vec{I.X, I.Y, I.Z} - Eye).Size() > Rule.Cull) continue;
			const Turn T{I.Pitch, I.Yaw, I.Roll};
			if (bModel) { S.Add({I.X, I.Y, I.Z}, {I.ScaleX, I.ScaleY, I.ScaleZ}, T); continue; }
			const Placed A = At({I.X, I.Y, I.Z}, {I.ScaleX, I.ScaleY, I.ScaleZ}, T);
			const Vec M = (Rule.Low + Rule.High) * 0.5, D = Rule.High - Rule.Low;
			const Vec P{A.M[9] + A.M[0] * M.X + A.M[3] * M.Y + A.M[6] * M.Z, A.M[10] + A.M[1] * M.X + A.M[4] * M.Y + A.M[7] * M.Z, A.M[11] + A.M[2] * M.X + A.M[5] * M.Y + A.M[8] * M.Z};
			S.Add(P, {I.ScaleX * D.X, I.ScaleY * D.Y, I.ScaleZ * D.Z}, T);
		}
	}
}

/** Puts the rider at one of the features. Returns false if the name is another view. */
static bool AtFeature(const std::string& Want, RiderSim::Rider& R)
{
	const Slope::GrindLine *Mine = nullptr, *Wreck = nullptr;
	for (const Slope::GrindLine& L : Slope::Features().Lines)
	{
		if (L.Kind == Slope::Grind::Mine) { if (!Mine) Mine = &L; }
		else if (!Wreck || Wreck->Kind == Slope::Grind::Trunk) Wreck = &L;
	}
	// The place to look at, seen from above, and how far before it the rider is.
	Vec Spot;
	double Before = 0, Side = 0;
	if (Want == "mine" && Mine) { Spot = Mine->At(Mine->X0() + 45); Before = 75; Side = Spot.Y > Slope::Center(Spot.X) ? -10 : 10; }
	else if (Want == "grind" && Mine) { Spot = Mine->P[0]; Before = 10; }
	else if (Want == "wreck" && Wreck) { Spot = Wreck->At((Wreck->X0() + Wreck->X1()) / 2); Before = 38; Side = Spot.Y > Slope::Center(Spot.X) ? -7 : 7; }
	else if (Want == "bigtree")
	{
		for (const Slope::Landmark& M : Slope::Active().Marks)
			if (std::strncmp(M.Model, "big_tree", 8) == 0 && (Spot.X == 0 || (Slope::Selected() == 1 && Spot.X < 2600))) Spot = {M.X, Slope::Center(M.X) + M.Y, 0};
		if (Spot.X == 0) return false;
		Before = 60;
		Side = Slope::Selected() == 1 ? Slope::Center(Spot.X) - 2 - Spot.Y : Spot.Y > Slope::Center(Spot.X) ? -12 : 12;
	}
	else return false;
	const double Turn = Want == "grind" ? std::atan2(Mine->Way[0].Y, Mine->Way[0].X) : std::atan2(Slope::Center(Spot.X) - Slope::Center(Spot.X - Before), Before);
	const double X = Spot.X - Before, Y = Spot.Y - Before * std::tan(Turn) + Side;
	R.Pos = {X, Y, Slope::Height(X, Y)};
	R.Heading = Turn / RiderSim::Rad;
	R.Vel = R.Forward() * 24;
	return true;
}

/** Cliffs, rocks and dead wood from scans, as in CourseNature.cpp. */
static void WriteNature(const Vec& Eye)
{
#if HAS_NATURE
	struct Rule { double Cull; bool bShadow; };
	static const Rule Rules[] = {{1800, true}, {900, true}, {500, true}, {220, false}, {260, true}, {200, true}, {1200, true}}; // In the order of NatureLayout::Class.
	std::map<std::pair<std::string, int>, Set> Sets;
	std::vector<NatureLayout::Item> Items = NatureLayout::Make();
	if (HasCourseRocks())
	{
		const std::vector<NatureLayout::Item> Rocks = NatureLayout::CourseRocks();
		Items.insert(Items.end(), Rocks.begin(), Rocks.end());
	}
	for (const NatureLayout::Item& I : Items)
	{
		const int Kind = static_cast<int>(I.Kind);
		const std::string Name = std::string("scan_") + I.Model->Model;
		if (!HasModel(Name.c_str()) || (Vec{I.X, I.Y, I.Z} - Eye).Size() > Rules[Kind].Cull) continue;
		const auto Found = Sets.try_emplace({Name, Kind}, Set{Name, {1, 1, 1}, "model", Rules[Kind].bShadow, {}}).first;
		Found->second.Add({I.X, I.Y, I.Z}, {I.Scale, I.Scale, I.Scale}, {I.Pitch, I.Yaw, I.Roll});
	}
#else
	(void)Eye;
#endif
}

// ------------------------------------------------------------------ Snow and ice, as in SnowField.cpp

using Tiles = std::map<std::pair<int, int>, SnowTrack::Tile>;

/** The strips of the groove, and the fine snow below them. As ASnowField::Ride(). */
struct Groove
{
	Tiles Fine;
	SnowRibbon::Path Path;
	std::vector<std::vector<SnowRibbon::Row>> Strips;
	SnowRibbon::Grooves All;
	int LastTunnel = -1;

	void Show()
	{
		Strips.back() = Path.Rows();
		if (All.Strips.size() < Strips.size()) All.Begin();
		All.Show(Strips.back(), Path.FirstNew());
		All.Press(Path.FirstNew());
		const auto& Rows = Strips.back();
		const auto Cell = [](double V, double Start) { return static_cast<int>(std::floor((V - Start) / SnowTrack::TileSize)); };
		for (size_t K = Path.FirstNew() + 1; K < Rows.size(); ++K)
		{
			const SnowRibbon::Row &A = Rows[K - 1], &B = Rows[K];
			if (!SnowRibbon::HasCut(A, B)) continue;
			const double Half = std::max(SnowRibbon::CutHalf(A), SnowRibbon::CutHalf(B)), Depth = std::max(SnowRibbon::CutDepth(A), SnowRibbon::CutDepth(B)), Reach = Half + 0.2;
			for (int X = Cell(std::min(A.X, B.X) - Reach, Snow::StartX); X <= Cell(std::max(A.X, B.X) + Reach, Snow::StartX); ++X)
			{
				for (int Y = Cell(std::min(A.Y, B.Y) - Reach, Snow::StartY); Y <= Cell(std::max(A.Y, B.Y) + Reach, Snow::StartY); ++Y)
				{
					SnowTrack::Tile& T = Fine[{X, Y}];
					T.X0 = Snow::StartX + X * SnowTrack::TileSize;
					T.Y0 = Snow::StartY + Y * SnowTrack::TileSize;
					T.Lower(A.X, A.Y, B.X, B.Y, Half, Depth);
				}
			}
		}
	}

	void Ride(const RiderSim::Rider& R, double Steer, bool bBegin)
	{
		const double Slip = SnowRibbon::SlipAngle(R.Heading, R.Vel), Angle = (R.Heading - Slip) * RiderSim::Rad;
		auto C = SnowRibbon::BoardContact(Steer, SnowRibbon::ShownSlip(Slip) * RiderSim::Rad, R.Impact);
		C.Tunnel = SnowRibbon::TunnelBelow(R);
		C.bCave = C.Tunnel >= 0 && R.Pos.X >= Slope::ActiveTunnel(C.Tunnel).Mouth;
		if (bBegin || Strips.empty() || LastTunnel != C.Tunnel || Strips.back().back().bCave != C.bCave)
		{
			Strips.emplace_back();
			LastTunnel = C.Tunnel;
			Path.Begin(R.Pos.X, R.Pos.Y, std::cos(Angle), std::sin(Angle), C);
			Show();
			return;
		}
		bool bFull = Path.Go(R.Pos.X, R.Pos.Y, std::cos(Angle), std::sin(Angle), C);
		Show();
		while (bFull)
		{
			Path.Next();
			Strips.emplace_back();
			bFull = Path.Go(R.Pos.X, R.Pos.Y, std::cos(Angle), std::sin(Angle), C);
			Show();
		}
	}
};

static void WriteGroove(const Groove& G, double EyeX)
{
	Snow::Mesh Two[2]; // On the snow, and in a tunnel.
	const std::vector<int> Order = SnowRibbon::Triangles();
	for (const SnowRibbon::Grooves::Strip& P : G.All.Strips)
	{
		if (P.Rows.back().X < EyeX - 40) continue;
		Snow::Mesh& M = Two[P.Rows.back().bCave];
		const int Base = static_cast<int>(M.Points.size());
		M.Points.insert(M.Points.end(), P.At.begin(), P.At.end());
		M.Normals.insert(M.Normals.end(), P.Normal.begin(), P.Normal.end());
		M.Colors.insert(M.Colors.end(), P.Tint.begin(), P.Tint.end());
		for (const int K : Order) M.Triangles.push_back(Base + K);
	}
	WriteMesh("groove", "snow", Two[0], true);
	WriteMesh("cavegroove", "cave", Two[1], false);
}

static void WriteSnow(const Tiles& Fine, double EyeX)
{
	for (int Band = std::max(0, static_cast<int>((EyeX - 60 - Snow::StartX) / Snow::BandCells)); Band < Snow::BandCount(); ++Band)
	{
		Snow::Mesh M;
		const int First = Snow::FirstColumn(Band);
		for (int I = 0; I <= Snow::BandCells; ++I)
		{
			for (int J = 0; J <= Snow::Across; ++J)
			{
				const int CellX = Band * Snow::BandCells + I, CellY = First + J;
				const double X = Snow::StartX + CellX, Y = Snow::StartY + CellY;
				M.Points.push_back({X, Y, Slope::Height(X, Y)});
				M.Normals.push_back(Snow::ShadeNormal(X, Y));
				M.Colors.push_back(Snow::ShownColor(X, Y, M.Normals.back()));
				if (I == Snow::BandCells || J == Snow::Across || Slope::IsDrop(X + 0.5, Y + 0.5)
					|| Fine.count({CellX / Snow::TileCells, CellY / Snow::TileCells})) continue;
				const int A = I * (Snow::Across + 1) + J, Down = A + Snow::Across + 1;
				M.Triangles.insert(M.Triangles.end(), {A, A + 1, Down, A + 1, Down + 1, Down});
			}
		}
		WriteMesh("band" + std::to_string(Band), "snow", M, true);
	}
	Snow::Mesh M;
	for (const auto& [Key, T] : Fine)
	{
		using namespace SnowTrack;
		const int Base = static_cast<int>(M.Points.size());
		const Snow::TileGround Ground = Snow::MakeTileGround(T.X0, T.Y0);
		for (int I = 0; I < SnowTrack::Points; ++I)
		{
			for (int J = 0; J < SnowTrack::Points; ++J)
			{
				const double X = T.X0 + I * CellSize, Y = T.Y0 + J * CellSize;
				const size_t K = static_cast<size_t>(I * SnowTrack::Points + J);
				M.Points.push_back({X, Y, Ground.Heights[K] - T.Cut[K]});
				M.Normals.push_back(Vec{Ground.SlopesX[K], Ground.SlopesY[K], 1}.Unit());
				M.Colors.push_back(Ground.Colors[K]);
				if (I == Cells || J == Cells || Slope::IsDrop(X + CellSize * 0.5, Y + CellSize * 0.5)) continue;
				const int A = Base + I * SnowTrack::Points + J, Down = A + SnowTrack::Points;
				M.Triangles.insert(M.Triangles.end(), {A, A + 1, Down, A + 1, Down + 1, Down});
			}
		}
	}
	WriteMesh("track", "snow", M, true);
	const Snow::FarMesh Mountains = Snow::MakeFar();
	for (size_t Group = 0; Group < Mountains.Groups.size(); ++Group)
	{
		std::vector<Slope::Point> Uvs;
		const Snow::Mesh Part = Snow::FarGroup(Mountains, Group, Group > 0, Uvs);
		WriteMesh("far" + std::to_string(Group), Group > 0 ? "mountain" : "snow", Part, false, Uvs);
	}
	WriteMesh("cloudsea", "cloud", Snow::MakeCloudSea(), false);
}

static void WriteIce()
{
	constexpr int Rows = 10;
	constexpr double Undercut = 3.0;
	Set Icicles = Shape("Cone", {0.16, 0.45, 0.70}, "ice");
	int Index = 0;
	Snow::Mesh Wall, Floor;
	for (const Slope::Ramp& R : Slope::Active().Ramps)
	{
		const double LipX = R.Lip(), RampY = Slope::RampY(R);
		const int Half = static_cast<int>(std::lround(R.HalfWidth + Slope::RampFade)), Columns = Half * 2;
		const int Base = static_cast<int>(Wall.Points.size()), FloorBase = static_cast<int>(Floor.Points.size());
		for (int Row = 0; Row <= Rows; ++Row)
		{
			for (int Column = 0; Column <= Columns; ++Column)
			{
				const double Y = RampY - Half + Column, Down = static_cast<double>(Row) / Rows;
				const double Top = Slope::BaseHeight(LipX, Y) + R.Height * Slope::RampAcross(R, Y), Bottom = Slope::BaseHeight(LipX - Undercut, Y);
				const bool bEdge = Row == 0 || Row == Rows || Column == 0 || Column == Columns;
				const double Bulge = bEdge ? 0.0 : 1.2 * Perlin(Y * 0.37 + 90, Row * 0.6 + Index * 9.0 + 50);
				Wall.Points.push_back({LipX - Undercut * Down + Bulge, Y, Top + (Bottom - Top) * Down});
				if (Row == Rows || Column == Columns) continue;
				const int A = Base + Row * (Columns + 1) + Column, Below = A + Columns + 1;
				Wall.Triangles.insert(Wall.Triangles.end(), {Below, A, Below + 1, Below + 1, A, A + 1});
			}
		}
		for (int Side = 0; Side < 2; ++Side)
		{
			for (int Column = 0; Column <= Columns; ++Column)
			{
				const double X = Side == 0 ? LipX - Undercut - 0.5 : LipX + Slope::DropLength, Y = RampY - Half + Column;
				Floor.Points.push_back({X, Y, Slope::BaseHeight(X, Y)});
				Floor.Normals.push_back(Vec{Slope::Active().Grade, 0, 1}.Unit());
				Floor.Colors.push_back(Snow::ShownColor(X, Y, Floor.Normals.back()));
				const int K = FloorBase + Column, After = K + Columns + 1;
				if (Side == 0 && Column < Columns) Floor.Triangles.insert(Floor.Triangles.end(), {K, K + 1, After, K + 1, After + 1, After});
			}
		}
		Stream Random(++Index);
		for (double Y = RampY - R.HalfWidth - 3; Y < RampY + R.HalfWidth + 3; Y += Random.Range(0.5, 1.4f))
		{
			const double Length = Random.Range(0.6f, 3), Width = 0.10 + Length * 0.07;
			const double Top = Slope::BaseHeight(LipX, Y) + R.Height * Slope::RampAcross(R, Y);
			Icicles.Add({LipX - 0.15, Y, Top - Length * 0.5 - 0.05}, {Width, Width, Length}, {180, 0, 0});
		}
	}
	const auto Cross = [](const Vec& U, const Vec& V) { return Vec{U.Y * V.Z - U.Z * V.Y, U.Z * V.X - U.X * V.Z, U.X * V.Y - U.Y * V.X}; };
	Wall.Normals.assign(Wall.Points.size(), Vec{});
	for (size_t K = 0; K < Wall.Triangles.size(); K += 3)
	{
		const auto P = [&](size_t N) { return Wall.Points[static_cast<size_t>(Wall.Triangles[K + N])]; };
		const Vec Face = Cross(P(2) - P(0), P(1) - P(0));
		for (size_t N = 0; N < 3; ++N) { Vec& Out = Wall.Normals[static_cast<size_t>(Wall.Triangles[K + N])]; Out = Out + Face; }
	}
	for (Vec& N : Wall.Normals) N = N.Unit();
	WriteMesh("icewall", "ice", Wall, true);
	WriteMesh("icefloor", "snow", Floor, true);
}

/** The ice tunnels, as in CourseTunnels.cpp. */
static void WriteTunnels()
{
	for (int K = 0; K < static_cast<int>(Slope::Active().Tunnels.size()); ++K)
	{
		const TunnelMesh::Parts P = TunnelMesh::Make(K);
		const std::string Name = "tunnel" + std::to_string(K);
		WriteMesh(Name + "cave", "cave", P.Cave, false);
		WriteMesh(Name + "beams", "beam", P.Beams, false);
		WriteMesh(Name + "ice", "ice", P.Ice, true);
		WriteMesh(Name + "snow", "snow", P.Snow, true);
	}
}

// ------------------------------------------------------------------ Ride and camera, as in SnowRiderPawn.cpp

struct View
{
	RiderSim::Rider Rider;
	Vec Look{1, 0, 0};
	double Tuck = 0, Fov = 85;
	Groove Track;
	double Steer = 0;

	void Follow(double Dt, bool bSnap)
	{
		const Vec Travel = Rider.Vel.Unit();
		Look = bSnap ? Travel : (Look + (Travel - Look) * std::min(1.0, 4 * Dt)).Unit();
		const double Wanted = std::clamp((Rider.SpeedKmh() - 60) / 190, 0.0, 1.0) * 20 + 85 + 14 * Rider.Kick + (Rider.bBoosting ? 6 : 0);
		Fov = bSnap ? Wanted : Fov + (Wanted - Fov) * std::min(1.0, (Rider.Kick > 0.3 ? 12 : 5) * Dt);
	}
};

/** The camera behind the rider. */
static SnowFx::View FxCamera(const View& V)
{
	SnowFx::View E;
	E.Pos = V.Rider.Pos - V.Look * 7.5 + Vec{0, 0, 2.5};
	E.Forward = (V.Rider.Pos + V.Look * 5 + Vec{0, 0, 3.4} - E.Pos).Unit();
	E.Right = Vec{-E.Forward.Y, E.Forward.X, 0}.Unit();
	E.Up = SnowFx::Cross(E.Forward, E.Right);
	return E;
}

/** The snow in the air, as SnowEffects.cpp shows it. scene.py draws it on top of the picture. */
static void WriteSpray(const SnowFx::System& Fx)
{
	std::vector<float> Out;
	for (const SnowFx::Layer L : {SnowFx::Flakes, SnowFx::Snow})
		for (size_t K = 0; K < static_cast<size_t>(Fx.Live(L)) * 4; ++K)
		{
			const SnowFx::Vertex& P = Fx.Get(L)[K];
			Out.insert(Out.end(), {P.X, P.Y, P.Z, P.R, P.G, P.B, P.A});
		}
	if (Out.empty()) return;
	std::FILE* F = Open("spray.bin");
	std::fwrite(Out.data(), 4, Out.size(), F);
	std::fclose(F);
	Next();
	std::fprintf(Json, "{\"type\":\"spray\",\"name\":\"spray\"}");
}

/** The tunnel of the views "tunnel", "inside" and "exit": PREVIEW_TUNNEL, or the first one. -1 = the course has none. */
static int WantedTunnel()
{
	const char* Text = std::getenv("PREVIEW_TUNNEL");
	const int Count = static_cast<int>(Slope::Active().Tunnels.size());
	return std::min(Text ? std::atoi(Text) : 0, Count - 1);
}

/** Aims for the next ramp or tunnel, or for the centre line. Releases a jump at the lip. */
static RiderSim::Controls Drive(const RiderSim::Rider& R, bool bJump, bool bTunnels)
{
	const std::shared_ptr<const Slope::LanePlan>& Lanes = Slope::Active().Lanes;
	const auto To = [&R](double X, double Y) {
		RiderSim::Controls C;
		C.Steer = std::clamp((std::atan2(Y - R.Pos.Y, X - R.Pos.X) / RiderSim::Rad - R.Heading) / 12, -1.0, 1.0);
		return C;
	};
	for (int K = 0; K < static_cast<int>(Slope::Active().Tunnels.size()); ++K)
	{
		const Slope::Tunnel& T = Slope::ActiveTunnel(K);
		if ((bTunnels ? K != WantedTunnel() : T.Reach <= 0) || R.Pos.X < T.Mouth - 230 || R.Pos.X > T.Exit) continue;
		const double X = R.Pos.X + 25;
		return To(X, X > T.Mouth - 36 && X < T.Exit ? Slope::TunnelMiddle(T, X) : Slope::Center(X) + (T.Strand >= 0 && Lanes ? Slope::StrandAt(*Lanes, T.Strand, X).Off : T.Path.front().Y));
	}
	if (Lanes)
	{
		// Stays in its lane, and jumps from the ramps of this lane.
		const double X = R.Pos.X + 25;
		RiderSim::Controls C = To(X, Slope::Center(X) + Slope::NearStrand(*Lanes, X, R.Pos.Y - Slope::Center(R.Pos.X)));
		for (const Slope::Ramp& Ramp : Slope::Active().Ramps)
			C.bCrouch |= bJump && Ramp.Lip() - R.Pos.X > 1 && Ramp.Lip() - R.Pos.X < 60 && std::abs(Ramp.Y - R.Pos.Y + Slope::Center(R.Pos.X)) < 12;
		return C;
	}
	const double Off = R.Pos.Y - Slope::Center(R.Pos.X);
	double Aim = 0, Best = 1e9;
	bool bCrouch = false;
	for (const Slope::Ramp& Ramp : Slope::Active().Ramps)
	{
		const double Ahead = Ramp.Lip() - R.Pos.X;
		if (Ahead < 1 || Ahead > 260) continue;
		const double Cost = Ahead + 6 * std::abs(Ramp.Y - Off);
		if (Cost < Best) { Best = Cost; Aim = Ramp.Y; bCrouch = bJump && Ahead < 60; }
	}
	const double X = R.Pos.X + 40;
	RiderSim::Controls C;
	C.bCrouch = bCrouch;
	const double Wanted = std::atan2(Slope::Center(X) + Aim - R.Pos.Y, 40) / RiderSim::Rad;
	C.Steer = std::clamp((Wanted - R.Heading) / 12, -1.0, 1.0);
	return C;
}

/** A place with a strong bend and much scenery in front. */
static double FindBend()
{
	const Slope::Course& C = Slope::Active();
	double Best = -1, At = C.Finish * 0.5;
	for (double X = C.Finish * 0.2; X < C.Finish * 0.85; X += 20)
	{
		bool bRamp = false;
		for (const Slope::Ramp& R : C.Ramps) bRamp |= X > R.X - 60 && X < R.X + 170;
		if (bRamp) continue;
		int Count = 0;
		for (int I = static_cast<int>(X / Slope::PropCell); I < static_cast<int>((X + 160) / Slope::PropCell); ++I)
			for (int J = -20; J <= 20; ++J) Count += Slope::GetProp(I, J).bExists;
		const double Bend = std::abs(Slope::Center(X + 120) - 2 * Slope::Center(X + 40) + Slope::Center(X - 40));
		const double Score = (Bend + 1) * (Count + 10);
		if (Score > Best) { Best = Score; At = X; }
	}
	return At;
}

int main(int Count, char** Args)
{
	if (Count < 4) { std::fprintf(stderr, "dump <folder> <course> <start|jump|bend|drift|finish|mine|grind|wreck|bigtree|metres> [models]\n"); return 2; }
	Folder = Args[1];
	Slope::Select(std::atoi(Args[2]));
	const std::string Want = Args[3];
	std::string List = Count > 4 ? Args[4] : "";
	for (char* Part = std::strtok(List.data(), ","); Part; Part = std::strtok(nullptr, ",")) Models.insert(Part);
	const Slope::Course& C = Slope::Active();
	const bool bJump = Want == "jump", bTunnel = Want == "tunnel" || Want == "inside" || Want == "exit";
	if (bTunnel && WantedTunnel() < 0) { std::fprintf(stderr, "%s has no tunnel\n", C.Name); return 2; }
	const auto Goals = [&C](const std::string& Name) {
		const Slope::Tunnel& T = C.Tunnels[static_cast<size_t>(WantedTunnel())];
		const char* At = std::getenv("PREVIEW_AT"); // Metres after the mouth.
		return At ? T.Mouth + std::atof(At) : Name == "tunnel" ? T.Mouth - 48 : Name == "inside" ? T.Mouth + 0.42 * (T.Exit - T.Mouth) : T.Exit - 17;
	};
	const double Goal = Want == "start" ? 0 : Want == "bend" || Want == "drift" ? FindBend() : Want == "finish" ? C.Finish - 130 : bTunnel ? Goals(Want) : bJump ? 1e9 : std::atof(Want.c_str());

	View V;
	V.Rider.bNoCrash = true;
	if (Want == "finish")
	{
		// Starts after the last jump, at the normal speed.
		const double X = C.Finish - 230, Y = Slope::Center(X);
		V.Rider.Pos = {X, Y, Slope::Height(X, Y)};
		V.Rider.Vel = V.Rider.Forward() * 47;
	}
	const bool bFeature = AtFeature(Want, V.Rider);
	const double GrindTo = bFeature && Want == "grind" ? V.Rider.Pos.X + (C.Lines[0].Points.back().X - C.Lines[0].Points[0].X) * 0.55 : 0;
	if (bTunnel)
	{
		// Starts above the tunnel, at a normal speed.
		const Slope::Tunnel& T = C.Tunnels[static_cast<size_t>(WantedTunnel())];
		const double X = T.Mouth - (C.Lanes ? 85 : 190), Y = Slope::Center(X) + (C.Lanes && T.Strand >= 0 ? Slope::StrandAt(*C.Lanes, T.Strand, X).Off : 0.5 * T.Path.front().Y);
		V.Rider.Pos = {X, Y, Slope::Height(X, Y)};
		V.Rider.Vel = V.Rider.Forward() * 32;
	}
	V.Follow(0, true);
	bool bOnSnow = false;
	double Ready = 0, Riding = 0, Drift = 0;
	RiderSim::Controls In;
	SnowFx::System Fx;
	for (int Step = 0; Step < 60 * 180; ++Step)
	{
		In = bFeature ? RiderSim::Controls{} : Drive(V.Rider, true, bTunnel);
		if (Want == "drift" && V.Rider.Pos.X > Goal && !V.Rider.bAir) { In.Steer = Drift < 0.35 ? -0.3 : 1; In.bCrouch = In.bTuck = false; Drift += 1.0 / 60; }
		for (int K = 0; K < 2; ++K) V.Rider.Step(In, 1.0 / 120);
		const bool bNow = !V.Rider.bAir && V.Rider.Rail < 0;
		if (bNow) V.Track.Ride(V.Rider, In.Steer, !bOnSnow);
		bOnSnow = bNow;
		Riding = bNow ? Riding + 1.0 / 60 : 0; // After a landing, the camera needs a moment.
		V.Follow(1.0 / 60, false);
		Fx.Step(V.Rider, FxCamera(V), 1.0 / 60);
		if (bFeature)
		{
			if (Want == "grind" ? V.Rider.Pos.X > GrindTo : V.Rider.Time > 0.9) break;
			continue;
		}
		if (bJump)
		{
			for (const Slope::Ramp& R : C.Ramps) if (V.Rider.bAir && V.Rider.Pos.X > R.Lip()) Ready += 1.0 / 60;
			if (Ready > 0.0 && V.Rider.bAir && V.Rider.AirTime > 0.9) break;
		}
		else if (Want == "start" ? V.Rider.Time > 1.2 : Want != "drift" && V.Rider.Pos.X >= Goal && (bTunnel || Riding > 0.8 || V.Rider.Pos.X > Goal + 150)) break;
		if (Drift > 1.15 || V.Rider.Pos.X > C.Finish - 20) break;
	}
	V.Steer = In.Steer;

	const RiderSim::Rider& R = V.Rider;
	// PREVIEW_CAMERA="eye,target": other heights than 2.5 m and 3.4 m above the rider, to try another view angle.
	double EyeUp = 2.5, TargetUp = 3.4;
	if (const char* Try = std::getenv("PREVIEW_CAMERA")) std::sscanf(Try, "%lf,%lf", &EyeUp, &TargetUp);
	Vec Eye = R.Pos - V.Look * 7.5 + Vec{0, 0, EyeUp};
	const Vec Chest = R.Pos + Vec{0, 0, 1};
	Eye = Chest + (Eye - Chest) * Slope::CameraRoom(Chest, Eye);
	const int Inside = Slope::CameraInTunnel(R.Tunnel, R.LastTunnel, Eye.X) ? std::max(R.Tunnel, R.LastTunnel) : -1;
	Eye.Z = std::max(Eye.Z, Slope::GroundHeight(Inside, Eye.X, Eye.Y) + 0.9);
	Slope::HoldCamera(R.Tunnel, R.LastTunnel, Eye);
	Vec Target = R.Pos + V.Look * 5 + Vec{0, 0, TargetUp};
	if (std::getenv("PREVIEW_BACK"))
	{
		// From the front of the rider, up the hill: the exit of a tunnel.
		Eye = R.Pos + V.Look * 20;
		Eye.Z = std::max(Eye.Z + 2, Slope::Height(Eye.X, Eye.Y) + 2.5);
		Target = R.Pos - V.Look * 8 + Vec{0, 0, 1.5};
	}
	while (!V.Track.Fine.empty() && V.Track.Fine.begin()->second.X0 < Eye.X - 40) V.Track.Fine.erase(V.Track.Fine.begin());

	Json = Open("scene.json");
	const double FinishZ = Slope::BaseHeight(C.Finish, Slope::Center(C.Finish));
	std::fprintf(Json, "{\"course\":\"%s\",\"index\":%d,\"view\":\"%s\",\"x\":%.1f,\"speed\":%.0f,\"air\":%s,\n"
		"\"eye\":[%.4f,%.4f,%.4f],\"target\":[%.4f,%.4f,%.4f],\"fov\":%.3f,\"fogz\":%.3f,\"cloudsea\":%.1f,\"length\":%.1f,\"items\":[",
		C.Name, Slope::Selected(), Want.c_str(), R.Pos.X, R.SpeedKmh(), R.bAir ? "true" : "false",
		Eye.X, Eye.Y, Eye.Z, Target.X, Target.Y, Target.Z, V.Fov, FinishZ, C.CloudSea, C.Length());
	WriteSnow(V.Track.Fine, std::min(Eye.X, R.Pos.X - 20));
	WriteGroove(V.Track, std::min(Eye.X, R.Pos.X - 20));
	WriteIce();
	WriteTunnels();
	WritePoles();
	WriteRails();
	WriteScenery();
	WriteForest();
	WriteVenue(Eye);
	WriteNature(Eye);
	WriteFeatures(Eye);
	WriteSpray(Fx);

	// The rider. Without models it is a box on a box.
	const double Slip = R.bAir || R.Rail >= 0 ? 0 : SnowRibbon::SlipAngle(R.Heading, R.Vel);
	const double Board = (R.Heading + SnowRibbon::ShownSlip(Slip) - Slip) * RiderSim::Rad;
	const Vec Forward = R.bAir ? Vec{std::cos(R.Heading * RiderSim::Rad), std::sin(R.Heading * RiderSim::Rad), 0} : Vec{std::cos(Board), std::sin(Board), R.Forward().Z};
	const Vec Up0 = R.bAir ? Vec{C.Grade * 0.6, 0, 1}.Unit() : R.Up();
	const Vec F = (Forward - Up0 * Forward.Dot(Up0)).Unit();
	const Vec Side{Up0.Y * F.Z - Up0.Z * F.Y, Up0.Z * F.X - Up0.X * F.Z, Up0.X * F.Y - Up0.Y * F.X};
	const Vec Origin = R.Pos - Vec{0, 0, R.bAir ? 0 : 0.12};
	const auto Attach = [&](const Vec& P, const Vec& AX, const Vec& AY, const Vec& AZ) {
		const auto World = [&](const Vec& D) { return F * D.X + Side * D.Y + Up0 * D.Z; };
		const Vec X = World(AX), Y = World(AY), Z = World(AZ), O = Origin + World(P);
		return Placed{{X.X, X.Y, X.Z, Y.X, Y.Y, Y.Z, Z.X, Z.Y, Z.Z, O.X, O.Y, O.Z}};
	};
	const bool bSkin = std::getenv("PREVIEW_SKIN") != nullptr; // scene.py adds the skinned rider.
#if HAS_POSE
	if (!bSkin && HasModel("rider_torso") && HasModel("board"))
	{
		RiderPose::State S;
		S.bAir = R.bAir;
		S.bCrouch = In.bCrouch;
		S.Steer = V.Steer;
		S.Fast = std::clamp(R.SpeedKmh() / 180, 0.0, 1.0);
		const RiderPose::Body Body = RiderPose::Solve(RiderPose::Target(S));
		for (int K = 0; K < RiderPose::PartCount; ++K)
		{
			const auto& One = Body[static_cast<size_t>(K)];
			Set Part = Model(RiderPose::PartModel(K));
			Part.Items.push_back(Attach(One.Pos, One.Rot * Vec{1, 0, 0}, One.Rot * Vec{0, 1, 0}, One.Rot * Vec{0, 0, 1}));
		}
	}
	else
#endif
	if (!bSkin)
	{
		const double Tall = R.bAir ? 1.5 : In.bCrouch ? 0.9 : 1.5;
		Set Box = Shape("Cube", {0.5, 0.5, 0.5});
		Box.Items.push_back(Attach({0, 0, 0.04}, {1.6, 0, 0}, {0, 0.3, 0}, {0, 0, 0.05}));
		Box.Items.push_back(Attach({0, 0, 0.10 + 0.5 * Tall}, {0.35, 0, 0}, {0, 0.5, 0}, {0, 0, Tall}));
	}
	// The pose is a picture name of Art/rider_tool.cpp.
	const char* Pose = R.bAir ? "air" : In.bCrouch ? "crouch" : V.Steer > 0.5 ? "right" : V.Steer < -0.5 ? "left" : "ride";
	std::fprintf(Json, "],\n\"rider\":{\"pose\":\"%s:%.0f\",\"air\":%s,\"place\":[", Pose, R.SpeedKmh(), R.bAir ? "true" : "false");
	const Placed Base = Attach({0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1});
	for (int K = 0; K < 12; ++K) std::fprintf(Json, "%s%.6f", K ? "," : "", Base.M[K]);
	std::fprintf(Json, "]},\n\"spots\":[");
	for (int K = 5; K + 1 < Count; K += 2)
	{
		const double X = std::atof(Args[K]);
		const Vec P = Ground(X, Slope::Center(X) + std::atof(Args[K + 1]));
		std::fprintf(Json, "%s[%.3f,%.3f,%.3f]", K > 5 ? "," : "", P.X, P.Y, P.Z);
	}
	std::fprintf(Json, "]}\n");
	std::fclose(Json);
	std::printf("%s %s: x %.0f m, %.0f km/h, %s\n", C.Name, Want.c_str(), R.Pos.X, R.SpeedKmh(), R.bAir ? "in the air" : "on the snow");
	return 0;
}
