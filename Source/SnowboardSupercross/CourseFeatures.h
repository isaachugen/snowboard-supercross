#pragma once

// Long grind lines (old mine railways, fallen trunks, wrecks) and large solid things (old trees, carts, wrecks).
// Course.h includes this file at its end. Plain C++ with no Unreal types. Units: metres. Y counts from the centre line in a plan.
// FeatureLayout.h chooses the models for the same places, and RiderSim.h moves the rider on the lines and against the solids.
//
// To change a place, change AddFeatures(): one line of data for each thing. X = metres from the start. A side counts from a
// strand (0 = left, 1 = middle, 2 = right, 0.5 = on the rib between left and middle), so all things follow the lanes.
// BadPlace() and FreeWidth() have the rules for a place. Tests/features.sh examines them.

#include "Course.h"

#include <random>

namespace RiderSim
{
namespace Slope
{
	/** A line that is ready to ride. The points have a distance of about 4 m, so a railway follows curves and heights. */
	struct GrindLine
	{
		Grind Kind = Grind::Mine;
		std::vector<Vec> P;     // X always grows.
		std::vector<Vec> Way;   // Direction at each point.
		double Gauge = 0;       // More than 0: two rails with this distance. The rider uses the nearer one.

		double X0() const { return P.front().X; }
		double X1() const { return P.back().X; }

		size_t Piece(double X) const
		{
			size_t Low = 0, High = P.size() - 1;
			while (High - Low > 1)
			{
				const size_t Half = (Low + High) / 2;
				(P[Half].X <= X ? Low : High) = Half;
			}
			return Low;
		}

		/** The point of the line at X. Side: -1 or 1 = the left or right rail, 0 = the middle. */
		Vec At(double X, double Side = 0) const
		{
			const size_t I = Piece(X);
			Vec Out = P[I] + (P[I + 1] - P[I]) * ((X - P[I].X) / (P[I + 1].X - P[I].X));
			if (Gauge > 0 && Side != 0)
			{
				const Vec W = Direction(X);
				Out.Y += Side * Gauge / 2 * std::hypot(W.X, W.Y) / W.X; // Across the track, but at the same X.
			}
			return Out;
		}

		/** Changes softly from piece to piece, so that the speed has no corner. */
		Vec Direction(double X) const
		{
			const size_t I = Piece(X);
			const double T = std::clamp((X - P[I].X) / (P[I + 1].X - P[I].X), 0.0, 1.0);
			return (Way[I] * (1 - T) + Way[I + 1] * T).Unit();
		}
	};

	/** A solid wall between two points, with round ends. The Z values are its top. */
	struct Solid
	{
		Vec A, B;
		double R = 1;        // With the space for the board.
		double Deep = 100;   // From the top down. A rider can pass below a high part.
		bool bSoft = false;  // Slow contact pushes the rider away, like the side of a rail. False = each contact is a crash, like a tree.
	};

	struct FeatureSet
	{
		std::vector<GrindLine> Lines;
		std::vector<Solid> Solids; // In the order of their first X.
		double Reach = 0;          // The longest solid along X.
	};

	constexpr double MineGauge = 0.76;   // Middle to middle of the rail heads. Art/make_features.py has the same numbers.
	constexpr double PieceLength = 4.0;
	constexpr double BentFrom = 1.3;     // A trestle carries the track where it is this high above the snow.
	constexpr double OpenFrom = 3.6;     // From this height a rider can go through below the track.
	constexpr double PortalHalf = 2.2;   // From the middle of the track to a post of the timber gate at the start.

	/** A smooth curve through the points of a plan. Get reads one value of a point. */
	template <typename Reader>
	double PlanCurve(const LinePlan& L, double X, Reader Get)
	{
		const std::vector<LinePoint>& Q = L.Points;
		size_t I = 0;
		while (I + 2 < Q.size() && X > Q[I + 1].X) ++I;
		const auto Lean = [&Q, &Get](size_t K) {
			const size_t A = K > 0 ? K - 1 : 0, B = std::min(K + 1, Q.size() - 1);
			return (Get(Q[B]) - Get(Q[A])) / (Q[B].X - Q[A].X);
		};
		const double Long = Q[I + 1].X - Q[I].X, T = std::clamp((X - Q[I].X) / Long, 0.0, 1.0), U = 1 - T;
		return U * U * (1 + 2 * T) * Get(Q[I]) + T * U * U * Long * Lean(I) + T * T * (3 - 2 * T) * Get(Q[I + 1]) - T * T * U * Long * Lean(I + 1);
	}

	inline double PlanOff(const LinePlan& L, double X) { return PlanCurve(L, X, [](const LinePoint& P) { return P.Y; }); }

	/** Radius that a thing needs around its middle. */
	inline double MarkReach(const Landmark& M)
	{
		const std::string_view Name = M.Model;
		return M.Scale * (Name.substr(0, 8) == "big_tree" ? 2.6 : Name == "hollow_log" ? 8.0 : Name == "mine_cart" || Name == "wreck_cabin" ? 2.2 : 4.0);
	}

	/** True if a tree, rock or pole at this place would stand in a feature, or on the way to it or from it. */
	inline bool OnFeature(const Course& C, double X, double Off, double Free = 4.0)
	{
		for (const LinePlan& L : C.Lines)
		{
			const double X0 = L.Points.front().X, X1 = L.Points.back().X;
			if (X < X0 - 30 || X > X1 + 60) continue;
			// Straight on before the start and after the end.
			const double In = std::clamp(X, X0 + 0.5, X1 - 0.5), Lean = X == In ? 0 : PlanOff(L, In + 0.5) - PlanOff(L, In - 0.5);
			if (std::abs(Off - PlanOff(L, In) - Lean * (X - In)) < Free) return true;
		}
		for (const Landmark& M : C.Marks)
		{
			if (std::abs(X - M.X) < 12 && std::hypot(X - M.X, Off - M.Y) < MarkReach(M) + Free - 3) return true;
		}
		return false;
	}

	inline GrindLine MakeLine(const LinePlan& L)
	{
		GrindLine Out;
		Out.Kind = L.Kind;
		Out.Gauge = L.Kind == Grind::Mine ? MineGauge : 0;
		const double X0 = L.Points.front().X, X1 = L.Points.back().X;
		if (L.Kind != Grind::Mine)
		{
			// A wreck or a trunk is one stiff thing. Its line goes from the first to the last point.
			for (const LinePoint& Q : L.Points)
			{
				const double Y = Center(Q.X) + Q.Y;
				Out.P.push_back({Q.X, Y, Height(Q.X, Y) + Q.Lift});
			}
			Out.P = {Out.P.front(), (Out.P.front() + Out.P.back()) * 0.5, Out.P.back()};
		}
		else
		{
			// Heights: the plan gives the space above the snow only at its points. Between them the track is smooth and the snow is not.
			std::vector<LinePoint> Tops = L.Points;
			for (LinePoint& Q : Tops) Q.Lift += Height(Q.X, Center(Q.X) + Q.Y);
			const LinePlan High{L.Kind, Tops, L.Kick};
			const int Pieces = static_cast<int>(std::lround((X1 - X0) / PieceLength));
			std::vector<double> Kicks;
			for (int I = 0; I <= Pieces; ++I)
			{
				const double X = X0 + (X1 - X0) * I / Pieces, Y = Center(X) + PlanOff(L, X);
				// The end of the track is bent up and throws the rider into the air.
				const double Bent = std::max(0.0, 1 - (X1 - X) / 20);
				Out.P.push_back({X, Y, PlanCurve(High, X, [](const LinePoint& Q) { return Q.Lift; })});
				Kicks.push_back(L.Kick * Bent * Bent);
			}
			// Soft changes of the height, as a train needs.
			for (int Pass = 0; Pass < 14; ++Pass)
			{
				double Last = Out.P[0].Z;
				for (size_t I = 1; I + 1 < Out.P.size(); ++I)
				{
					const double Z = Out.P[I].Z;
					Out.P[I].Z = (Last + 2 * Z + Out.P[I + 1].Z) / 4;
					Last = Z;
				}
			}
			for (size_t I = 0; I < Out.P.size(); ++I) Out.P[I].Z += Kicks[I];
			// No snow above the rails: lift the track there, and make the change soft.
			// On the side of a rib, the snow is higher at one end of the sleepers.
			constexpr double Least = 0.3;
			const auto Ground = [](const Vec& A) { return std::max({Height(A.X, A.Y), Height(A.X, A.Y - 0.6), Height(A.X, A.Y + 0.6)}); };
			for (int Pass = 0; Pass < 12; ++Pass)
			{
				std::vector<double> Up(Out.P.size(), 0.0);
				bool bGood = true;
				for (size_t I = 0; I < Out.P.size(); ++I)
				{
					double Need = Ground(Out.P[I]) + Least - Out.P[I].Z;
					if (I + 1 < Out.P.size())
					{
						const Vec M = (Out.P[I] + Out.P[I + 1]) * 0.5;
						Need = std::max(Need, Ground(M) + Least - M.Z);
					}
					if (Need <= 1e-3) continue;
					bGood = false;
					for (size_t K = 0; K < Up.size(); ++K)
					{
						const double Away = std::abs(static_cast<double>(K) - static_cast<double>(I) - 0.5) / 6;
						if (Away < 1) Up[K] = std::max(Up[K], 1.15 * Need * (1 - Smooth(Away)));
					}
				}
				if (bGood) break;
				for (size_t K = 0; K < Up.size(); ++K) Out.P[K].Z += Up[K];
			}
		}
		for (size_t I = 0; I < Out.P.size(); ++I)
		{
			Out.Way.push_back((Out.P[std::min(I + 1, Out.P.size() - 1)] - Out.P[I > 0 ? I - 1 : 0]).Unit());
		}
		return Out;
	}

	/** One support of a trestle: its place, the direction of the track, and the height of the rails above the snow. */
	struct Bent { Vec Top; double Yaw, High; };

	inline std::vector<Bent> Bents(const GrindLine& L)
	{
		std::vector<Bent> Out;
		if (L.Kind != Grind::Mine) return Out;
		for (size_t I = 0; I < L.P.size(); ++I)
		{
			const double High = L.P[I].Z - Height(L.P[I].X, L.P[I].Y);
			if (High > BentFrom) Out.push_back({L.P[I], std::atan2(L.Way[I].Y, L.Way[I].X) / Rad, High});
		}
		return Out;
	}

	/** The middle of the timber gate at the start of a railway. It stands a little away from the middle of the lane. */
	inline Vec GateAt(const Course& C, const GrindLine& L)
	{
		const Vec P = L.P[0];
		if (!C.Lanes) return P;
		const double Off = P.Y - Center(P.X), Out = Off >= NearStrand(*C.Lanes, P.X, Off) ? 0.7 : -0.7;
		return {P.X, P.Y + Out, P.Z};
	}

	/** Half of the width of a trestle at the snow. The legs stand wider below. */
	inline double BentHalf(double High) { return 0.75 + 0.17 * High; }

	/** Widths of the grindable bodies, from the first to the last point, and how far they go down. */
	struct BodyShape { double R0, R1, Deep; };
	inline BodyShape BodyOf(Grind Kind)
	{
		return Kind == Grind::Trunk ? BodyShape{0.55, 1.35, 3.6} : Kind == Grind::Bus ? BodyShape{1.25, 1.25, 3.2} : BodyShape{0.75, 0.75, 1.9};
	}

	/** The solid parts of a thing that stands on the snow. Each part: two points in the axes of the model, radius, height. */
	struct MarkPart { double AX, AY, BX, BY, R, High; bool bSoft; };
	inline std::vector<MarkPart> PartsOf(std::string_view Model)
	{
		if (Model == "big_tree_a") return {{0, 0, 0, 0, 1.9, 42, false}};
		if (Model == "big_tree_b") return {{0, 0, 0, 0, 1.6, 34, false}};
		if (Model == "big_tree_c") return {{0, 0, 0, 0, 2.1, 30, false}};
		if (Model == "big_tree_d") return {{0, 0, 0, 0, 2.4, 45, false}};
		if (Model == "hollow_log") return {{-6.4, -1.95, 6.4, -1.95, 0.45, 3.4, true}, {-6.4, 1.95, 6.4, 1.95, 0.45, 3.4, true}};
		if (Model == "wreck_groomer") return {{-2.6, 0, 2.2, 0, 1.9, 2.2, false}};
		if (Model == "wreck_cabin") return {{-1.0, 0, 1.0, 0, 1.4, 2.0, false}};
		if (Model == "mine_cart") return {{-0.6, 0, 0.6, 0, 0.7, 1.4, false}};
		if (Model == "mine_siding") return {{-3.0, 0, 3.0, 0, 0.7, 1.9, false}};
		if (Model == "mine_hopper") return {{-2.2, -1.9, -2.2, 1.9, 0.6, 7, false}, {2.2, -1.9, 2.2, 1.9, 0.6, 7, false}};
		return {{0, 0, 0, 0, 1.0, 2.0, false}};
	}

	constexpr double FreeLane = 5.0; // A rider always has at least this width to go past a solid thing in a lane.

	/** As Center(), for a course that is not selected. */
	inline double CenterAt(const Course& C, double X)
	{
		return CenterOf(*C.Land, Spline((X - Terrain::X0) / Terrain::Cell, C.Land->Rows));
	}

	/** The rules for a solid circle, also for a part of a line. Returns the broken rule, or null for a good place. */
	inline const char* BadPlace(const Course& C, double X, double Off, double R)
	{
		if (X < 90 || X > C.Finish - 60) return "at the start or the finish";
		for (const Ramp& Q : C.Ramps)
		{
			const double Side = std::abs(CenterAt(C, X) + Off - CenterAt(C, Q.Lip()) - Q.Y) - R;
			if (X > Q.X - 25 && X < Q.Lip() + 6 && Side < Q.HalfWidth + 2) return "at a ramp";
			// The landing, as far as it is in a lane.
			if (X > Q.Lip() && X < Q.Lip() + 120 && Side < Q.HalfWidth + 3 && (!C.Lanes || LaneGap(*C.Lanes, X, Off) < R)) return "on a landing";
		}
		for (const Rail& Q : C.Rails)
		{
			const double Y = Q.Y0 + (Q.Y1 - Q.Y0) * std::clamp((X - Q.X0) / (Q.X1 - Q.X0), 0.0, 1.0);
			if (X > Q.X0 - 25 && X < Q.X1 + 25 && std::abs(Off - Y) < 2.5 + R) return "at a rail";
		}
		return nullptr;
	}

	/** Fills the stands with giant trees beside the lanes. The same data gives the same trees with each compiler. */
	inline void PlantStands(Course& C)
	{
		static const char* const Kinds[] = {"big_tree_a", "big_tree_b", "big_tree_c", "big_tree_d"};
		for (const Stand& S : C.Stands)
		{
			std::mt19937 Random(static_cast<uint32_t>(S.Seed));
			const auto Next = [&Random](double A, double B) { return A + (B - A) * (static_cast<double>(Random() >> 8) / 16777216.0); };
			const int Tries = static_cast<int>((S.X1 - S.X0) * 130 / (S.Space * S.Space) * 14);
			for (int K = 0; K < Tries; ++K)
			{
				const double X = Next(S.X0, S.X1), Off = Next(-65, 65), Turn = Next(0, 360), Scale = Next(0.86, 1.05);
				const char* Kind = Kinds[Random() >> 30];
				const double R = 2.4 * Scale + 0.4, Gap = LaneGap(*C.Lanes, X, Off);
				if (Gap < R + 0.3 || Gap > S.Deep || BadPlace(C, X, Off, R) || OnFeature(C, X, Off, R + 3.5)) continue;
				bool bFree = true;
				for (const Landmark& M : C.Marks) bFree = bFree && std::hypot(M.X - X, M.Y - Off) > (M.Model[0] == 'b' ? S.Space : MarkReach(M) + 5.5);
				if (bFree) C.Marks.push_back({Kind, X, Off, Turn, Scale});
			}
		}
	}

	inline FeatureSet MakeFeatures(const Course& C)
	{
		constexpr double Board = 0.35;
		FeatureSet Out;
		for (const LinePlan& Plan : C.Lines)
		{
			const GrindLine L = MakeLine(Plan);
			for (size_t I = 0; I + 1 < L.P.size(); ++I)
			{
				const Vec &A = L.P[I], &B = L.P[I + 1];
				if (L.Kind == Grind::Mine)
				{
					// A track that lies on the snow is no wall: the board goes over it.
					const double High = std::max(A.Z - Height(A.X, A.Y), B.Z - Height(B.X, B.Y));
					if (High < 0.6) continue;
					// A low trestle is one wall. Below a high one is space for a rider between the supports.
					const bool bWall = High < OpenFrom;
					Out.Solids.push_back({A, B, (bWall && High > BentFrom ? BentHalf(High) : MineGauge / 2 + 0.15) + Board, bWall ? 100 : 1.0, true});
					continue;
				}
				const BodyShape Body = BodyOf(L.Kind);
				const double T = (static_cast<double>(I) + 0.5) / static_cast<double>(L.P.size() - 1), R = Body.R0 + (Body.R1 - Body.R0) * T + Board;
				Vec From = A;
				if (I == 0)
				{
					// The rider gets on at the low end, in the first 4 m (see CatchRail), so that this part is no wall.
					From = A + (B - A) * std::min(0.95, (3.0 + R) / (B.X - A.X));
				}
				Out.Solids.push_back({From, B, R, Body.Deep, true});
				if (L.Kind == Grind::Plane && I == 0)
				{
					// The body lies below the wing and across it. The tail points to the left, as in the model.
					// So the place of an aeroplane is the left side of a lane.
					const Vec Out1{L.Way[1].Y, -L.Way[1].X, 0};
					Vec Nose = B - Out1 * 1.8, Tail = B + Out1 * 5.0;
					Nose.Z = Height(Nose.X, Nose.Y) + 1.3;
					Tail.Z = Height(Tail.X, Tail.Y) + 1.3;
					Out.Solids.push_back({Nose, Tail, 0.6 + Board, 100, false});
				}
			}
			for (const Bent& S : Bents(L))
			{
				if (S.High < OpenFrom - 0.3) continue;
				const double Half = BentHalf(S.High) - 0.2;
				const Vec Across{-std::sin(S.Yaw * Rad) * Half, std::cos(S.Yaw * Rad) * Half, -0.4};
				Out.Solids.push_back({S.Top + Across, S.Top + Vec{-Across.X, -Across.Y, -0.4}, 0.25 + Board, 100, false});
			}
			if (L.Kind == Grind::Mine)
			{
				const Vec Gate = GateAt(C, L);
				for (const double Side : {-1.0, 1.0})
				{
					const Vec Post{Gate.X - L.Way[0].Y * Side * PortalHalf, Gate.Y + L.Way[0].X * Side * PortalHalf, L.P[0].Z + 4.5};
					Out.Solids.push_back({Post, Post, 0.25 + Board, 100, false});
				}
			}
		}
		for (const Landmark& M : C.Marks)
		{
			const double Y = Center(M.X) + M.Y, Turn = (M.Turn + std::atan2(Center(M.X + 8) - Center(M.X - 8), 16.0) / Rad) * Rad;
			const double Cos = std::cos(Turn), Sin = std::sin(Turn);
			for (const MarkPart& S : PartsOf(M.Model))
			{
				Vec A{M.X + (S.AX * Cos - S.AY * Sin) * M.Scale, Y + (S.AX * Sin + S.AY * Cos) * M.Scale, 0};
				Vec B{M.X + (S.BX * Cos - S.BY * Sin) * M.Scale, Y + (S.BX * Sin + S.BY * Cos) * M.Scale, 0};
				A.Z = Height(A.X, A.Y) + S.High * M.Scale;
				B.Z = Height(B.X, B.Y) + S.High * M.Scale;
				Out.Solids.push_back({A, B, S.R * M.Scale + Board, 100, S.bSoft});
			}
		}
		for (Solid& S : Out.Solids)
		{
			if (S.A.X > S.B.X) std::swap(S.A, S.B);
			Out.Reach = std::max(Out.Reach, S.B.X - S.A.X + 2 * S.R);
		}
		std::stable_sort(Out.Solids.begin(), Out.Solids.end(), [](const Solid& A, const Solid& B) { return A.A.X - A.R < B.A.X - B.R; });
		for (const LinePlan& Plan : C.Lines) Out.Lines.push_back(MakeLine(Plan));
		return Out;
	}

	/** The lines and solids of the active course. The first call for a course makes them. Only for the game thread. */
	inline const FeatureSet& Features()
	{
		static std::vector<std::unique_ptr<FeatureSet>> Sets(All().size());
		std::unique_ptr<FeatureSet>& Now = Sets[static_cast<size_t>(Selected())];
		if (!Now) Now = std::make_unique<FeatureSet>(MakeFeatures(Active()));
		return *Now;
	}

	/** The widest free part of a lane at X: how much room a rider has beside the solid things. */
	inline double FreeWidth(const Course& C, const FeatureSet& F, int Strand, double X)
	{
		const double Middle = CenterAt(C, X) + StrandAt(*C.Lanes, Strand, X).Off, Half = LaneHalf(*C.Lanes, X);
		std::vector<std::pair<double, double>> Shut;
		for (const Solid& S : F.Solids)
		{
			if (X < S.A.X - S.R || X > S.B.X + S.R) continue;
			const double T = S.B.X - S.A.X > 0.01 ? std::clamp((X - S.A.X) / (S.B.X - S.A.X), 0.0, 1.0) : 0.5;
			const Vec M = S.A + (S.B - S.A) * T;
			if (M.Z - S.Deep > Height(M.X, M.Y) + 2.5) continue; // Room below it.
			const double Wide = S.R + (S.B.X - S.A.X < 2 * S.R ? std::abs(S.B.Y - S.A.Y) / 2 : 0);
			Shut.push_back({M.Y - Wide, M.Y + Wide});
		}
		std::sort(Shut.begin(), Shut.end());
		double From = Middle - Half, Best = 0;
		for (const auto& [Low, High] : Shut)
		{
			Best = std::max(Best, std::min(Low, Middle + Half) - From);
			From = std::max(From, High);
		}
		return std::max(Best, Middle + Half - From);
	}

	/** Calls Use(solid, nearest point on its middle line) for each solid whose circle the point touches. */
	template <typename Function>
	void TouchSolids(const Vec& P, Function Use)
	{
		const FeatureSet& F = Features();
		const auto First = std::lower_bound(F.Solids.begin(), F.Solids.end(), P.X - F.Reach, [](const Solid& S, double X) { return S.A.X - S.R < X; });
		for (auto S = First; S != F.Solids.end() && S->A.X - S->R <= P.X; ++S)
		{
			const double DX = S->B.X - S->A.X, DY = S->B.Y - S->A.Y, Long = DX * DX + DY * DY;
			const double T = Long > 1e-9 ? std::clamp(((P.X - S->A.X) * DX + (P.Y - S->A.Y) * DY) / Long, 0.0, 1.0) : 0.0;
			const Vec Near = S->A + (S->B - S->A) * T;
			if (std::hypot(P.X - Near.X, P.Y - Near.Y) >= S->R || P.Z > Near.Z - 0.1 || P.Z < Near.Z - S->Deep) continue;
			Use(*S, Near);
		}
	}

	/**
	 * The part of the way from the rider to the camera where the camera is not in a trunk or wreck. 1 = all of it.
	 * A thing between them does not count: it fades (Scripts/see_through.py). Thin posts do not count.
	 */
	inline double CameraRoom(const Vec& From, const Vec& Eye)
	{
		const Vec Way = Eye - From;
		double Part = 1;
		for (; Part > 0.3; Part -= 0.05)
		{
			bool bFree = true;
			for (const Vec& Off : {Vec{0, 0, 0}, Vec{0.5, 0, 0}, Vec{-0.5, 0, 0}, Vec{0, 0.5, 0}, Vec{0, -0.5, 0}})
				TouchSolids(From + Way * Part + Off, [&bFree](const Solid& Hit, const Vec&) { bFree = bFree && Hit.R < 0.7; });
			if (bFree) break;
		}
		return Part;
	}

	/** The side of a place: 1.5 = in the middle between strand 1 and strand 2. */
	inline double SideOf(const LanePlan& P, double X, double Strand)
	{
		const int Low = std::clamp(static_cast<int>(std::floor(Strand)), 0, 1);
		const double A = StrandAt(P, Low, X).Off, B = StrandAt(P, Low + 1, X).Off;
		return A + (B - A) * (Strand - Low);
	}

	/**
	 * A railway that starts at the edge of one lane, climbs over the rib on a timber bridge, and ends above the edge of the next lane.
	 * Top = height above the rib, End = height above the next lane, Kick = how far the broken end is bent up.
	 */
	inline LinePlan BridgePlan(const LanePlan& P, double X0, double X1, int From, int To, double Top, double End, double Kick)
	{
		const double Way = To > From ? 1 : -1, Long = X1 - X0, A = X0 + Long * 0.16, B = X0 + Long * 0.58;
		return {Grind::Mine, {{X0, SideOf(P, X0, From) + 3.9 * Way, 0.35}, {A, SideOf(P, A, From) + 4.6 * Way, 0.8},
			{B, SideOf(P, B, (From + To) / 2.0), Top}, {X1, SideOf(P, X1, To) - 5.5 * Way, End}}, Kick};
	}

	/** A trunk or wreck at one side of a lane. Turn = how far the second end is more to the right. */
	inline LinePlan LayPlan(const LanePlan& P, Grind Kind, double X, double Long, int Strand, double Off, double Turn, double High)
	{
		return {Kind, {{X, SideOf(P, X, Strand) + Off, Kind == Grind::Plane ? 0.3 : 0.35}, {X + Long, SideOf(P, X + Long, Strand) + Off + Turn, High}}, 0};
	}

	/** The places. Index counts as in the course list: 0 is the Test Slope. */
	inline void AddFeatures(Course& C, int Index)
	{
		if (!C.Lanes) return;
		const LanePlan& P = *C.Lanes;
		const auto Bridge = [&C, &P](double X0, double X1, int From, int To, double Top, double End, double Kick) { C.Lines.push_back(BridgePlan(P, X0, X1, From, To, Top, End, Kick)); };
		const auto Lay = [&C, &P](Grind Kind, double X, double Long, int Strand, double Off, double Turn, double High) { C.Lines.push_back(LayPlan(P, Kind, X, Long, Strand, Off, Turn, High)); };
		const auto Put = [&C, &P](const char* Model, double X, double Strand, double Off, double Turn) { C.Marks.push_back({Model, X, SideOf(P, X, Strand) + Off, Turn, 1.0}); };
		switch (Index)
		{
		case 1: // Larch Run: ore railways through a forest of giants. The left strand between 2200 and 2700 m is free for a tunnel.
			Bridge(1370, 1590, 2, 1, 3.0, 4.0, 2.4);
			Lay(Grind::Trunk, 380, 30, 2, 4, 0.8, 2.3);
			Lay(Grind::Trunk, 2280, 30, 2, 4, 0.8, 2.3);
			Lay(Grind::Bus, 2310, 9.5, 1, 4, 0.8, 1.9);
			Put("mine_siding", 1350, 2, 11, 4);
			Put("mine_hopper", 1470, 2, 14, 0);
			Put("wreck_groomer", 2215, 1.5, 0, 35);
			Put("wreck_cabin", 2560, 2, 12, 70);
			C.Stands = {{150, 760, 15, 9, 3}, {760, 1500, 15, 9, 5}, {1500, 2150, 15, 9, 2}, {2150, 2950, 15, 9, 4}};
			break;
		case 2: // Blue Hollow: railways over the ribs of ice.
			Bridge(1560, 1710, 1, 2, 1.2, 6.5, 2.4);
			Bridge(2320, 2470, 2, 1, 1.2, 6.5, 2.4);
			Lay(Grind::Bus, 1270, 9.5, 2, -4, -0.8, 1.9);
			Lay(Grind::Plane, 2560, 13, 2, -4, -0.8, 2.7);
			Put("wreck_groomer", 2452, 1.5, 0, 40);
			Put("wreck_cabin", 440, 1.5, 0, 25);
			break;
		case 3: // Hammer Ridge: high bridges between the towers.
			Bridge(840, 1030, 1, 2, 1.2, 6.5, 2.4);
			Bridge(2850, 3020, 0, 1, 1.2, 4.0, 2.4);
			Lay(Grind::Plane, 1460, 13, 2, -4, -0.8, 2.7);
			Put("mine_siding", 825, 1, 14, 4);
			Put("wreck_cabin", 2020, 1.5, 0, 60);
			Put("wreck_groomer", 1090, 0, -13, 30);
			break;
		case 4: // Lantern Cirque: an old mine between the chutes.
			Bridge(960, 1150, 2, 1, 1.2, 4.0, 3.4);
			Bridge(2550, 2700, 0, 1, 1.2, 4.0, 3.4);
			Lay(Grind::Bus, 1910, 9.5, 1, 4, 0.8, 1.9);
			Put("mine_siding", 945, 2, 12, 4);
			Put("mine_hopper", 1060, 2, 14, 0);
			Put("wreck_cabin", 500, 0.5, 0, 45);
			Put("wreck_groomer", 2110, 1.5, 0, 30);
			break;
		default: break;
		}
		PlantStands(C);
	}
}
}
