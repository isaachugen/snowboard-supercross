#pragma once

// Where the race venue stands: start house, finish area, nets, prints, lift, buildings and spectators.
// Plain C++ with no Unreal types, so Tests/venue.sh can examine it. Units: metres and degrees.
// Uses only the course functions Center, Height, GetProp, OnRoute, GetRail and Active. The same course always gives the same result.
// Solid things stay outside Slope::HalfWidth. Exceptions: the start house, the finish arch, rails, and the frames below a jump lip.

#include "Course.h"

#include <string_view>

namespace VenueLayout
{
namespace Slope = RiderSim::Slope;

/** One model. Pitch, Yaw and Roll have the Unreal directions: Yaw turns from X to Y, and a positive Roll lowers the Y side. */
struct Item
{
	const char* Model = "";
	double X = 0, Y = 0, Z = 0;
	double Pitch = 0, Yaw = 0, Roll = 0;
	double ScaleX = 1, ScaleY = 1, ScaleZ = 1;
};

constexpr double Margin = 2.0;                             // Free snow between the rideable part and the first solid thing.
constexpr double Line = Slope::HalfWidth + Margin;         // Nets and prints.
constexpr double LiftOff = Slope::HalfWidth + 11.0;        // The middle of the lift.
constexpr double LiftHigh = 11.4, LiftSide = 2.7;          // See lift_tower in Art/make_venue.py.
constexpr double StationHigh = 4.2;
constexpr double StartX = 12.0;                            // The start house is in front of the riders.

/** The closed way of the lift chairs: down the course on one side, around the last wheel, and up on the other side. */
struct ChairLoop
{
	std::vector<RiderSim::Vec> Points; // The cable. The last point joins the first one.
	std::vector<double> At;            // Metres from the start to each point, and the full length at the end.

	double Length() const { return At.empty() ? 0.0 : At.back(); }

	void Close()
	{
		At.assign(1, 0.0);
		for (size_t K = 0; K < Points.size(); ++K) At.push_back(At.back() + (Points[(K + 1) % Points.size()] - Points[K]).Size());
	}

	/** The grip of a chair S metres from the start. The front of the model, -X, looks forward. Hint = where the last search ended. */
	Item Chair(double S, size_t& Hint) const
	{
		Item I;
		I.Model = "lift_chair";
		if (Points.size() < 2) return I;
		S -= std::floor(S / Length()) * Length();
		if (Hint >= Points.size() || At[Hint] > S) Hint = 0;
		while (Hint + 1 < Points.size() && At[Hint + 1] <= S) ++Hint;
		const auto Middle = [this](size_t K) { const size_t N = Points.size(); return (Points[(K + 1) % N] - Points[K % N]) * (1 / std::max(At[K % N + 1] - At[K % N], 0.01)); };
		const double T = std::clamp((S - At[Hint]) / std::max(At[Hint + 1] - At[Hint], 0.01), 0.0, 1.0);
		const RiderSim::Vec P = Points[Hint] + (Points[(Hint + 1) % Points.size()] - Points[Hint]) * T;
		// Near the end of a piece the chair begins to turn to the next one.
		const RiderSim::Vec Way = Middle(Hint) * (1 - T) + Middle(Hint + 1) * T;
		I.X = P.X;
		I.Y = P.Y;
		I.Z = P.Z;
		I.Yaw = std::atan2(-Way.Y, -Way.X) / RiderSim::Rad;
		return I;
	}
};

constexpr double ChairSpace = 24.0;

class Builder
{
public:
	std::vector<Item> Items;
	ChairLoop Chairs;

	void Build()
	{
		Finish = Slope::Active().Finish;
		ChooseLiftSide();
		Gates();
		FinishArea();
		StartArea();
		Lift();
		Roadside();
		Ramps();
		Rails();
		Bends();
	}

private:
	struct Circle { double X, Y, R; };
	std::vector<Circle> Taken;
	double Finish = 0;
	double LiftWay = 1; // 1 = right, -1 = left.

	// ---- Helpers

	/** A fixed random number from 0 to 1. */
	static double Chance(int A, int B)
	{
		uint32_t H = static_cast<uint32_t>(A) * 73856093u ^ static_cast<uint32_t>(B) * 83492791u ^ static_cast<uint32_t>(Slope::Selected() + 1) * 2654435761u;
		H = (H ^ (H >> 15)) * 2246822519u;
		H = (H ^ (H >> 13)) * 3266489917u;
		return ((H ^ (H >> 16)) & 0xffffffu) / 16777216.0;
	}

	/** Direction of the course in degrees. */
	static double Heading(double X) { return std::atan2(Slope::Center(X + 8) - Slope::Center(X - 8), 16.0) / RiderSim::Rad; }

	/** Turns the front of a model to the course. Side: 1 = the model is right of the course, -1 = left. */
	static double FaceCourse(double X, double Side) { return Heading(X) + 90 * Side; }

	/** Steepness across and along the course, as height for each metre. */
	static double Steep(double X, double Y)
	{
		constexpr double E = 3.0;
		return std::hypot(Slope::Height(X + E, Y) - Slope::Height(X - E, Y), Slope::Height(X, Y + E) - Slope::Height(X, Y - E)) / (2 * E);
	}

	Item& Add(const char* Model, double X, double Y, double Z, double Yaw = 0, double Scale = 1)
	{
		Item I;
		I.Model = Model;
		I.X = X; I.Y = Y; I.Z = Z;
		I.Yaw = Yaw;
		I.ScaleX = I.ScaleY = I.ScaleZ = Scale;
		Items.push_back(I);
		return Items.back();
	}

	/** Puts a small model on the snow. It stays vertical. Not on a riding line and not in a tree. */
	void OnSnow(const char* Model, double X, double Y, double Yaw = 0, double Scale = 1)
	{
		const double Off = Y - Slope::Center(X);
		if (Slope::OnRoute(X, Off, 5.0) || Slope::NearTunnel(X, Off, 1.0) || HasScenery(X, Y, -0.8)) return;
		Add(Model, X, Y, Slope::Height(X, Y), Yaw, Scale);
	}

	/** A model that is Length long on its Y axis, from A (its -Y end) to B. Both ends touch the snow. */
	void Span(const char* Model, double AX, double AY, double BX, double BY, double Length)
	{
		const double DX = BX - AX, DY = BY - AY;
		const double ZA = Slope::Height(AX, AY), ZB = Slope::Height(BX, BY);
		const double Flat = std::hypot(DX, DY);
		// A hump between the ends must not hide the model, and a hollow must not leave a large hole below it.
		const double Middle = Slope::Height((AX + BX) / 2, (AY + BY) / 2);
		Item& I = Add(Model, (AX + BX) / 2, (AY + BY) / 2, (ZA + ZB) / 4 + Middle / 2);
		I.Yaw = std::atan2(-DX, DY) / RiderSim::Rad;
		I.Roll = -std::atan2(ZB - ZA, Flat) / RiderSim::Rad;
		I.ScaleY = std::hypot(Flat, ZB - ZA) / Length;
	}

	/** A model that is 10 m long on its X axis, from A to B. */
	void Between(const char* Model, const RiderSim::Vec& A, const RiderSim::Vec& B)
	{
		const RiderSim::Vec D = B - A;
		Item& I = Add(Model, A.X, A.Y, A.Z);
		I.Yaw = std::atan2(D.Y, D.X) / RiderSim::Rad;
		I.Pitch = std::atan2(D.Z, std::hypot(D.X, D.Y)) / RiderSim::Rad;
		I.ScaleX = D.Size() / 10;
	}

	/** Puts a model of the given length beside the course, parallel to it. Returns false where the snow is too steep. */
	bool Beside(const char* Model, double X, double Side, double Off, double Length, double MaxSteep)
	{
		const double Lean = std::cos(Heading(X) * RiderSim::Rad);
		const double X0 = X - Length / 2 * Lean, X1 = X + Length / 2 * Lean;
		const double Y0 = Slope::Center(X0) + Side * Off, Y1 = Slope::Center(X1) + Side * Off;
		if (Steep(X, (Y0 + Y1) / 2) > MaxSteep || !Free((X0 + X1) / 2, (Y0 + Y1) / 2, 0.5)) return false;
		for (double T = 0; T <= 1.001; T += 2.0 / Length)
		{
			if (HasScenery(X0 + (X1 - X0) * T, Y0 + (Y1 - Y0) * T, -0.5)) return false;
		}
		// Right of the course the Y axis of the model points uphill, so that its front looks to the course.
		if (Side > 0) Span(Model, X1, Y1, X0, Y0, Length); else Span(Model, X0, Y0, X1, Y1, Length);
		return true;
	}

	/** True if the circle is clear of the large models and of the ice tunnels. */
	bool Free(double X, double Y, double R) const
	{
		if (Slope::NearTunnel(X, Y - Slope::Center(X), R + 2)) return false;
		for (const Circle& C : Taken)
		{
			if (std::hypot(X - C.X, Y - C.Y) < R + C.R) return false;
		}
		return true;
	}

	/** True if the circle is outside the rideable part at each X that it covers. */
	static bool Outside(double X, double Y, double R)
	{
		for (int K = -4; K <= 4; ++K)
		{
			const double DX = R * K / 4.0;
			if (std::abs(Y - Slope::Center(X + DX)) < Slope::HalfWidth + Margin + std::sqrt(std::max(0.0, R * R - DX * DX))) return false;
		}
		return true;
	}

	/** True if a tree, rock or ice spire stands in the circle. */
	static bool HasScenery(double X, double Y, double R)
	{
		const auto Cell = [](double V) { return static_cast<int>(std::floor(V / Slope::PropCell)); };
		const double Wide = std::max(R, 0.0), Off = Y - Slope::Center(X);
		for (int I = Cell(X - Wide) - 1; I <= Cell(X + Wide) + 1; ++I)
		{
			for (int J = Cell(Off - Wide) - 1; J <= Cell(Off + Wide) + 1; ++J)
			{
				const Slope::Prop P = Slope::GetProp(I, J);
				if (P.bExists && std::hypot(P.X - X, P.Y - Y) < R + 1.5) return true;
			}
		}
		return false;
	}

	/** The ground plan of a large model. Front = from its front edge to its origin. Base = how far it goes into the snow. */
	struct Plan { const char* Model; double Wide, Deep, Front, Base; };

	static const Plan& PlanOf(const char* Model)
	{
		static const Plan Plans[] = {
			{"grandstand", 12.6, 5.0, 0.1, 7.5}, {"chalet_a", 12.0, 13.5, 2.5, 7.8}, {"chalet_b", 17.0, 16.0, 7.0, 7.5},
			{"light_tower", 2.4, 2.4, 1.2, 2.3}, {"scoreboard", 11.0, 5.0, 0.6, 5.0}, {"inflatable_arch", 13.0, 4.0, 2.0, 2.6},
			{"helicopter", 9.0, 10.5, 4.6, 1.6}, {"groomer", 5.6, 9.0, 4.1, 1.4}, {"trail_sign", 5.0, 1.6, 0.8, 1.2},
		};
		for (const Plan& P : Plans)
		{
			if (std::string_view(P.Model) == Model) return P;
		}
		return Plans[0];
	}

	/** Finds the best place for a large model near X and puts it there. Turn is added to the direction to the course. */
	bool Site(const char* Model, double X, double Side, double Turn = 0, double Scale = 1, double MaxOff = 40)
	{
		const Plan& P = PlanOf(Model);
		const double Wide = P.Wide * Scale, Deep = P.Deep * Scale, Base = P.Base * Scale;
		const double R = std::max(Wide, Deep) / 2 + 0.5;
		double Best = 1e9, BestX = 0, BestY = 0, BestZ = 0;
		for (int I = 0; I <= 16; ++I)
		{
			const double TryX = X + (I % 2 ? 1 : -1) * ((I + 1) / 2) * 5.0;
			const double Yaw = (FaceCourse(TryX, Side) + Turn) * RiderSim::Rad;
			for (double Off = Line + R; Off <= Line + R + MaxOff; Off += 4.0)
			{
				// The middle of the ground plan.
				const double MX = TryX, MY = Slope::Center(TryX) + Side * Off;
				if (!Outside(MX, MY, R) || !Free(MX, MY, R)) continue;
				double Low = 1e9, High = -1e9;
				for (int A = -1; A <= 1; ++A)
				{
					for (int B = -1; B <= 1; ++B)
					{
						const double U = A * Deep / 2, V = B * Wide / 2;
						const double Z = Slope::Height(MX + U * std::cos(Yaw) - V * std::sin(Yaw), MY + U * std::sin(Yaw) + V * std::cos(Yaw));
						Low = std::min(Low, Z);
						High = std::max(High, Z);
					}
				}
				// Part of the uphill side can be in the snow. The base must reach the lowest corner.
				// A mast has only one foot, so it goes down to that corner.
				const double Dug = Wide < 6 && Deep < 6 ? High - Low : std::min(2.2, 0.35 * (High - Low));
				if (High - Dug - Low > Base) continue;
				const double Cost = (High - Low) * 3 + (Off - Line - R) * 0.35 + std::abs(TryX - X) * 0.12 + (HasScenery(MX, MY, R) ? 30 : 0);
				if (Cost < Best)
				{
					Best = Cost;
					BestX = MX; BestY = MY; BestZ = High - Dug;
				}
			}
		}
		if (Best > 1e8) return false;
		const double Yaw = FaceCourse(BestX, Side) + Turn;
		const double Back = P.Front * Scale - Deep / 2;
		Add(Model, BestX + Back * std::cos(Yaw * RiderSim::Rad), BestY + Back * std::sin(Yaw * RiderSim::Rad), BestZ, Yaw, Scale);
		Taken.push_back({BestX, BestY, R});
		return true;
	}

	/** Spectators behind a fence of 16 m with its middle at X. Most of them stand at the open places of the fence. */
	void People(double X, double Side, double Full, int Key)
	{
		static const char* const Names[] = {"person_a", "person_b", "person_c", "person_d", "person_e", "person_f", "person_g", "person_h"};
		int Last = static_cast<int>(Chance(Key, 9) * 7.999);
		for (int K = 0; K < 14; ++K)
		{
			const int Pair = K / 2 - 3; // From -3 to 3, with 2 m between the pairs.
			const bool bOpen = Pair % 2 == 0;
			const double PX = X + 2.0 * Pair + (K % 2 ? 0.33 : -0.33) + 0.2 * (Chance(Key, 10 + K) - 0.5);
			Last = (Last + 1 + static_cast<int>(Chance(Key, 30 + K) * 6.999)) % 8; // Never two of the same person together.
			if (Chance(Key, 50 + K) > (bOpen ? 1.15 : 0.55) * Full) continue;
			const double Y = Slope::Center(PX) + Side * (Line + (bOpen ? 0.6 : 1.0) + 0.5 * Chance(Key, 20 + K) + (K % 2) * 0.4);
			if (Steep(PX, Y) > 1.1 || !Free(PX, Y, 0.5) || HasScenery(PX, Y, 0.0)) continue;
			Add(Names[Last], PX, Y, Slope::Height(PX, Y) - 0.03, FaceCourse(PX, Side) + 60 * (Chance(Key, 40 + K) - 0.5), 0.94 + 0.12 * Chance(Key, 60 + K));
		}
	}

	/** Prints beside the course, with people behind them. */
	void Fence(double From, int Count, double Side, double Full, int Key)
	{
		for (int K = 0; K < Count; ++K)
		{
			const double X = From + 14.8 * K;
			if (!Beside("banner_fence", X, Side, Line, 16.0, 1.3)) continue;
			People(X, Side, Full, Key * 97 + K * 7 + (Side > 0 ? 1000 : 0));
		}
	}

	// ---- Parts of the venue

	/** The lift goes on the side with the more even ground. */
	void ChooseLiftSide()
	{
		double Rough[2] = {0, 0};
		for (double X = 40; X < Finish - 100; X += 20)
		{
			for (const int S : {0, 1}) Rough[S] += Steep(X, Slope::Center(X) + (S ? LiftOff : -LiftOff));
		}
		LiftWay = Rough[1] <= Rough[0] ? 1 : -1;
	}

	void Gates()
	{
		// Riders start in a row that goes to the right, so the house moves a little to the right.
		const double HouseY = Slope::Center(StartX) + 3.0;
		Add("start_house", StartX, HouseY, Slope::Height(StartX, HouseY));

		const double Middle = Slope::Center(Finish);
		// Each foot is a wide block with a snow heap. Its lowest corner decides, so that no foot floats. The other foot goes deeper.
		double Low = 1e9;
		for (const double Foot : {-33.2, 33.2})
		{
			for (const double A : {-1.6, 0.0, 1.6})
			{
				for (const double B : {-1.6, 0.0, 1.6}) Low = std::min(Low, Slope::Height(Finish + A, Middle + Foot + B));
			}
		}
		const double Z = Low + 0.1;
		Add("finish_arch", Finish, Middle, Z);
	}

	void FinishArea()
	{
		for (const double Side : {-1.0, 1.0})
		{
			const int Key = Side > 0 ? 1 : 0;
			// Stands before the line, so that they look at the last jump and the finish.
			for (int K = 0; K < 5; ++K) Site("grandstand", Finish - 67 + 14.5 * K, Side, 0, 1, 6);
			Site("light_tower", Finish - 80, Side, 0, 1.25, 12);
			Site("light_tower", Finish + 8, Side, 0, 1.25, 12);
			// Clothing of the finish: prints and flags on the way to the line, and around the end area.
			Fence(Finish - 90, 11, Side, 0.75, 700 + Key);
			for (int K = 0; K < 8; ++K)
			{
				static const char* const Flags[] = {"flag_a", "flag_b", "flag_c"};
				const double X = Finish - 63 + 14.8 * K;
				OnSnow(Flags[(K + Key) % 3], X, Slope::Center(X) + Side * (Line - 0.6), FaceCourse(X, Side), 1.15);
			}
			// Two lines of soft flags show the way to the arch.
			for (int K = 0; K < 9; ++K)
			{
				const double X = Finish - 4 - 11 * K;
				OnSnow(K % 2 ? "flag_a" : Side > 0 ? "flag_c" : "flag_b", X, Slope::Center(X) + Side * (39 + 2.6 * K), Heading(X) - Side * 25, 1.2);
			}
			for (int K = 0; K < 4; ++K) Beside("crash_pad", Finish + 78 + 7 * K, Side, Line, 6.0, 1.3);
		}
		// Large models on both sides. The front turns a little to the riders that arrive. The ground is most even near 90 m.
		Site("scoreboard", Finish + 26, 1, -40, 1.35, 20);
		Site("chalet_a", Finish + 78, 1, -30);
		Site("chalet_b", Finish + 72, -1, 30);
		Site("chalet_a", Finish + 108, -1, 20, 0.9);
		if (Site("helicopter", Finish + 105, 1, -25, 1, 45))
		{
			// The rotors turn. Their places in the helicopter are in Art/make_venue.py.
			const Item Body = Items.back();
			const double C = std::cos(Body.Yaw * RiderSim::Rad), S = std::sin(Body.Yaw * RiderSim::Rad);
			Add("helicopter_rotor", Body.X + 0.15 * C, Body.Y + 0.15 * S, Body.Z + 3.15, Body.Yaw);
			Add("helicopter_tail", Body.X + 6.75 * C - 0.16 * S, Body.Y + 6.75 * S + 0.16 * C, Body.Z + 2.55, Body.Yaw).Roll = 90;
		}
		Site("groomer", Finish + 135, 1, -60);
		Site("trail_sign", Finish + 44, 1, -20, 1, 10);
	}

	void StartArea()
	{
		for (const double Side : {-1.0, 1.0})
		{
			Site("light_tower", 32, Side, 0, 1.1, 10);
			Fence(44, 3, Side, 0.7, 800);
			// Flags on the way out of the house. Flexible, and near the edge of the snow road.
			for (int K = 0; K < 3; ++K)
			{
				const double X = 24 + 16 * K, Y = Slope::Center(X) + Side * 31.0;
				OnSnow(K % 2 ? "flag_b" : "flag_a", X, Y, Heading(X) - Side * 25);
			}
		}
		Site("trail_sign", 26, -LiftWay, -20, 1, 10);
		Site("inflatable_arch", 62, -LiftWay, 90 * LiftWay, 1, 20);
		Site("chalet_b", 80, -LiftWay, 15);
	}

	struct Support { double X, Y, Top, Turn; bool bStation; };

	static Support MakeSupport(double X, double Way, bool bStation, double Raise = 0)
	{
		const double Y = Slope::Center(X) + Way * LiftOff;
		// Where the ground is steep across the lift, the uphill chairs need more height. The foot of a tower is 4 m deep.
		const double Up = std::max(Slope::Height(X, Y - LiftSide), Slope::Height(X, Y + LiftSide)) - Slope::Height(X, Y);
		if (!bStation) Raise = std::min(3.4, Raise + std::max(0.0, Up - 1));
		return {X, Y, Slope::Height(X, Y) + Raise + (bStation ? StationHigh : LiftHigh), Heading(X), bStation};
	}

	/** The nearest place on the lift line with no tree. */
	static double TowerX(double X, double Way)
	{
		for (const double Move : {0.0, 3.0, -3.0, 6.0, -6.0, 9.0, -9.0})
		{
			if (!HasScenery(X + Move, Slope::Center(X + Move) + Way * LiftOff, 1.2)) return X + Move;
		}
		return X;
	}

	/** The smallest space between the cable and the snow, in metres. */
	static double Space(const Support& A, const Support& B)
	{
		double Least = 1e9;
		for (int K = 1; K < 12; ++K)
		{
			// Near a station the chairs may be low.
			const double Extra = (A.bStation ? std::max(0.0, 7 - 20 * K / 12.0) : 0) + (B.bStation ? std::max(0.0, 7 - 20 * (12 - K) / 12.0) : 0);
			for (const double Side : {-LiftSide, LiftSide})
			{
				const RiderSim::Vec P = Cable(A, B, K / 12.0, Side);
				Least = std::min(Least, P.Z - Slope::Height(P.X, P.Y) + Extra);
			}
		}
		return Least;
	}

	/** A point on the cable. T = 0 to 1, Side = metres from the middle of the lift. The cable hangs down in the middle. */
	static RiderSim::Vec Cable(const Support& A, const Support& B, double T, double Side)
	{
		const double Length = std::hypot(B.X - A.X, B.Y - A.Y);
		const double Turn = (A.Turn * (1 - T) + B.Turn * T) * RiderSim::Rad;
		return {A.X + (B.X - A.X) * T - Side * std::sin(Turn), A.Y + (B.Y - A.Y) * T + Side * std::cos(Turn),
			A.Top + (B.Top - A.Top) * T - 0.09 * Length * T * (1 - T)};
	}

	void Lift()
	{
		const double First = 26, Last = Finish - 130;
		if (Last - First < 200) return;
		std::vector<Support> Towers{MakeSupport(First, LiftWay, true)};
		const int Count = std::max(2, static_cast<int>(std::round((Last - First - 50) / 95)));
		for (int K = 0; K <= Count; ++K) Towers.push_back(MakeSupport(TowerX(First + 25 + (Last - First - 50) * K / Count, LiftWay), LiftWay, false));
		Towers.push_back(MakeSupport(Last, LiftWay, true));
		// Where a hill comes too near to the cable, add a tower in the middle.
		for (int Pass = 0; Pass < 3; ++Pass)
		{
			for (size_t K = 0; K + 1 < Towers.size(); ++K)
			{
				if (Towers[K + 1].X - Towers[K].X > 24 && Space(Towers[K], Towers[K + 1]) < 5.0)
				{
					Towers.insert(Towers.begin() + static_cast<std::ptrdiff_t>(K) + 1, MakeSupport(TowerX((Towers[K].X + Towers[K + 1].X) / 2, LiftWay), LiftWay, false, 2.0));
					++K;
				}
			}
		}
		for (size_t K = 0; K < Towers.size(); ++K)
		{
			const Support& S = Towers[K];
			Add(S.bStation ? "lift_station" : "lift_tower", S.X, S.Y, S.Top - (S.bStation ? StationHigh : LiftHigh), S.Turn);
			Taken.push_back({S.X, S.Y, S.bStation ? 7.5 : 2.0});
			if (K + 1 == Towers.size()) break;
			const Support& E = Towers[K + 1];
			const double Length = std::hypot(E.X - S.X, E.Y - S.Y);
			const int Parts = std::max(1, static_cast<int>(std::ceil(std::hypot(Length, E.Top - S.Top) / 16)));
			for (const int Way : {0, 1})
			{
				const double Side = Way ? LiftSide : -LiftSide;
				for (int P = 0; P < Parts; ++P)
				{
					Between("lift_cable", Cable(S, E, static_cast<double>(P) / Parts, Side), Cable(S, E, (P + 1.0) / Parts, Side));
				}
			}
		}
		// The way of the chairs. A half circle joins both sides at the wheel of each station.
		constexpr int Fine = 8;
		const auto Wheel = [this](const Support& S, double From)
		{
			for (int P = 1; P < 6; ++P)
			{
				const double A = (S.Turn + From + 30.0 * P) * RiderSim::Rad;
				Chairs.Points.push_back({S.X + LiftSide * std::cos(A), S.Y + LiftSide * std::sin(A), S.Top});
			}
		};
		for (size_t K = 0; K + 1 < Towers.size(); ++K)
		{
			for (int P = 0; P < Fine; ++P) Chairs.Points.push_back(Cable(Towers[K], Towers[K + 1], static_cast<double>(P) / Fine, -LiftSide));
		}
		Chairs.Points.push_back(Cable(Towers.back(), Towers.back(), 0, -LiftSide));
		Wheel(Towers.back(), -90);
		for (size_t K = Towers.size() - 1; K > 0; --K)
		{
			for (int P = Fine; P > 0; --P) Chairs.Points.push_back(Cable(Towers[K - 1], Towers[K], static_cast<double>(P) / Fine, LiftSide));
		}
		Chairs.Points.push_back(Cable(Towers[0], Towers[0], 0, LiftSide));
		Wheel(Towers[0], 90);
		Chairs.Close();
		const int Number = static_cast<int>(Chairs.Length() / ChairSpace);
		size_t Hint = 0;
		for (int K = 0; K < Number; ++K) Items.push_back(Chairs.Chair(Chairs.Length() * K / Number, Hint));
	}

	void Ramps()
	{
		int Index = 0;
		for (const Slope::Ramp& R : Slope::Active().Ramps)
		{
			const double LipX = R.Lip(), MiddleY = Slope::RampY(R);
			// Frame pieces of 4 x 4 m in front of the ice wall. The wall goes 3 m back from the lip to the foot.
			const char* const Frame = Index % 2 ? "jump_frame_steel" : "jump_frame_wood";
			const int Columns = std::max(1, static_cast<int>(2 * R.HalfWidth / 4));
			for (int C = 0; C < Columns; ++C)
			{
				const double Y = MiddleY + (C - (Columns - 1) / 2.0) * 4.0;
				const double Top = Slope::Height(LipX - 0.01, Y) - 0.9;
				const double Tall = Top - Slope::BaseHeight(LipX - 3, Y);
				const double Long = std::hypot(Tall, 3.0);
				for (int Row = 0; Row * 4.0 < Long - 0.8; ++Row)
				{
					Item& I = Add(Frame, LipX + 0.85 - 3 / Long * 4.0 * Row, Y, Top - Tall / Long * 4.0 * Row);
					I.Pitch = -std::atan2(3.0, Tall) / RiderSim::Rad;
				}
			}
			// Flags show the way to the ramp. They are soft, so they can stand near the route.
			for (const double Side : {-1.0, 1.0})
			{
				const double Wide = R.HalfWidth + Slope::RampFade + 2.5;
				const double Y = MiddleY + Side * Wide;
				if (std::abs(Y - Slope::Center(R.X)) < Slope::HalfWidth - 4) OnSnow(Index % 3 == 0 ? "flag_a" : Index % 3 == 1 ? "flag_b" : "flag_c", R.X, Slope::Center(R.X) + R.Y + Side * Wide, FaceCourse(R.X, Side));
			}
			// Spectators where the riders land.
			if (LipX < Finish - 130 && R.X > 90)
			{
				if (Index % 2 == 0) Site("light_tower", LipX + 34, -LiftWay, 0, 1.1, 10);
				Fence(LipX + 8, 3, Index % 2 ? 1 : -1, 0.8, Index);
				Fence(LipX + 22, 1, Index % 2 ? -1 : 1, 0.5, Index + 50);
			}
			++Index;
		}
	}

	void Rails()
	{
		static const char* const Skins[] = {"rail_metal", "box_wood", "log_rail"};
		int Index = 0;
		for (const Slope::Rail& R : Slope::Active().Rails)
		{
			Slope::RailLine L = Slope::GetRail(R);
			L.A.Z -= 0.02;
			L.B.Z -= 0.02;
			const RiderSim::Vec Way = L.B - L.A;
			const int Parts = std::max(1, static_cast<int>(std::round(Way.Size() / 10)));
			for (int P = 0; P < Parts; ++P) Between(Skins[Index % 3], L.A + Way * (static_cast<double>(P) / Parts), L.A + Way * ((P + 1.0) / Parts));
			++Index;
		}
	}

	/** Nets on the outer side of a bend, and small poles at the inner side. */
	void Bends()
	{
		constexpr double Reach = 40;
		int Run = 0;
		for (double X = 100; X < Finish - 75; X += 10)
		{
			const double Bend = Slope::Center(X + Reach) - 2 * Slope::Center(X) + Slope::Center(X - Reach);
			if (std::abs(Bend) < 0.55) { Run = 0; continue; }
			const double Outer = Bend > 0 ? -1 : 1;
			// Seven pieces of net, then a space with pads and a flag.
			const int Part = Run++ % 9;
			if (Part < 7)
			{
				if (Free(X, Slope::Center(X) + Outer * Line, 5.0)) NetAt(X, Outer);
			}
			else if (Part == 7) Beside("crash_pad", X, Outer, Line, 6.0, 1.6);
			else if (Steep(X, Slope::Center(X) + Outer * Line) < 1.3) OnSnow("flag_b", X, Slope::Center(X) + Outer * Line, FaceCourse(X, Outer));
		}
		// Flexible poles between the blue ones of ACourseProps.
		const double Edge = std::max(Slope::Active().Edge, 33.0);
		for (double X = 90; X < Finish - 60; X += 60)
		{
			for (const double Side : {-1.0, 1.0}) OnSnow("marker_pole", X, Slope::Center(X) + Side * Edge, Heading(X) + (Side > 0 ? 180 : 0));
		}
		for (double X = 75; X < Finish; X += 30)
		{
			for (const double Side : {-1.0, 1.0})
			{
				const double Y = Slope::Center(X) + Side * (Line - 0.8);
				if (Steep(X, Y) < 1.6) OnSnow("marker_disc", X, Y, Heading(X));
			}
		}
	}

	void NetAt(double X, double Side)
	{
		// A net has the place of a print fence if both want it.
		for (const Item& I : Items)
		{
			if (I.Model[0] == 'b' && I.Model[1] == 'a' && std::hypot(I.X - X, I.Y - Slope::Center(X) - Side * Line) < 12.8) return;
		}
		Beside("net_10m", X, Side, Line, 10.0, 1.6);
	}

	/** Single things along the way, so that no part of the course is empty. */
	void Roadside()
	{
		int Index = 0;
		for (double X = 330; X < Finish - 200; X += 430, ++Index)
		{
			const double Side = -LiftWay;
			switch (Index % 4)
			{
			case 0: Site("groomer", X, Side, 70, 1, 24); break;
			case 1: Site("chalet_a", X, Side, 25); break;
			case 2: Site("trail_sign", X, Side, 25, 1.2, 14); break;
			default: Site("chalet_b", X, Side, 20, 0.9); break;
			}
		}
	}
};

/** All places. Loop gets the way of the lift chairs. The chairs in the list are at time 0. */
inline std::vector<Item> Make(ChairLoop* Loop = nullptr)
{
	Builder B;
	B.Build();
	if (Loop) *Loop = B.Chairs;
	return B.Items;
}
}
