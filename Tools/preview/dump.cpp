// Writes one view of a course for scene.py: the camera, the snow, the ice and all props.
// It compiles against the real Course.h and RiderSim.h of a source folder:
//   c++ -std=c++20 -O2 -I<folder with Course.h> dump.cpp -o dump
//   ./dump <output folder> <course> <start|jump|bend|finish|metres> [models, with commas] [metres side]...
// Each pair at the end is a place for one more model: its position on the snow goes into scene.json.
// A simple autopilot rides the course with the real movement code, so the speed, the view angle and the
// track in the snow are the same as in the game. The layout of the props follows CourseProps.cpp, the snow
// follows SnowField.cpp and the camera follows SnowRiderPawn.cpp. Change this file when those files change.
// Output: Unreal axes (X forward, Y right, Z up) in metres.

#include "RiderSim.h"
#include "SnowTrack.h"
#if __has_include("CourseMesh.h")
#include "CourseMesh.h"
#define HAS_LAND 1
#else
#define HAS_LAND 0
#endif
#if __has_include("RiderPose.h")
#include "RiderPose.h"
#define HAS_POSE 1
#else
#define HAS_POSE 0
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>

using RiderSim::Vec;
namespace Slope = RiderSim::Slope;

static double Perlin(double X, double Y);

#if HAS_LAND
namespace Snow = CourseMesh;
static bool HasLand() { return static_cast<bool>(Slope::Active().Land); }
static Snow::Color ColorAt(double X, double Y, const Vec& N) { return Snow::SnowColor(X, Y, N); }
#else
// The same shape as in SnowField.cpp, for a source folder without CourseMesh.h.
namespace Snow
{
	constexpr double StartX = -20.0, StartY = -150.0;
	constexpr int Total = 300, Across = 180, BandCells = 20, TileCells = 5, TilesAcross = Total / TileCells;
	struct Color { float R = 0, G = 0, B = 0, A = 0; };
	struct Mesh { std::vector<Vec> Points, Normals; std::vector<Color> Colors; std::vector<int> Triangles; };
	static int BandCount() { return static_cast<int>(std::ceil((Slope::Active().Length() - StartX) / BandCells)); }
	static int FirstColumn(int Band)
	{
		const double Middle = Slope::Center(StartX + (Band + 0.5) * BandCells);
		return std::clamp(static_cast<int>(std::lround((Middle - Across * 0.5 - StartY) / TileCells)) * TileCells, 0, Total - Across);
	}
	static Vec ShadeNormal(double X, double Y)
	{
		for (const Slope::Ramp& Ramp : Slope::Active().Ramps)
		{
			const double U = X - Ramp.Lip();
			if (U > -0.3 && U <= 0.5) { X -= U + 0.3; break; }
			if (U > 0.5 && U < Slope::DropLength + 0.3) { X += Slope::DropLength + 0.3 - U; break; }
		}
		return Slope::Normal(X, Y);
	}
	static Mesh MakeFar() { return {}; }
}
static bool HasLand() { return false; }
static Snow::Color ColorAt(double X, double Y, const Vec&)
{
	const double Shade = std::clamp(0.80 + 0.10 * Perlin(X / 23.0 + 100.0, Y / 17.0 + 100.0) + 0.10 * Perlin(X / 5.0 + 300.0, Y / 19.0 + 300.0), 0.55, 0.95);
	const Slope::Course& C = Slope::Active();
	return {static_cast<float>(Shade * C.Red), static_cast<float>(Shade * C.Green), static_cast<float>(Shade * C.Blue), 0.f};
}
#endif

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
static void WriteMesh(const std::string& Name, const char* Kind, const Snow::Mesh& M, bool bCast)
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
	std::fclose(F);
	Next();
	std::fprintf(Json, "{\"type\":\"mesh\",\"name\":\"%s\",\"kind\":\"%s\",\"points\":%zu,\"triangles\":%zu,\"cast\":%s}",
		Name.c_str(), Kind, M.Points.size(), M.Triangles.size() / 3, bCast ? "true" : "false");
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
		Pole(Edge, bEdge, X, Slope::Center(X) - Side, 1);
		Pole(Edge, bEdge, X, Slope::Center(X) + Side, -1);
	}
	for (const Slope::Ramp& R : C.Ramps)
	{
		Pole(Lip, bLip, R.Lip() - 1, Slope::RampY(R) - R.HalfWidth, -1);
		Pole(Lip, bLip, R.Lip() - 1, Slope::RampY(R) + R.HalfWidth, 1);
	}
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

static void WriteScenery()
{
	const Slope::Scenery Kind = Slope::Active().Props;
	if (Kind == Slope::Scenery::None) return;
	const bool bTrees = Kind == Slope::Scenery::Trees, bIce = Kind == Slope::Scenery::IceSpires;
	std::vector<Set> Sets;
	Sets.reserve(3); // Set writes itself when it ends, so it must not move.
	const std::string Stem = bTrees ? "tree_" : bIce ? "ice_" : "rock_";
	for (const char* End : {"a", "b", "c"})
	{
		if (HasModel((Stem + End).c_str())) Sets.push_back(Model((Stem + End).c_str()));
	}
	if (!Sets.empty())
	{
		EachProp([&](const Slope::Prop& P) {
			Sets[static_cast<size_t>(std::floor(P.Turn * 10)) % Sets.size()].Add(Ground(P.X, P.Y), {P.Size, P.Size, P.Size}, {0, P.Turn, 0});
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

static void WriteMountains()
{
	const Slope::Course& C = Slope::Active();
#if HAS_LAND
	if (HasLand())
	{
		Set Trees = Shape("Cone", {0.03, 0.09, 0.06});
		Trees.bCast = false;
		for (const Snow::FarTree& T : Snow::FarTrees()) Trees.Add(T.Foot + Vec{0, 0, 5 * T.Size}, Vec{4.8, 4.8, 10} * T.Size);
		return;
	}
#endif
	Set Rock = Shape("Cone", {0.22, 0.26, 0.34}), White = Shape("Cone", {0.75, 0.81, 0.90});
	Rock.bCast = White.bCast = false;
	Stream Random(17 + Slope::Selected());
	for (double X = -600; X < C.Length() + 3500; X += 330)
	{
		for (double Side : {-1.0, 1.0})
		{
			const double Tall = Random.Range(700, 1300);
			const double Wide = Tall * Random.Range(1.3f, 1.8f);
			const double Y = Side * (Wide * 0.5 + Random.Range(260, 900));
			const double Foot = -C.Grade * std::min(X, C.Length()) - 250;
			const Turn T{0, Random.Range(0, 360), 0};
			Rock.Add({X, Y, Foot + Tall * 0.5}, {Wide, Wide * 0.9, Tall}, T);
			White.Add({X, Y, Foot + Tall * (1 - 0.225) + 6}, Vec{Wide * 1.04, Wide * 0.94, Tall} * 0.45, T);
		}
	}
}

// ------------------------------------------------------------------ Snow and ice, as in SnowField.cpp

using Tiles = std::map<std::pair<int, int>, SnowTrack::Tile>;

static void Press(Tiles& All, const Vec& From, const Vec& To, double HalfWidth, double Depth)
{
	const double Reach = HalfWidth + 0.6;
	const auto Cell = [](double V, double Start) { return static_cast<int>(std::floor((V - Start) / SnowTrack::TileSize)); };
	for (int X = Cell(std::min(From.X, To.X) - Reach, Snow::StartX); X <= Cell(std::max(From.X, To.X) + Reach, Snow::StartX); ++X)
	{
		for (int Y = Cell(std::min(From.Y, To.Y) - Reach, Snow::StartY); Y <= Cell(std::max(From.Y, To.Y) + Reach, Snow::StartY); ++Y)
		{
			SnowTrack::Tile& T = All[{X, Y}];
			T.X0 = Snow::StartX + X * SnowTrack::TileSize;
			T.Y0 = Snow::StartY + Y * SnowTrack::TileSize;
			T.Stamp(From.X, From.Y, To.X, To.Y, HalfWidth, Depth);
		}
	}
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
				M.Colors.push_back(ColorAt(X, Y, M.Normals.back()));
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
		for (int I = 0; I < SnowTrack::Points; ++I)
		{
			for (int J = 0; J < SnowTrack::Points; ++J)
			{
				const double X = T.X0 + I * CellSize, Y = T.Y0 + J * CellSize, Offset = T.Offset(I, J);
				const int I0 = std::max(I - 1, 0), I1 = std::min(I + 1, Cells), J0 = std::max(J - 1, 0), J1 = std::min(J + 1, Cells);
				const Vec N = Snow::ShadeNormal(X, Y);
				M.Points.push_back({X, Y, Slope::Height(X, Y) + Offset});
				M.Normals.push_back(Vec{N.X / N.Z - (T.Offset(I1, J) - T.Offset(I0, J)) / ((I1 - I0) * CellSize),
					N.Y / N.Z - (T.Offset(I, J1) - T.Offset(I, J0)) / ((J1 - J0) * CellSize), 1}.Unit());
				Snow::Color C = ColorAt(X, Y, N);
				const float P = static_cast<float>(0.6 * std::clamp(-Offset / 0.16, 0.0, 1.0));
				C = {C.R + (0.42f - C.R) * P, C.G + (0.53f - C.G) * P, C.B + (0.68f - C.B) * P, C.A * (1 - P)};
				M.Colors.push_back(C);
				if (I == Cells || J == Cells || Slope::IsDrop(X + CellSize * 0.5, Y + CellSize * 0.5)) continue;
				const int A = Base + I * SnowTrack::Points + J, Down = A + SnowTrack::Points;
				M.Triangles.insert(M.Triangles.end(), {A, A + 1, Down, A + 1, Down + 1, Down});
			}
		}
	}
	WriteMesh("track", "snow", M, true);
	WriteMesh("far", "snow", Snow::MakeFar(), false);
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
				Floor.Colors.push_back(ColorAt(X, Y, Floor.Normals.back()));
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

// ------------------------------------------------------------------ Ride and camera, as in SnowRiderPawn.cpp

struct View
{
	RiderSim::Rider Rider;
	Vec Look{1, 0, 0};
	double Tuck = 0, Fov = 85;
	Tiles Track;
	double Steer = 0;

	void Follow(double Dt, bool bSnap)
	{
		const Vec Travel = Rider.Vel.Unit();
		Look = bSnap ? Travel : (Look + (Travel - Look) * std::min(1.0, 4 * Dt)).Unit();
		const double Wanted = std::clamp((Rider.SpeedKmh() - 60) / 190, 0.0, 1.0) * 20 + 85 + 14 * Rider.Kick + (Rider.bBoosting ? 6 : 0);
		Fov = bSnap ? Wanted : Fov + (Wanted - Fov) * std::min(1.0, (Rider.Kick > 0.3 ? 12 : 5) * Dt);
	}
};

/** Aims for the next ramp, or for the centre line. Releases a jump at the lip. */
static RiderSim::Controls Drive(const RiderSim::Rider& R, bool bJump)
{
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
	if (Count < 4) { std::fprintf(stderr, "dump <folder> <course> <start|jump|bend|finish|metres> [models]\n"); return 2; }
	Folder = Args[1];
	Slope::Select(std::atoi(Args[2]));
	const std::string Want = Args[3];
	std::string List = Count > 4 ? Args[4] : "";
	for (char* Part = std::strtok(List.data(), ","); Part; Part = std::strtok(nullptr, ",")) Models.insert(Part);
	const Slope::Course& C = Slope::Active();
	const bool bJump = Want == "jump";
	const double Goal = Want == "start" ? 0 : Want == "bend" ? FindBend() : Want == "finish" ? C.Finish - 130 : bJump ? 1e9 : std::atof(Want.c_str());

	View V;
	V.Rider.bNoCrash = true;
	if (Want == "finish")
	{
		// Starts after the last jump, at the normal speed.
		const double X = C.Finish - 230, Y = Slope::Center(X);
		V.Rider.Pos = {X, Y, Slope::Height(X, Y)};
		V.Rider.Vel = V.Rider.Forward() * 47;
	}
	V.Follow(0, true);
	bool bOnSnow = false;
	double Ready = 0, Riding = 0;
	Vec Last;
	RiderSim::Controls In;
	for (int Step = 0; Step < 60 * 180; ++Step)
	{
		In = Drive(V.Rider, true);
		for (int K = 0; K < 2; ++K) V.Rider.Step(In, 1.0 / 120);
		const bool bNow = !V.Rider.bAir && V.Rider.Rail < 0;
		if (bNow)
		{
			const double Carve = std::abs(In.Steer);
			if (!bOnSnow && V.Rider.Impact > 0.15) Press(V.Track, V.Rider.Pos, V.Rider.Pos, 0.4 + 0.6 * V.Rider.Impact, 0.16 + 0.16 * V.Rider.Impact);
			Press(V.Track, bOnSnow ? Last : V.Rider.Pos, V.Rider.Pos, 0.20 + 0.10 * Carve, 0.14 + 0.08 * Carve);
		}
		bOnSnow = bNow;
		Riding = bNow ? Riding + 1.0 / 60 : 0; // After a landing, the camera needs a moment.
		Last = V.Rider.Pos;
		V.Follow(1.0 / 60, false);
		if (bJump)
		{
			for (const Slope::Ramp& R : C.Ramps) if (V.Rider.bAir && V.Rider.Pos.X > R.Lip()) Ready += 1.0 / 60;
			if (Ready > 0.0 && V.Rider.bAir && V.Rider.AirTime > 0.9) break;
		}
		else if (Want == "start" ? V.Rider.Time > 1.2 : V.Rider.Pos.X >= Goal && (Riding > 0.8 || V.Rider.Pos.X > Goal + 150)) break;
		if (V.Rider.Pos.X > C.Finish - 20) break;
	}
	V.Steer = In.Steer;

	const RiderSim::Rider& R = V.Rider;
	Vec Eye = R.Pos - V.Look * 7.5 + Vec{0, 0, 3};
	Eye.Z = std::max(Eye.Z, Slope::Height(Eye.X, Eye.Y) + 0.9);
	const Vec Target = R.Pos + V.Look * 5 + Vec{0, 0, 1};
	while (!V.Track.empty() && V.Track.begin()->second.X0 < Eye.X - 40) V.Track.erase(V.Track.begin());

	Json = Open("scene.json");
	const double FinishZ = Slope::BaseHeight(C.Finish, Slope::Center(C.Finish));
	std::fprintf(Json, "{\"course\":\"%s\",\"index\":%d,\"view\":\"%s\",\"land\":%s,\"x\":%.1f,\"speed\":%.0f,\"air\":%s,\n"
		"\"eye\":[%.4f,%.4f,%.4f],\"target\":[%.4f,%.4f,%.4f],\"fov\":%.3f,\"fogz\":%.3f,\"length\":%.1f,\"items\":[",
		C.Name, Slope::Selected(), Want.c_str(), HasLand() ? "true" : "false", R.Pos.X, R.SpeedKmh(), R.bAir ? "true" : "false",
		Eye.X, Eye.Y, Eye.Z, Target.X, Target.Y, Target.Z, V.Fov, FinishZ, C.Length());
	WriteSnow(V.Track, Eye.X);
	WriteIce();
	WritePoles();
	WriteRails();
	WriteScenery();
	WriteMountains();

	// The rider. Without models it is a box on a box.
	const Vec Forward = R.bAir ? Vec{std::cos(R.Heading * RiderSim::Rad), std::sin(R.Heading * RiderSim::Rad), 0} : R.Forward();
	const Vec Up0 = R.bAir ? Vec{C.Grade * 0.6, 0, 1}.Unit() : Slope::Normal(R.Pos.X, R.Pos.Y);
	const Vec F = (Forward - Up0 * Forward.Dot(Up0)).Unit();
	const Vec Side{Up0.Y * F.Z - Up0.Z * F.Y, Up0.Z * F.X - Up0.X * F.Z, Up0.X * F.Y - Up0.Y * F.X};
	const Vec Origin = R.Pos - Vec{0, 0, R.bAir ? 0 : 0.12};
	const auto Attach = [&](const Vec& P, const Vec& AX, const Vec& AY, const Vec& AZ) {
		const auto World = [&](const Vec& D) { return F * D.X + Side * D.Y + Up0 * D.Z; };
		const Vec X = World(AX), Y = World(AY), Z = World(AZ), O = Origin + World(P);
		return Placed{{X.X, X.Y, X.Z, Y.X, Y.Y, Y.Z, Z.X, Z.Y, Z.Z, O.X, O.Y, O.Z}};
	};
#if HAS_POSE
	if (HasModel("rider_torso") && HasModel("board"))
	{
		RiderPose::State S;
		S.bAir = R.bAir;
		S.bCrouch = In.bCrouch;
		S.Steer = V.Steer;
		S.Fast = std::clamp(R.SpeedKmh() / 180, 0.0, 1.0);
		if (R.bAir) { S.Style = RiderPose::GrabIndy; S.Tweak = 0.6; }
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
	{
		const double Tall = R.bAir ? 1.5 : In.bCrouch ? 0.9 : 1.5;
		Set Box = Shape("Cube", {0.5, 0.5, 0.5});
		Box.Items.push_back(Attach({0, 0, 0.04}, {1.6, 0, 0}, {0, 0.3, 0}, {0, 0, 0.05}));
		Box.Items.push_back(Attach({0, 0, 0.10 + 0.5 * Tall}, {0.35, 0, 0}, {0, 0.5, 0}, {0, 0, Tall}));
	}
	std::fprintf(Json, "],\n\"spots\":[");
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
