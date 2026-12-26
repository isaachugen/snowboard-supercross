#pragma once

// Where the natural scenery stands: cliffs, rocks, dead wood and young firs beside the course.
// Plain C++ with no Unreal types, so Tests/nature.sh can examine it. Units: metres and degrees.
// The same course always gives the same result.
// - Everything that a player can see stays outside Slope::SideLimit + Margin, because these models have no collision.
// - A scan of a cliff is an open sheet with a shoulder of snow behind it (Tools/scans/shoulder.py).
//   The foot and the end of the shoulder are below the snow, so its back is never visible.
// - The ground is the surface that SnowField draws, also on the coarse mountains next to the bands.

#include "CourseMesh.h"
#include "NatureShapes.h"
#include "VenueLayout.h"

#include <string_view>

namespace NatureLayout
{
namespace Slope = RiderSim::Slope;
using RiderSim::Vec;

enum class Class : uint8_t { Cliff, Large, Middle, Small, Wood, Tree, Forest }; // Forest = large firs with a far version.

/** One model. The directions are the same as in VenueLayout::Item. */
struct Item
{
	const Shape* Model = nullptr;
	Class Kind = Class::Small;
	double X = 0, Y = 0, Z = 0;
	double Pitch = 0, Yaw = 0, Roll = 0;
	double Scale = 1;
};

constexpr double Margin = 3.0;              // Free snow between the rideable part and the first visible point.
constexpr double Reach = 330.0;             // Nothing stands farther from the centre line.

/** The height of the visible snow surface: the 1 m cells of the bands, or the triangles of the far mesh. */
class Ground
{
public:
	Ground() : Mesh(CourseMesh::MakeFar()), Bands(CourseMesh::BandCount())
	{
		Rows = static_cast<int>((Slope::Active().Length() + 400) / Cell) + 1;
		Bins.resize(static_cast<size_t>(Rows * Columns));
		for (size_t K = 0; K + 2 < Mesh.Triangles.size(); K += 3)
		{
			const Vec &A = Corner(K), &B = Corner(K + 1), &C = Corner(K + 2);
			const int X0 = Row(std::min({A.X, B.X, C.X})), X1 = Row(std::max({A.X, B.X, C.X}));
			const int Y0 = Column(std::min({A.Y, B.Y, C.Y})), Y1 = Column(std::max({A.Y, B.Y, C.Y}));
			for (int I = std::max(X0, 0); I <= std::min(X1, Rows - 1); ++I)
			{
				for (int J = std::max(Y0, 0); J <= std::min(Y1, Columns - 1); ++J) Bins[Index(I, J)].push_back(static_cast<int>(K));
			}
		}
	}

	double At(double X, double Y) const
	{
		const int Band = static_cast<int>(std::floor((X - CourseMesh::StartX) / CourseMesh::BandCells));
		if (Band >= 0 && Band < Bands)
		{
			const double Off = Y - CourseMesh::StartY - CourseMesh::FirstColumn(Band);
			if (Off >= 0 && Off <= CourseMesh::Across) return Slope::Height(X, Y);
		}
		const int I = Row(X), J = Column(Y);
		if (I < 0 || I >= Rows || J < 0 || J >= Columns) return Slope::Height(X, Y);
		for (const int K : Bins[Index(I, J)])
		{
			const Vec &A = Corner(static_cast<size_t>(K)), &B = Corner(static_cast<size_t>(K) + 1), &C = Corner(static_cast<size_t>(K) + 2);
			const double D = (B.Y - C.Y) * (A.X - C.X) + (C.X - B.X) * (A.Y - C.Y);
			if (std::abs(D) < 1e-9) continue;
			const double U = ((B.Y - C.Y) * (X - C.X) + (C.X - B.X) * (Y - C.Y)) / D;
			const double V = ((C.Y - A.Y) * (X - C.X) + (A.X - C.X) * (Y - C.Y)) / D;
			if (U >= -1e-6 && V >= -1e-6 && U + V <= 1 + 1e-6) return U * A.Z + V * B.Z + (1 - U - V) * C.Z;
		}
		return Slope::Height(X, Y);
	}

	/** Height for each metre along X and Y. */
	RiderSim::Slope::Point Tilt(double X, double Y, double E = 4) const
	{
		return {(At(X + E, Y) - At(X - E, Y)) / (2 * E), (At(X, Y + E) - At(X, Y - E)) / (2 * E)};
	}

private:
	static constexpr double Cell = 12.0, FirstX = -200.0, FirstY = -480.0;
	static constexpr int Columns = 80;
	CourseMesh::Mesh Mesh;
	int Bands = 0, Rows = 0;
	std::vector<std::vector<int>> Bins;
	static int Row(double X) { return static_cast<int>(std::floor((X - FirstX) / Cell)); }
	static int Column(double Y) { return static_cast<int>(std::floor((Y - FirstY) / Cell)); }
	static size_t Index(int I, int J) { return static_cast<size_t>(I * Columns + J); }
	const Vec& Corner(size_t K) const { return Mesh.Points[static_cast<size_t>(Mesh.Triangles[K])]; }
};

/** Turns a point of a model as Unreal does. */
struct Turner
{
	Vec AX, AY, AZ;
	explicit Turner(const Item& I)
	{
		const double SP = std::sin(I.Pitch * RiderSim::Rad), CP = std::cos(I.Pitch * RiderSim::Rad), SY = std::sin(I.Yaw * RiderSim::Rad),
			CY = std::cos(I.Yaw * RiderSim::Rad), SR = std::sin(I.Roll * RiderSim::Rad), CR = std::cos(I.Roll * RiderSim::Rad);
		AX = Vec{CP * CY, CP * SY, SP} * I.Scale;
		AY = Vec{SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP} * I.Scale;
		AZ = Vec{-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP} * I.Scale;
	}
	Vec operator()(const Spot& P) const { return AX * P.X + AY * P.Y + AZ * P.Z; }
};

/** How a cliff stands: alone (it looks at the riders who arrive), space to others, visible part, weight of the wanted distance. */
struct Style { bool bAlone = false; double Apart = 0.62, Buried = 0.55, Pull = 0.012, Tallest = 60; };

class Builder
{
public:
	/** A strong picture that the rider sees coming. Between two of them the course is calm. */
	enum class Scene : uint8_t { Gate, Wall, Skyline, Boulders };
	struct Moment { Scene What; double X; int Side; }; // Side: -1, 1, or 0 = both.

	std::vector<Item> Items;
	std::vector<Moment> Moments;

	void Build()
	{
		Seed = 0x9E3779B9u * static_cast<uint32_t>(Slope::Selected() + 11);
		Finish = Slope::Active().Finish;
		Trees = CourseMesh::FarTrees();
		for (const VenueLayout::Item& V : VenueLayout::Make()) Venue.push_back({V.X, V.Y, V.Z, SpaceFor(V.Model), std::string_view(V.Model).substr(0, 7) == "lift_ca"});
		PlanMoments();
		for (const Moment& M : Moments) Show(M);
		Cliffs();
		Rocks();
		EdgeRocks();
		ForestEdge();
		Wood();
		YoungFirs();
	}

private:
	struct Block { double X, Y, Z, R; bool bCable; };
	struct Fit { Item Best; double Score = -1, Tall = 0, Part = 0; };
	const Ground Snow;
	std::vector<Block> Venue, Near;
	std::vector<CourseMesh::FarTree> Trees, NearTrees;
	uint32_t Seed = 1;
	double Finish = 0;

	// ---- Helpers

	double Random() { Seed ^= Seed << 13; Seed ^= Seed >> 17; Seed ^= Seed << 5; return (Seed >> 8) / 16777216.0; }
	double Random(double A, double B) { return A + (B - A) * Random(); }
	// A compiler can calculate the arguments of a call in any order. Thus never put two random numbers in one call:
	// give them names first. If not, the Mac gets other places than the tests.
	template <size_t N> const Shape& Pick(const char* const (&Names)[N]) { return Find(Names[std::min(N - 1, static_cast<size_t>(Random() * N))]); }

	static const Shape& Find(const char* Name)
	{
		for (const Shape& S : Shapes())
		{
			if (std::string_view(S.Model) == Name) return S;
		}
		return Shapes().front();
	}

	/** Free space around the origin of a venue model. */
	static double SpaceFor(std::string_view Name)
	{
		struct Space { std::string_view Name; double R; };
		static constexpr Space Spaces[] = {
			{"chalet_a", 12}, {"chalet_b", 15}, {"grandstand", 10}, {"scoreboard", 10}, {"helicopter", 10}, {"groomer", 7}, {"light_tower", 3.5},
			{"lift_tower", 5}, {"lift_station", 12}, {"start_house", 14}, {"inflatable_arch", 9}, {"banner_fence", 10}, {"net_10m", 7},
			{"crash_pad", 5}, {"trail_sign", 5}, {"finish_arch", 5}, {"lift_cable", 13}, {"lift_chair", 4},
		};
		for (const Space& S : Spaces)
		{
			if (S.Name == Name) return S.R;
		}
		return 3;
	}

	static double Heading(double X) { return std::atan2(Slope::Center(X + 8) - Slope::Center(X - 8), 16.0) / RiderSim::Rad; }
	static double Off(double X, double Y) { return Y - Slope::Center(X); }

	/** How strong the course bends here. Positive = to the right (+Y). */
	static double Bend(double X) { return Slope::Center(X + 50) - 2 * Slope::Center(X) + Slope::Center(X - 50); }

	/** True if a tree, rock or ice spire of ACourseProps stands in the circle. */
	static bool HasScenery(double X, double Y, double R)
	{
		const double Side = Off(X, Y);
		if (std::abs(Side) - R > Slope::HalfWidth + 8) return false;
		const auto Cell = [](double V) { return static_cast<int>(std::floor(V / Slope::PropCell)); };
		for (int I = Cell(X - R) - 1; I <= Cell(X + R) + 1; ++I)
		{
			for (int J = Cell(Side - R) - 1; J <= Cell(Side + R) + 1; ++J)
			{
				const Slope::Prop P = Slope::GetProp(I, J);
				if (P.bExists && std::abs(Off(P.X, P.Y)) <= Slope::HalfWidth + 6 && std::hypot(P.X - X, P.Y - Y) < R + 1.5) return true;
			}
		}
		return false;
	}

	/** Finds the venue objects and trees near a place. Room() then looks only at them. */
	void Look(double X, double Y, double R)
	{
		Near.clear();
		NearTrees.clear();
		for (const Block& B : Venue) if (std::hypot(B.X - X, B.Y - Y) < R + B.R) Near.push_back(B);
		for (const CourseMesh::FarTree& T : Trees) if (std::hypot(T.Foot.X - X, T.Foot.Y - Y) < R) NearTrees.push_back(T);
	}

	/** True if a visible point is off the course and away from the venue. */
	bool Room(const Vec& P, double Extra) const
	{
		const double Side = Off(P.X, P.Y);
		if (std::abs(Side) < Slope::SideLimit(P.X, Side < 0 ? -1 : 1) + Margin + Extra) return false;
		if (Slope::NearTunnel(P.X, Side, Extra)) return false;
		for (const Block& B : Near)
		{
			if (std::hypot(B.X - P.X, B.Y - P.Y) < B.R + Extra && (!B.bCable || P.Z > B.Z - 8)) return false;
		}
		return true;
	}

	/**
	 * Moves the model down until all hidden points are in the snow. Then it measures the visible part.
	 * Returns false if a visible point is on the course, in the venue or in a tree.
	 */
	bool Settle(Item& I, double Deep, double& Tall, double& Part, int* InTrees = nullptr) const
	{
		const Turner Turn(I);
		double Z = 1e9;
		for (const Spot& S : I.Model->Hidden)
		{
			const Vec P = Turn(S);
			Z = std::min(Z, Snow.At(I.X + P.X, I.Y + P.Y) - P.Z);
		}
		I.Z = Z - Deep;
		Tall = 0;
		int Count = 0;
		for (const Spot& S : I.Model->Shown)
		{
			const Vec P = Turn(S) + Vec{I.X, I.Y, I.Z};
			const double Up = P.Z - Snow.At(P.X, P.Y);
			if (Up < -0.4 * I.Scale) continue;
			// Points of the table are up to 1 or 2 m away from each other on a large model.
			if (!Room(P, 0.10 * I.Model->Radius * I.Scale)) return false;
			for (const CourseMesh::FarTree& T : NearTrees)
			{
				if (std::hypot(T.Foot.X - P.X, T.Foot.Y - P.Y) >= 2.2) continue;
				if (!InTrees) return false;
				++*InTrees; // A tree that grows out of a large cliff looks natural, but not many.
			}
			if (Up < 0.15) continue;
			++Count;
			Tall = std::max(Tall, Up);
		}
		Part = static_cast<double>(Count) / static_cast<double>(I.Model->Shown.size());
		return true;
	}

	// ---- Cliffs

	/** Tries many positions near X and Side * Distance. The best one shows much rock to a rider who arrives. */
	Fit FitCliff(const Shape& Model, double X, double Side, double Distance, double Scale, const Style& How = {})
	{
		Fit Out;
		const double Y0 = Slope::Center(X) + Side * Distance;
		Look(X, Y0, Model.Radius * Scale + 30);
		for (int Try = 0; Try < 60; ++Try)
		{
			Item I;
			I.Model = &Model;
			I.Kind = Class::Cliff;
			I.Scale = Scale;
			I.X = X + Random(-10, 10);
			I.Y = Y0 + Side * Random(-12, 14 + 5 * Scale);
			// The front looks to the course and a little to the riders who arrive.
			const double Back = How.bAlone ? Random(8, 52) : Random(-15, 45);
			I.Yaw = Heading(I.X) + (Side > 0 ? 180 - Back : Back);
			const Slope::Point T = Snow.Tilt(I.X, I.Y, 7);
			const double C = std::cos(I.Yaw * RiderSim::Rad), S = std::sin(I.Yaw * RiderSim::Rad);
			// The layers follow the hill along the course. The face leans back a little.
			I.Pitch = std::clamp(std::atan(T.X * C + T.Y * S) / RiderSim::Rad * Random(0.7, 1.05), -28.0, 28.0);
			I.Roll = Random(-24, 3);
			double Tall = 0, Part = 0;
			int InTrees = 0;
			if (!Settle(I, 0.3 * Scale, Tall, Part, &InTrees) || Part < 0.25 || Tall < 2.2 || Tall > How.Tallest) continue;
			bool bFree = true;
			for (const Item& Other : Items)
			{
				bFree &= Other.Kind != Class::Cliff || std::hypot(Other.X - I.X, Other.Y - I.Y) > How.Apart * (Other.Model->Radius * Other.Scale + Model.Radius * Scale);
			}
			if (!bFree) continue;
			const Vec Eye{I.X - 90, Slope::Center(I.X - 90), 0};
			const Vec To = (Eye - Vec{I.X, I.Y, 0}).Unit();
			const double Facing = To.X * -S + To.Y * C;
			// A half buried cliff looks better than one that stands on the snow.
			const double Score = 1.2 - 1.6 * std::abs(Part - How.Buried) + 0.7 * std::max(0.0, Facing) - 0.05 * InTrees - How.Pull * std::abs(std::abs(Off(I.X, I.Y)) - Distance);
			if (Score > Out.Score) Out = {I, Score, Tall, Part};
		}
		return Out;
	}

	/** The distance with the steepest rise away from the course. Returns 0 if the side is too flat for a cliff. */
	double SteepPlace(double X, double Side, double From, double To)
	{
		double Best = 0.3, At = 0;
		for (double D = From; D <= To; D += 6)
		{
			const double Y = Slope::Center(X) + Side * D;
			const double Rise = Side * Snow.Tilt(X, Y, 7).Y - 0.0016 * (D - From) + Random(0, 0.12);
			if (Rise > Best) { Best = Rise; At = D; }
		}
		return At;
	}

	/** Rock that comes out of the snow where the land is flat or falls away. It looks at the riders who arrive. */
	void Outcrop(double X, double Side, double Size)
	{
		static const char* const Models[] = {"cliff_wall", "cliff_blocks", "cliff_wall", "cliff_ledge"};
		const int Count = 1 + static_cast<int>(Random(0.3, 3.2));
		double At = X;
		for (int K = 0; K < Count; ++K)
		{
			const Shape& Model = K == 0 ? Find("cliff_wall") : Pick(Models);
			const double Scale = std::clamp(Size * Random(0.7, 1.0) * (Model.Radius < 6 ? 1.6 : 0.9), 0.9, 2.6);
			const double Radius = Model.Radius * Scale;
			const Fit F = FitCliff(Model, At, Side, Slope::SideLimit(At, Side) + 4 + 0.8 * Radius + Random(0, 10), Scale, {true});
			if (F.Score > 0)
			{
				Items.push_back(F.Best);
				Foot(F.Best, Side);
			}
			At += Radius * Random(0.9, 1.6);
		}
	}

	/** A line of cliffs along the hill: large in the middle, small at the ends. */
	void CliffLine(double X, double Side, double Length, double Size)
	{
		static const char* const Big[] = {"cliff_long", "cliff_wall", "cliff_wall", "cliff_tower"};
		static const char* const Low[] = {"cliff_blocks", "cliff_ledge", "cliff_wall", "cliff_blocks"};
		// Trees hide the lowest part of the hill, so large walls stand above them.
		const bool bTrees = Slope::Active().Props == Slope::Scenery::Trees;
		const double First = (Size > 1.7 ? 100 : 88) + (bTrees ? 14 : 0);
		double Distance = SteepPlace(X, Side, First, 190);
		if (Distance <= 0)
		{
			Outcrop(X, Side, Size);
			return;
		}
		const Shape* Before = nullptr;
		for (double Along = 0; Along < Length;)
		{
			const double Middle = 1 - std::abs(2 * (Along + 8) / Length - 1);
			const double At = X - Length / 2 + Along;
			if (At > 45 && At < Slope::Active().Length() - 60)
			{
				const Shape* Model = Middle > 0.45 ? &Pick(Big) : &Pick(Low);
				if (Model == Before) Model = Middle > 0.45 ? &Find("cliff_wall") : &Find("cliff_ledge");
				const double Wanted = Size * (0.55 + 0.6 * Middle) * Random(0.85, 1.2);
				// The long wall is very wide already.
				const bool bLong = Model->Radius > 18;
				const double Scale = std::clamp(bLong ? Wanted * 0.75 : Model->Radius < 6 ? Wanted * 1.7 : Model->Radius < 11.5 ? Wanted * 0.8 : Wanted * 1.25, 0.9, bLong ? 2.3 : 3.6);
				const Fit F = FitCliff(*Model, At, Side, Distance, Scale);
				if (F.Score > 0)
				{
					Items.push_back(F.Best);
					Before = Model;
					Foot(F.Best, Side);
				}
				Along += Model->Radius * Scale * Random(0.85, 1.4);
			}
			else Along += 12;
			// The line goes up and down on the hill.
			const double Next = SteepPlace(std::min(At + 14, Finish + 100), Side, std::max(First, Distance - 12), Distance + 14);
			Distance = Next > 0 ? 0.5 * (Distance + Next) : Distance + Random(-5, 5);
		}
	}

	/** Broken rocks on the snow below a cliff. */
	void Foot(const Item& Cliff, double Side)
	{
		const double R = Cliff.Model->Radius * Cliff.Scale;
		const int Count = 2 + static_cast<int>(Random(0.15, 0.42) * std::min(R, 20.0));
		for (int K = 0; K < Count; ++K)
		{
			const double Way = Random(-0.8, 0.8) * R, Down = R * 0.2 + std::pow(Random(), 1.7) * 16;
			const double X = Cliff.X + Way, Y = Cliff.Y - Side * Down;
			const double Size = Random();
			if (Size > 0.86) AddRock(Class::Large, X, Y, Random(1.0, 1.6));
			else if (Size > 0.5) AddRock(Class::Middle, X, Y, Random(0.7, 1.4));
			else AddRock(Class::Small, X, Y, Random(0.6, 1.3));
		}
	}

	/** Small groups in the background, with different spaces between them. */
	void Cliffs()
	{
		for (const double Side : {-1.0, 1.0})
		{
			for (double X = Random(60, 200); X < Finish + 160; X += Random(130, 270) + 190 * std::pow(Random(), 2))
			{
				if (Drama(X, Side) >= 0.35) continue;
				const double Scale = Random(0.9, 1.5), Length = Random(30, 85);
				CliffLine(X, Side, Length, Scale);
			}
		}
	}

	// ---- Moments

	/** 1 in the middle of a moment, 0 in the calm parts. */
	double Drama(double X, double Side) const
	{
		double Most = 0;
		for (const Moment& M : Moments)
		{
			if (M.Side == 0 || M.Side == Side) Most = std::max(Most, 1 - std::abs(X - M.X) / (M.What == Scene::Wall ? 190 : 140));
		}
		return Most;
	}

	/**
	 * Bends get a wall on their outer side, jumps get towers on the skyline behind the landing, and the long parts
	 * without both get gates and boulder fields.
	 */
	void PlanMoments()
	{
		const auto Free = [this](double X, double Space)
		{
			for (const Moment& M : Moments) if (std::abs(M.X - X) < Space) return false;
			return true;
		};
		Moments.push_back({Scene::Gate, Random(170, 230), 0});
		Moments.push_back({Scene::Gate, Finish - Random(190, 240), 0});
		Moments.push_back({Scene::Gate, Finish + Random(100, 140), 0}); // Behind the finish arch.
		std::vector<std::pair<double, double>> Bends;
		for (double X = 300; X < Finish - 300; X += 20)
		{
			const double B = std::abs(Bend(X));
			if (B >= 1.4 && B >= std::abs(Bend(X - 20)) && B >= std::abs(Bend(X + 20))) Bends.push_back({-B, X});
		}
		std::sort(Bends.begin(), Bends.end());
		int Walls = 0;
		for (const auto& [Weight, X] : Bends)
		{
			if (Walls >= 3 || !Free(X + 40, 330)) continue;
			Moments.push_back({Scene::Wall, X + 40, Bend(X) > 0 ? -1 : 1});
			++Walls;
		}
		int Skylines = 0;
		for (const Slope::Ramp& R : Slope::Active().Ramps)
		{
			const double X = R.Lip() + Random(210, 270);
			if (Skylines >= 3 || X > Finish - 200 || !Free(X, 290)) continue;
			Moments.push_back({Scene::Skyline, X, Random() < 0.4 ? 0 : Random() < 0.5 ? -1 : 1});
			++Skylines;
		}
		// Fill the largest gaps.
		bool bGate = false;
		while (Moments.size() < 12)
		{
			std::sort(Moments.begin(), Moments.end(), [](const Moment& A, const Moment& B) { return A.X < B.X; });
			double Gap = 460, X = 0;
			for (size_t K = 1; K < Moments.size(); ++K)
			{
				const double G = Moments[K].X - Moments[K - 1].X;
				if (G > Gap) { Gap = G; X = Moments[K - 1].X + G * Random(0.42, 0.58); }
			}
			if (X <= 0) break;
			Moments.push_back({bGate ? Scene::Gate : Scene::Boulders, X, bGate ? 0 : Random() < 0.5 ? -1 : 1});
			bGate = !bGate;
		}
		std::sort(Moments.begin(), Moments.end(), [](const Moment& A, const Moment& B) { return A.X < B.X; });

		// Nobody sees a cliff on a side that falls far below the course.
		for (Moment& M : Moments)
		{
			const auto Fall = [this, &M](int Side) { const double Y = Slope::Center(M.X); return Slope::Height(M.X, Y) - Snow.At(M.X, Y + 100 * Side); };
			const int Better = Fall(-1) < Fall(1) ? -1 : 1;
			if ((M.Side == 0 && Fall(-Better) > 28) || (M.Side == -Better && Fall(-Better) > 14)) M.Side = Better;
		}
	}

	static double HeightOf(const Shape& Model)
	{
		double Top = 0;
		for (const Spot& S : Model.Shown) Top = std::max(Top, S.Z);
		return Top;
	}

	/** Height of the highest point above the course next to it. */
	static double AboveCourse(const Item& I)
	{
		const Turner Turn(I);
		double Top = -1e9;
		for (const Spot& S : I.Model->Shown)
		{
			const Vec P = Turn(S);
			Top = std::max(Top, I.Z + P.Z - Slope::Height(I.X + P.X, Slope::Center(I.X + P.X)));
		}
		return Top;
	}

	/** One cliff of about the given height in metres. Reduces the size until it finds a place, or returns null. */
	const Item* Raise(const Shape& Model, double X, double Side, double Distance, double Tall, Style How, double Above = 0)
	{
		// The rider sees only the part above the course. Where the land falls away, the cliff must be higher.
		const double Middle = Slope::Center(X), Drop = std::clamp(Slope::Height(X, Middle) - Snow.At(X, Middle + Side * (Distance + 12)), 0.0, 32.0);
		Tall += Drop;
		How.Tallest += Drop;
		for (double Size = 1; Size > 0.6; Size *= 0.85)
		{
			const double Scale = std::clamp(Tall * Size / (0.72 * HeightOf(Model)), 1.0, 6.4);
			const Fit F = FitCliff(Model, X, Side, Distance + 0.3 * Model.Radius * Scale, Scale, How);
			if (F.Part <= 0 || F.Tall < 0.5 * Tall || AboveCourse(F.Best) < Above || std::min(F.Tall, AboveCourse(F.Best)) > 42) continue;
			Items.push_back(F.Best);
			return &Items.back();
		}
		return nullptr;
	}

	/** Several cliffs that grow into each other: one summit, lower parts at its sides, broken rock below. */
	bool Massif(double X, double Side, double Distance, double Tall, int Parts, bool bWide)
	{
		static const char* const Summits[] = {"cliff_wall", "cliff_blocks", "cliff_wall", "cliff_long"};
		static const char* const Flanks[] = {"cliff_wall", "cliff_blocks", "cliff_tower", "cliff_wall", "cliff_ledge"};
		const Style Close{true, 0.36, 0.68, 0.035, 41};
		const Shape* Before = bWide ? &Find("cliff_long") : &Pick(Summits);
		const Item* Summit = Raise(*Before, X, Side, Distance, Tall, bWide ? Style{false, 0.36, 0.66, 0.035, 41} : Close, 0.45 * Tall);
		if (!Summit) return false;
		const Item Top = *Summit; // The list of items can move.
		const double Radius = Top.Model->Radius * Top.Scale, Out = std::abs(Off(Top.X, Top.Y)) - 0.3 * Radius;
		Foot(Top, Side);
		double Ends[2] = {0.62 * Radius, 0.62 * Radius};
		if (!bWide)
		{
			// The riders see the snow behind the outer end of the summit. A second cliff hides it.
			if (const Item* Cover = Raise(Find("cliff_wall"), Top.X - 0.15 * Radius, Side, Out + 0.7 * Radius, 0.75 * Tall, {true, 0.3, 0.6, 0.05, 41})) Foot(Item(*Cover), Side);
			--Parts;
		}
		for (int K = 1; K < Parts; ++K)
		{
			const int Way = K % 2;
			const Shape* Model = &Pick(Flanks);
			if (Model == Before) Model = Model->Radius < 9 ? &Find("cliff_wall") : &Find("cliff_blocks");
			Before = Model;
			const double Part = Tall * Random(0.42, 0.72) * std::pow(0.8, K / 2);
			const Item* Made = Raise(*Model, Top.X + (Way ? 1 : -1) * Ends[Way], Side, Out + Random(-6, 14), Part, Close);
			if (!Made) continue;
			const Item Flank = *Made;
			Ends[Way] += Flank.Model->Radius * Flank.Scale * Random(0.7, 1.0);
			Foot(Flank, Side);
		}
		return true;
	}

	/** Looks for a free place near X, first at the edge and then farther from the course. */
	void Try(double X, double Side, double Distance, double Tall, int Parts, bool bWide)
	{
		for (const double Out : {0.0, 14.0, 30.0})
		{
			for (const double Shift : {0.0, 22.0, -22.0, 44.0, -44.0, 66.0, -66.0, 88.0, -88.0, 115.0, -115.0})
			{
				if (Massif(X + Shift, Side, Distance + Out, Tall, Parts, bWide)) return;
			}
		}
		// Between narrow lanes and a deep valley there is sometimes only room for a smaller one.
		for (const double Part : {0.75, 0.55})
		{
			for (const double Shift : {0.0, 22.0, -22.0, 44.0, -44.0, 66.0, -66.0, 88.0, -88.0, 110.0, -110.0, 130.0, -130.0})
			{
				for (const double Out : {0.0, 6.0, 12.0}) if (Massif(X + Shift, Side, Distance + Out, Part * Tall, 2, false)) return;
			}
		}
	}

	void Show(const Moment& M)
	{
		const bool bTrees = Slope::Active().Props == Slope::Scenery::Trees;
		const double More = bTrees ? 1.15 : 1.0; // The trees hide the lowest part.
		for (const double Side : {-1.0, 1.0})
		{
			if (M.Side != 0 && M.Side != Side) continue;
			const double Edge = Slope::SideLimit(M.X, Side) + 6;
			switch (M.What)
			{
			case Scene::Gate:
			{
				const double Tall = Random(22, 34) * More, At = M.X + Random(-14, 14);
				Try(At, Side, Edge, Tall, 3, false);
				break;
			}
			case Scene::Wall:
				Try(M.X, Side, Edge + 4, Random(18, 27) * More, 4, true);
				break;
			case Scene::Skyline:
				Try(M.X, Side, Edge + 14, Random(30, 40) * More, M.Side == 0 ? 3 : 4, false);
				break;
			case Scene::Boulders:
				BoulderField(M.X, Side);
				break;
			}
		}
	}

	/** Large blocks that fell from the mountain: many near one line across the slope, fewer at the ends. */
	void BoulderField(double X, double Side)
	{
		const bool bRises = Snow.Tilt(X, Slope::Center(X) + 95 * Side).Y * Side > 0;
		const double Tall = Random(16, 23), Middle = X + Random(-20, 20);
		Try(Middle, Side, Slope::HalfWidth + (bRises ? 40 : 10), Tall, 2, false);
		for (int K = 0; K < 60; ++K)
		{
			const double Way = (Random() + Random() - 1) * 85, Across = Slope::HalfWidth + 5 + 50 * std::pow(Random(), 1.4);
			const double At = X + Way, Y = Slope::Center(At) + Side * Across;
			if (K < 14) AddRock(Class::Large, At, Y, Random(0.8, 1.9));
			else AddRock(Class::Middle, At, Y, Random(0.8, 2.0));
		}
	}

	// ---- Rocks

	bool AddRock(Class Kind, double X, double Y, double Size)
	{
		static const char* const Large[] = {"rock_dome", "rock_block", "rock_cluster", "rock_mossy_b", "rock_dome"};
		static const char* const Middle[] = {"rock_boulder_a", "rock_block", "rock_boulder_a", "rock_shard"};
		static const char* const Small[] = {"rock_shard", "rock_slab", "rock_slab"};
		Item I;
		I.Kind = Kind;
		I.Model = Kind == Class::Large ? &Pick(Large) : Kind == Class::Middle ? &Pick(Middle) : &Pick(Small);
		// Size 1 = a radius of 3.2 m, 1.5 m or 0.6 m.
		I.Scale = Size * (Kind == Class::Large ? 3.2 : Kind == Class::Middle ? 1.5 : 0.6) / I.Model->Radius;
		const double R = I.Scale * I.Model->Radius;
		Look(X, Y, R + 12);
		for (int Try = 0; Try < 5; ++Try)
		{
			I.X = X + Random(-1, 1) * Try;
			I.Y = Y + Random(-1, 1) * Try;
			if (std::abs(Off(I.X, I.Y)) > Reach || I.X < 15 || I.X > Slope::Active().Length() - 25 || HasScenery(I.X, I.Y, R * 0.8)) continue;
			const Slope::Point T = Snow.Tilt(I.X, I.Y, 2 + R);
			if (std::hypot(T.X, T.Y) > 1.5) continue; // It would fall down.
			I.Yaw = Random(0, 360);
			const double C = std::cos(I.Yaw * RiderSim::Rad), S = std::sin(I.Yaw * RiderSim::Rad), Lean = Random(0.35, 0.9);
			I.Pitch = std::atan(T.X * C + T.Y * S) / RiderSim::Rad * Lean + Random(-9, 9);
			I.Roll = -std::atan(-T.X * S + T.Y * C) / RiderSim::Rad * Lean + Random(-9, 9);
			double Tall = 0, Part = 0;
			if (!Settle(I, R * Random(0.02, 0.22), Tall, Part) || Tall < 0.25 * R) continue;
			Items.push_back(I);
			return true;
		}
		return false;
	}

	/** One large, some middle and many small rocks. Most of them lie below the large one. */
	void RockGroup(double X, double Side, double Distance, double Size)
	{
		const double Y = Slope::Center(X) + Side * Distance;
		const Slope::Point T = Snow.Tilt(X, Y, 6);
		const double Down = std::atan2(-T.Y, -T.X);
		if (!AddRock(Class::Large, X, Y, Size)) return;
		if (Random() < 0.35)
		{
			const double Second = Size * Random(0.5, 0.75), AtY = Y + Random(-6, 6) * Size, AtX = X + Random(-6, 6) * Size;
			AddRock(Class::Large, AtX, AtY, Second);
		}
		const auto Around = [&](Class Kind, double From, double To, double Scale)
		{
			const double A = Down + Random(-1, 1) * Random(0.4, 3.1), R = Size * (From + (To - From) * std::pow(Random(), 1.6));
			AddRock(Kind, X + R * std::cos(A), Y + R * std::sin(A), Scale);
		};
		const int Middles = 1 + static_cast<int>(Random(0, 3.4)), Smalls = 3 + static_cast<int>(Random(0, 8));
		for (int K = 0; K < Middles; ++K) Around(Class::Middle, 3.0, 10, Random(0.6, 1.3));
		for (int K = 0; K < Smalls; ++K) Around(Class::Small, 2.8, 15, Random(0.55, 1.45));
	}

	void Rocks()
	{
		const bool bRocky = Slope::Active().Props == Slope::Scenery::Rocks;
		for (const double Side : {-1.0, 1.0})
		{
			for (double X = Random(30, 90); X < Finish + 180; X += (bRocky ? Random(20, 60) : Random(22, 70)) + 70 * std::pow(Random(), 3))
			{
				const double Distance = Slope::HalfWidth + 7 + 75 * std::pow(Random(), 1.8);
				RockGroup(X, Side, Distance, Random(0.6, 1.15) + 0.8 * std::pow(Random(), 3));
			}
		}
	}

	/** Rocks of 2 to 6 m along the edge, where the rider feels the speed. More near the moments and on Hammer Ridge. */
	void EdgeRocks()
	{
		const double Many = Slope::Active().Props == Slope::Scenery::Rocks ? 1.45 : Slope::Active().Props == Slope::Scenery::Trees ? 0.65 : 1.15;
		for (const double Side : {-1.0, 1.0})
		{
			for (double X = Random(30, 60); X < Finish + 150; X += Random(9, 38) / (Many * (0.4 + Drama(X, Side))))
			{
				const double Across = Slope::HalfWidth + 4.5 + 15 * std::pow(Random(), 1.6), Y = Slope::Center(X) + Side * Across;
				const double Size = 0.7 + 1.35 * std::pow(Random(), 1.5); // A radius of 1 to 3 m.
				if (!AddRock(Class::Middle, X, Y, Size)) continue;
				const int Friends = static_cast<int>(Random(0, 3.2));
				for (int K = 0; K < Friends; ++K)
				{
					const double Small = Size * Random(0.35, 0.7), AtY = Y + Side * Random(-3, 6), AtX = X + Random(-7, 7);
					AddRock(Class::Middle, AtX, AtY, Small);
				}
			}
		}
	}

	// ---- Wood and trees

	/** Firs of all sizes along the edge of the forest. The groups are close to each other, with small openings. */
	void ForestEdge()
	{
		if (Slope::Active().Props != Slope::Scenery::Trees) return;
		std::vector<Vec> Feet;
		for (const double Side : {-1.0, 1.0})
		{
			for (double X = 20; X < Finish + 170; X += Random(2.5, 7))
			{
				// Soft openings along the edge.
				if (Slope::Patches(X / 34, 40 + 9 * Side) < 0.34) continue;
				const double Across = Slope::HalfWidth + 5 + 27 * std::pow(Random(), 1.4), Y = Slope::Center(X) + Side * Across;
				if (Woods(X, Y) < 0.22) continue;
				const double Pick = Random();
				Item I;
				I.Model = &Find(Pick < 0.5 ? "fir_tall" : "fir_mid");
				I.Kind = Class::Forest;
				I.X = X; I.Y = Y;
				I.Scale = (Pick < 0.5 ? 0.8 : 1.05) * Random(0.6, 1.3);
				I.Yaw = Random(0, 360);
				I.Pitch = Random(-2, 2);
				I.Roll = Random(-2, 2);
				const Slope::Point T = Snow.Tilt(X, Y, 2);
				if (std::hypot(T.X, T.Y) > 1.1 || HasScenery(X, Y, 1.5)) continue;
				bool bFree = true;
				for (size_t K = Feet.size(); K-- > 0 && bFree && Feet.size() - K < 12;) bFree = std::hypot(Feet[K].X - X, Feet[K].Y - Y) > 3.2;
				for (const Item& Other : Items)
				{
					if (!bFree) break;
					if (Other.Kind == Class::Forest) continue;
					bFree = std::hypot(Other.X - X, Other.Y - Y) > Other.Model->Radius * Other.Scale * (Other.Kind == Class::Cliff ? 0.55 : 0.9) + 1;
				}
				if (!bFree) continue;
				Look(X, Y, 14);
				double Tall = 0, Part = 0;
				if (!Settle(I, 0.15, Tall, Part)) continue;
				Items.push_back(I);
				Feet.push_back({X, Y, 0});
			}
		}
	}


	/** 0 to 1: how much forest grows at this place. High parts of the rocky courses have no trees. */
	double Woods(double X, double Y) const
	{
		const double F = CourseMesh::Forest(X, Y);
		switch (Slope::Active().Props)
		{
		case Slope::Scenery::Trees: return F;
		case Slope::Scenery::None: return F * 0.85;
		default: return F * (0.35 + 0.55 * std::clamp(X / Finish, 0.0, 1.0));
		}
	}

	void Lay(const char* Name, double X, double Y, double Scale)
	{
		Item I;
		I.Model = &Find(Name);
		I.Kind = Class::Wood;
		I.X = X; I.Y = Y;
		I.Scale = Scale;
		const bool bLog = I.Model->Hidden.size() == 1;
		const double R = I.Model->Radius * Scale;
		const Slope::Point T = Snow.Tilt(X, Y, 2);
		if (std::hypot(T.X, T.Y) > 0.85 || HasScenery(X, Y, bLog ? R * 0.8 : 1.0)) return;
		// Logs lie across the hill, more or less.
		I.Yaw = bLog ? std::atan2(T.Y, T.X) / RiderSim::Rad + 90 + Random(-40, 40) : Random(0, 360);
		const double C = std::cos(I.Yaw * RiderSim::Rad), S = std::sin(I.Yaw * RiderSim::Rad), Lean = bLog ? 1.0 : 0.7;
		I.Pitch = std::atan(T.X * C + T.Y * S) / RiderSim::Rad * Lean;
		I.Roll = -std::atan(-T.X * S + T.Y * C) / RiderSim::Rad * Lean;
		Look(X, Y, R + 8);
		double Tall = 0, Part = 0;
		if (!Settle(I, bLog ? Scale * Random(0.03, 0.12) : 0.03, Tall, Part) || Tall < 0.1 || Tall > 1.6 * Scale) return;
		Items.push_back(I);
	}

	void Wood()
	{
		const double Many = Slope::Active().Props == Slope::Scenery::Trees ? 1.0 : 0.35;
		for (const double Side : {-1.0, 1.0})
		{
			for (double X = Random(40, 120); X < Finish + 150; X += Random(16, 70) / Many)
			{
				const double D = Slope::HalfWidth + 5.5 + 26 * std::pow(Random(), 1.5), Y = Slope::Center(X) + Side * D;
				if (Woods(X, Y) < 0.33) continue;
				const double Kind = Random();
				Lay(Kind < 0.42 ? "stump_a" : Kind < 0.75 ? "log_fallen" : "log_straight", X, Y, Random(0.9, 1.5));
				if (Random() >= 0.4) continue;
				const double Scale = Random(0.8, 1.3), AtY = Y + Side * Random(0, 6), AtX = X + Random(-7, 7);
				Lay(Random() < 0.5 ? "stump_a" : "log_straight", AtX, AtY, Scale);
			}
		}
	}

	void YoungFirs()
	{
		const double Many = Slope::Active().Props == Slope::Scenery::Trees ? 1.0 : 0.5;
		for (const double Side : {-1.0, 1.0})
		{
			for (double X = Random(30, 90); X < Finish + 170; X += (Random(14, 45) + 60 * std::pow(Random(), 3)) / Many)
			{
				const double D = Slope::HalfWidth + 6 + 60 * std::pow(Random(), 1.7), Y = Slope::Center(X) + Side * D;
				if (Woods(X, Y) < 0.36) continue;
				const int Count = 2 + static_cast<int>(Random(0, 5));
				const double Wide = Random(3, 7);
				for (int K = 0; K < Count; ++K)
				{
					Item I;
					I.Model = &Find("fir_young");
					I.Kind = Class::Tree;
					I.X = X + Random(-1, 1) * Wide;
					I.Y = Y + Random(-1, 1) * Wide;
					I.Scale = 0.45 + 1.0 * std::pow(Random(), 1.3);
					I.Yaw = Random(0, 360);
					I.Pitch = Random(-3, 3);
					I.Roll = Random(-3, 3);
					const Slope::Point T = Snow.Tilt(I.X, I.Y, 2);
					if (std::hypot(T.X, T.Y) > 1.0 || HasScenery(I.X, I.Y, 0.6)) continue;
					bool bFree = true;
					for (const Item& Other : Items)
					{
						const double Space = Other.Kind == Class::Tree ? 0.8 * (Other.Scale + I.Scale) : Other.Model->Radius * Other.Scale * 0.8 + 0.5;
						bFree &= std::hypot(Other.X - I.X, Other.Y - I.Y) > Space;
					}
					if (!bFree) continue;
					Look(I.X, I.Y, 8);
					double Tall = 0, Part = 0;
					if (Settle(I, 0.1, Tall, Part)) Items.push_back(I);
				}
			}
		}
	}
};

/**
 * One scanned rock for each rock of the game (Slope::GetProp) on a rocky course. A rider crashes into these, so each one
 * stands exactly in the place of the simple rock and is wider than the crash circle (0.9 * Size) of RiderSim.h.
 */
inline std::vector<Item> CourseRocks()
{
	std::vector<Item> Items;
	const Slope::Course& C = Slope::Active();
	if (C.Props != Slope::Scenery::Rocks) return Items;
	const auto Find = [](std::string_view Name) -> const Shape*
	{
		for (const Shape& S : Shapes())
		{
			if (Name == S.Model) return &S;
		}
		return &Shapes().front();
	};
	const Shape* const Kinds[] = {Find("rock_dome"), Find("rock_block"), Find("rock_mossy_b")};
	const double Scales[] = {1.3, 1.35, 1.5};
	const int LastX = static_cast<int>(std::ceil(C.Length() / Slope::PropCell));
	const int LastY = static_cast<int>(std::ceil((Slope::HalfWidth + 60.0) / Slope::PropCell));
	for (int X = 0; X <= LastX; ++X)
	{
		for (int Y = -LastY; Y <= LastY; ++Y)
		{
			const Slope::Prop P = Slope::GetProp(X, Y);
			if (!P.bExists || std::abs(P.Y - Slope::Center(P.X)) > Slope::HalfWidth + 6.0) continue;
			const size_t Kind = static_cast<size_t>(std::abs(P.Turn) * 7.0) % 3;
			Item I;
			I.Model = Kinds[Kind];
			I.Kind = P.Size > 1.15 ? Class::Large : Class::Middle; // Small ones disappear earlier.
			I.X = P.X; I.Y = P.Y;
			I.Yaw = P.Turn;
			I.Scale = P.Size * Scales[Kind];
			const Turner Turn(I);
			I.Z = 1e9;
			for (const Spot& S : I.Model->Hidden)
			{
				const Vec Q = Turn(S);
				I.Z = std::min(I.Z, Slope::Height(I.X + Q.X, I.Y + Q.Y) - Q.Z);
			}
			Items.push_back(I);
		}
	}
	return Items;
}

inline std::vector<Item> Make()
{
	Builder B;
	B.Build();
	return B.Items;
}
}
