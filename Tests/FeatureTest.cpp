// Tests the long grind lines, trunks, wrecks and old trees without Unreal.
// "features.sh dump 1" writes the places of course 1 as numbers. "features.sh map 1" writes them for a drawing.
#include "../Source/SnowboardSupercross/FeatureLayout.h"
#include "../Source/SnowboardSupercross/RiderSim.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

using namespace RiderSim;

static int Failures = 0;
static void Check(bool bGood, const std::string& What)
{
	if (bGood) return;
	if (++Failures <= 400) std::printf("  FAILED: %s\n", What.c_str());
}

static std::string Text(double A) { char T[32]; std::snprintf(T, sizeof T, "%.1f", A); return T; }

static void Dump(int Course)
{
	Slope::Select(Course);
	for (const FeatureLayout::Item& I : FeatureLayout::Make())
		std::printf("%s %.3f %.3f %.3f %.2f %.2f %.2f %.3f %.3f %.3f\n", I.Model, I.X, I.Y, I.Z, I.Pitch, I.Yaw, I.Roll, I.ScaleX, I.ScaleY, I.ScaleZ);
	for (const Slope::Solid& S : Slope::Features().Solids)
		std::printf("solid %.3f %.3f %.3f %.3f %.3f %.3f %.3f\n", S.A.X, S.A.Y, S.A.Z, S.B.X, S.B.Y, S.B.Z, S.R);
}

static void Map(int Course)
{
	Slope::Select(Course);
	std::printf("{\"lines\":[");
	bool bFirst = true;
	for (const Slope::GrindLine& L : Slope::Features().Lines)
	{
		std::printf("%s[", bFirst ? "" : ",");
		for (size_t K = 0; K < L.P.size(); ++K) std::printf("%s[%.1f,%.1f]", K ? "," : "", L.P[K].X, L.P[K].Y - Slope::Center(L.P[K].X));
		std::printf("]");
		bFirst = false;
	}
	std::printf("],\"solids\":[");
	bFirst = true;
	for (const Slope::Solid& S : Slope::Features().Solids)
	{
		std::printf("%s[%.1f,%.1f,%.1f,0]", bFirst ? "" : ",", (S.A.X + S.B.X) / 2, (S.A.Y + S.B.Y) / 2 - Slope::Center((S.A.X + S.B.X) / 2), S.R);
		bFirst = false;
	}
	std::printf("]}\n");
}

static const char* Name(Slope::Grind Kind) { return Kind == Slope::Grind::Mine ? "railway" : Kind == Slope::Grind::Trunk ? "trunk" : Kind == Slope::Grind::Bus ? "bus" : "aeroplane"; }

/** Rides onto the start of a line and holds the given buttons on it. Stops 4 s after the rider left the line. */
struct Trip { int Crashes = 0; double OnRail = 0, Air = 0, Jump = 0, Turn = 0, Gap = 0, Off = 0; int Joins = 0; bool bEnd = false; Rider R; };
static Trip Ride(const Slope::GrindLine& L, int Index, double Speed, double Dt, const Controls& Held, double JumpAt = 1e9, double Side = 0, double StopAfter = 4)
{
	Trip T;
	Rider& R = T.R;
	const double X = L.X0() - 8, Turn = std::atan2(L.Way[0].Y, L.Way[0].X);
	const double Y = L.P[0].Y + (Side - 8 * std::sin(Turn)) / std::cos(Turn);
	R.Pos = {X, Y, Slope::Height(X, Y)};
	R.Heading = Turn / Rad;
	R.Vel = R.Forward() * Speed;
	const int Want = static_cast<int>(Slope::Active().Rails.size()) + Index;
	double After = 0;
	bool bWas = false;
	Vec Old = R.Pos, OldWay = R.Vel.Unit();
	while (After < StopAfter && R.Time < 40)
	{
		Controls C;
		if (R.Rail >= 0) { C = Held; C.bCrouch = Held.bCrouch || (R.Pos.X > JumpAt - 25 && R.Pos.X < JumpAt); }
		const Vec Expected = R.Vel * Dt;
		R.Step(C, Dt);
		const bool bOn = R.Rail == Want;
		if (bOn)
		{
			T.OnRail += Dt;
			if (!bWas) ++T.Joins;
			else
			{
				// Each step goes as far as the speed says, with no jump and no corner.
				T.Jump = std::max(T.Jump, ((R.Pos - Old) - Expected).Size());
				T.Turn = std::max(T.Turn, std::acos(std::min(1.0, R.Vel.Unit().Dot(OldWay))) / Rad);
				T.Off = std::max(T.Off, (R.Pos - L.At(R.Pos.X, R.RailSide)).Size());
			}
		}
		else if (T.Joins > 0)
		{
			if (R.Pos.X < L.X1() + 40) T.Crashes = R.Crashes; // The free flight. After it the rider must steer.
			if (bWas && R.Pos.X >= L.X1() - 0.01) T.bEnd = true;
			if (After == 0) T.Gap = R.Pos.Z - Slope::Height(R.Pos.X, R.Pos.Y);
			After += Dt;
			if (R.bAir && T.Air >= 0) T.Air += Dt;
			else if (T.Air > 0) T.Air = -T.Air; // The landing.
		}
		else if (R.Pos.X > L.X0() + 30) break;
		bWas = bOn;
		Old = R.Pos;
		OldWay = R.Vel.Unit();
	}
	T.Air = std::abs(T.Air);
	return T;
}

static void CheckLine(const Slope::GrindLine& L, int Index)
{
	const std::string Where = std::string(Slope::Active().Name) + " " + Name(L.Kind) + " at " + Text(L.X0());
	double Long = 0, Highest = 0, Lowest = 1e9, Sharp = 0;
	for (size_t K = 0; K + 1 < L.P.size(); ++K)
	{
		const Vec D = L.P[K + 1] - L.P[K];
		Long += D.Size();
		if (L.Kind == Slope::Grind::Mine) Check(D.X > 3 && D.Size() < 5.9, "a normal piece: " + Where);
		if (K > 0) Sharp = std::max(Sharp, std::acos(std::min(1.0, D.Unit().Dot((L.P[K] - L.P[K - 1]).Unit()))) / Rad);
	}
	double Least = 1e9, Most = -1e9;
	for (double X = L.X0(); X <= L.X1(); X += 0.5)
	{
		const Vec P = L.At(X), W = L.Direction(X);
		const double High = P.Z - Slope::Height(P.X, P.Y), Turn = std::atan2(W.Y, W.X) / Rad;
		Highest = std::max(Highest, High);
		Lowest = std::min(Lowest, High);
		Least = std::min(Least, Turn);
		Most = std::max(Most, Turn);
	}
	Check(Lowest > 0.15, "the line is above the snow: " + Where + " " + Text(Lowest));
	Check(L.P[0].Z - Slope::Height(L.P[0].X, L.P[0].Y) < 0.6, "the rider can get on from the snow: " + Where);
	Check(Sharp < 7, "no sharp corner: " + Where + " " + Text(Sharp));
	if (L.Kind == Slope::Grind::Mine)
	{
		Check(Long > 80 && Long < 260, "80 to 250 m long: " + Where);
		Check(Most - Least > 8, "a railway has curves: " + Where);
		Check(Highest > 3.5 && Highest < 18, "a trestle is high, but not too high: " + Where + " " + Text(Highest));
	}
	std::printf("%s: %.0f m, %.1f to %.1f m above the snow, turns %.0f degrees\n", Where.c_str(), Long, Lowest, Highest, Most - Least);

	// The full line at several speeds and frame rates: one join, no gap between the pieces, off at the end.
	for (const double Speed : {12.0, 24.0, 38.0, 50.0, 70.0})
	{
		if (L.Kind != Slope::Grind::Mine && Speed > 60) continue; // A bump before a short thing can throw the rider over its start.
		for (const double Dt : {1 / 120.0, 1 / 60.0, 1 / 30.0})
		{
			for (const double Side : {-0.5, 0.0, 0.5})
			{
				const Trip T = Ride(L, Index, Speed, Dt, {}, 1e9, Side);
				const std::string How = Where + " at " + Text(Speed * 3.6) + " km/h, " + Text(1 / Dt) + " steps, side " + Text(Side);
				Check(T.Joins == 1 && T.bEnd, "grinds the full line: " + How + " joins " + std::to_string(T.Joins));
				Check(T.Crashes == 0, "no crash after the end: " + How);
				Check(T.Jump < 0.02 + 0.08 * T.R.Vel.Size() * Dt, "no jump between two pieces: " + How + " " + std::to_string(T.Jump));
				Check(T.Turn < 0.8 + 2.2 * T.R.Vel.Size() * Dt, "the direction changes softly: " + How + " " + Text(T.Turn));
				Check(T.Off < 1e-6, "stays on the line: " + How);
				if (Side == 0 && Dt < 0.01) std::printf("   %.0f km/h: %.1f s on the line, then %.1f s in the air, %d points\n", Speed * 3.6, T.OnRail, T.Air, T.R.Score + T.R.ComboPoints);
				if (L.Kind == Slope::Grind::Mine && Speed > 30) Check(T.Air > 0.9 && T.Air < 6, "the broken end throws the rider: " + How + " " + Text(T.Air));
			}
		}
	}
	// Rail tricks and exits.
	const struct { double Lean, Steer; const char* Name; } Moves[] = {{0, 0, "50-50"}, {0, 1, "Boardslide"}, {1, 0, "Nose Press"}, {-1, 0, "Tail Press"}};
	for (const auto& M : Moves)
	{
		Controls C;
		C.Lean = M.Lean;
		C.Steer = M.Steer;
		const Trip T = Ride(L, Index, 20, 1 / 120.0, C, 1e9, 0, 0.02);
		Check(T.R.LastTrick == M.Name && T.R.TrickCount == 1, std::string("the trick ") + M.Name + " on " + Where + ": " + T.R.LastTrick);
	}
	{
		// A jump in the middle leaves the line. The rider can land on it again.
		const double Middle = (L.X0() + L.X1()) / 2;
		const Trip T = Ride(L, Index, 25, 1 / 120.0, {}, Middle, 0, 0.1);
		Check(T.Joins == 1 && !T.bEnd && T.R.bAir && T.R.Pos.Z > L.At(T.R.Pos.X).Z + 0.15 && std::abs(T.R.Pos.X - Middle) < 8, "a jump leaves the line: " + Where);
	}
	if (L.Kind == Slope::Grind::Mine)
	{
		// From the air onto the middle of the line.
		Rider R;
		const Vec P = L.At((L.X0() + L.X1()) / 2), W = L.Direction(P.X);
		R.Pos = P - W * 6 + Vec{0, 0.9, 1.5};
		R.Vel = W * 30 + Vec{0, 0, -3};
		R.Heading = std::atan2(W.Y, W.X) / Rad;
		R.bAir = true;
		R.AirTime = 0.5;
		for (int K = 0; K < 60 && R.Rail < 0; ++K) R.Step({}, 1 / 120.0);
		Check(R.Rail == static_cast<int>(Slope::Active().Rails.size()) + Index && R.Crashes == 0, "catches a rider from the air: " + Where);
	}
}

static void CheckSolids()
{
	const Slope::Course& C = Slope::Active();
	const Slope::FeatureSet& F = Slope::Features();
	for (const Slope::Solid& S : F.Solids)
	{
		for (double T = 0; T <= 1.001; T += 0.25)
		{
			const Vec P = S.A + (S.B - S.A) * T;
			const double Off = P.Y - Slope::Center(P.X);
			const std::string Where = std::string(C.Name) + " " + Text(P.X) + " " + Text(Off);
			if (P.Z - S.Deep > Slope::Height(P.X, P.Y) + 4) continue; // The floor of a high bridge.
			const char* Bad = Slope::BadPlace(C, P.X, Off, S.R);
			Check(!Bad, "a good place: " + Where + " " + (Bad ? Bad : ""));
			const int CX = static_cast<int>(std::floor(P.X / Slope::PropCell)), CY = static_cast<int>(std::floor(Off / Slope::PropCell));
			for (int I = CX - 1; I <= CX + 1; ++I)
				for (int J = CY - 1; J <= CY + 1; ++J)
				{
					const Slope::Prop Q = Slope::GetProp(I, J);
					Check(!Q.bExists || std::hypot(Q.X - P.X, Q.Y - P.Y) > S.R + 0.3 * Q.Size, "no tree or rock in a feature: " + Where);
				}
		}
	}
	double Least = 1e9;
	if (C.Lanes)
	{
		for (double X = 60; X < C.Finish; X += 1)
			for (int S = 0; S < 3; ++S)
			{
				const double Wide = Slope::FreeWidth(C, F, S, X);
				Least = std::min(Least, Wide);
				Check(Wide >= Slope::FreeLane, "room to pass in each lane: " + std::string(C.Name) + " " + Text(X) + " strand " + std::to_string(S) + " " + Text(Wide));
			}
		std::printf("   at least %.1f m free in each lane\n", Least);
	}
	// The way to each line and the landing after it are free.
	for (const Slope::GrindLine& L : Slope::Features().Lines)
	{
		const Vec A = L.P.front(), W = L.Way.front();
		const double Off = A.Y - Slope::Center(A.X);
if (C.Lanes) Check(Slope::LaneGap(*C.Lanes, A.X, Off) < 0, "the start is in a lane: " + std::string(C.Name) + " " + Text(A.X));
		for (double S = 1; S < 45; S += 1)
		{
			const Vec P = A - Vec{W.X, W.Y, 0} * S;
			const Vec Low{P.X, P.Y, Slope::Height(P.X, P.Y)};
			Slope::TouchSolids(Low, [&](const Slope::Solid&, const Vec&) { Check(false, "free way to the line: " + std::string(C.Name) + " " + Text(P.X)); });
		}
	}
}

static void CheckCrash()
{
	// Each hard thing stops the rider once, and the rider can then go on. Slow contact with a soft side is a bump.
	const auto& Solids = Slope::Features().Solids;
	int Hard = 0, Crashed = 0;
	for (const Slope::Solid& S : Solids)
	{
		if (S.bSoft || S.Deep < 50) continue;
		++Hard;
		Rider R;
		const Vec M = (S.A + S.B) * 0.5;
		R.Pos = {M.X - 14, M.Y, 0};
		R.Pos.Z = Slope::Height(R.Pos.X, R.Pos.Y);
		R.Vel = Vec{25, 0, -25 * Slope::Active().Grade};
		// A trestle can be between the rider and this thing, so only the result counts.
		for (int K = 0; K < 360; ++K) R.Step({}, 1 / 120.0);
		Crashed += R.Crashes >= 1;
		Check(R.Crashes <= 3 && R.Pos.X > M.X + 2, "the rider can go on after a crash");
		if (R.Crashes > 3 || R.Pos.X < M.X + 2) std::printf("   solid at %.0f %.0f: %d crashes, moved %.0f m, rail %d\n", M.X, M.Y - Slope::Center(M.X), R.Crashes, R.Pos.X - M.X, R.Rail);
	}
	Check(Crashed >= Hard * 0.7, "a crash at solid things: " + std::to_string(Crashed) + " of " + std::to_string(Hard));
	// A rider who stopped near a line, or between its supports, moves on without input.
	for (const Slope::GrindLine& L : Slope::Features().Lines)
	{
		for (double X = L.X0() - 6; X < L.X1() + 6; X += 5)
			for (double Side = -6; Side <= 6; Side += 1.5)
			{
				Rider R;
				const double Y = L.At(std::clamp(X, L.X0(), L.X1())).Y + Side;
				R.Pos = {X, Y, Slope::Height(X, Y)};
				R.Vel = {0.1, 0, 0};
				while (R.Time < 25 && R.Pos.X < X + 60) R.Step({}, 1 / 120.0);
				Check(R.Pos.X >= X + 60, std::string("no place to stick: ") + Slope::Active().Name + " " + Text(X) + " beside the line " + Text(Side) + " stopped at " + Text(R.Pos.X));
			}
	}
	for (const Slope::GrindLine& L : Slope::Features().Lines)
	{
		if (L.Kind == Slope::Grind::Mine) continue;
		const Vec M = L.At((L.X0() + L.X1()) / 2);
		if (L.Kind == Slope::Grind::Plane) continue; // Its hard body lies across the wing.
		for (const double Side : {-1.0, 1.0})
		{
			for (const double Angle : {10.0, 60.0})
			{
				Rider R;
				R.Pos = {M.X, M.Y + Side * 3.2, 0};
				R.Pos.Z = Slope::Height(R.Pos.X, R.Pos.Y);
				R.Heading = -Side * Angle;
				R.Vel = R.Forward() * 20;
				for (int K = 0; K < 60; ++K) { R.Step({}, 1 / 120.0); if (R.Pos.X < L.X1()) Check((R.Pos.Y - L.At(R.Pos.X).Y) * Side > 0.2, std::string("nobody passes through a ") + Name(L.Kind) + " side " + Text(Side) + " angle " + Text(Angle)); }
				Check(L.Kind == Slope::Grind::Plane ? R.Crashes > 0 || Angle < 20 : R.Crashes == (Angle > 20 ? 1 : 0), std::string("bump or crash at a ") + Name(L.Kind) + " " + Text(Angle) + " " + std::to_string(R.Crashes));
			}
		}
	}
	for (const Slope::Landmark& M : Slope::Active().Marks)
	{
		if (std::string(M.Model) != "hollow_log") continue;
		for (const double Side : {-0.5, 0.0, 0.5})
		{
			Rider R;
			const double Y = Slope::Center(M.X) + M.Y;
			const double Turn = std::atan2(Slope::Center(M.X + 8) - Slope::Center(M.X - 8), 16.0) + M.Turn * Rad;
			R.Pos = {M.X - 12, Y + Side - 12 * std::tan(Turn), 0};
			R.Pos.Z = Slope::Height(R.Pos.X, R.Pos.Y);
			R.Heading = Turn / Rad;
			R.Vel = R.Forward() * 30;
			while (R.Pos.X < M.X + 12 && R.Time < 5) R.Step({}, 1 / 120.0);
			Check(R.Crashes == 0 && R.Pos.X > M.X + 11, "rides through the hollow log");
		}
	}
}

static void CheckModels()
{
	const std::vector<FeatureLayout::Item> Items = FeatureLayout::Make(), Again = FeatureLayout::Make();
	std::map<std::string, int> Kinds;
	std::map<std::string, const FeatureLayout::ModelRule*> Rules;
	for (const auto& R : FeatureLayout::Rules()) Rules[R.Name] = &R;
	for (size_t K = 0; K < Items.size(); ++K)
	{
		const FeatureLayout::Item& I = Items[K];
		const std::string Where = std::string(I.Model) + " at " + Text(I.X) + " " + Text(I.Y);
		++Kinds[I.Model];
		Check(Rules.count(I.Model) == 1, "a rule for the model " + Where);
		Check(I.X == Again[K].X && I.Y == Again[K].Y && I.Z == Again[K].Z && I.Yaw == Again[K].Yaw, "the same place each time: " + Where);
		Check(std::isfinite(I.X + I.Y + I.Z + I.Pitch + I.Yaw + I.Roll) && I.ScaleX > 0.85 && I.ScaleX < 1.48 && I.ScaleY > 0.6 && I.ScaleY < 1.7 && I.ScaleZ > 0.4 && I.ScaleZ < 1.7,
			"a normal scale: " + Where + " " + std::to_string(I.ScaleX) + " " + std::to_string(I.ScaleY) + " " + std::to_string(I.ScaleZ));
	}
	const Slope::Course& C = Slope::Active();
	int Giants = 0;
	for (size_t K = 0; K < C.Marks.size(); ++K)
	{
		const Slope::Landmark& M = C.Marks[K];
		const auto Parts = Slope::PartsOf(M.Model);
		const std::string Where = std::string(C.Name) + " " + M.Model + " " + Text(M.X) + " " + Text(M.Y);
		if (std::string(M.Model).rfind("big_tree", 0) != 0) continue;
		++Giants;
		const char* Bad = Slope::LaneGap(*C.Lanes, M.X, M.Y) < Parts[0].R * M.Scale ? "in a lane" : Slope::BadPlace(C, M.X, M.Y, Parts[0].R * M.Scale);
		Check(!Bad, "a good place: " + Where + " " + (Bad ? Bad : ""));
		for (size_t J = 0; J < K; ++J)
			Check(std::hypot(C.Marks[J].X - M.X, C.Marks[J].Y - M.Y) > 7, "room between large things: " + Where);
	}
	for (const Slope::Stand& S : C.Stands)
	{
		int Inside = 0;
		for (const Slope::Landmark& M : C.Marks) Inside += M.X >= S.X0 && M.X <= S.X1 && std::string(M.Model).rfind("big_tree", 0) == 0;
		Check(Inside >= 3, "a stand has trees: " + std::string(C.Name) + " " + Text(S.X0) + " " + std::to_string(Inside));
	}
	double Most = 0, MostAt = 0;
	for (double X = 0; X < Slope::Active().Finish; X += 10)
	{
		double Sum = 0;
		for (const FeatureLayout::Item& I : Items)
		{
			const FeatureLayout::ModelRule& R = *Rules[I.Model];
			const double DX = I.X - X, DY = I.Y - Slope::Center(X), Far = std::hypot(DX, DY);
			if (DX < -20 || std::abs(DY) > 1.1 * DX + 25 || Far > R.Cull) continue;
			const double Size = 1.78 * R.Radius * I.ScaleX / std::max(1.0, Far);
			Sum += R.At(Size);
		}
		if (Sum > Most) { Most = Sum; MostAt = X; }
	}
	Check(Most < 190000, "at most 190000 triangles in view: " + std::to_string(Most));
	std::printf("   %zu models, %d giant trees, at most %.0fk triangles in view (at %.0f m):", Items.size(), Giants, Most / 1000, MostAt);
	for (const auto& [Model, Number] : Kinds) std::printf(" %s %d,", Model.c_str(), Number);
	std::printf("\n");
}

int main(int Count, char** Values)
{
	if (Count > 2)
	{
		(std::string(Values[1]) == "map" ? Map : Dump)(std::atoi(Values[2]));
		return 0;
	}
	for (int Course = 0; Course < static_cast<int>(Slope::All().size()); ++Course)
	{
		Slope::Select(Course);
		const std::vector<Slope::GrindLine>& Lines = Slope::Features().Lines;
		int Railways = 0, Others = 0;
		for (size_t K = 0; K < Lines.size(); ++K)
		{
			(Lines[K].Kind == Slope::Grind::Mine ? Railways : Others) += 1;
			CheckLine(Lines[K], static_cast<int>(K));
		}
		if (Course > 0) Check(Railways >= 1 && Others >= 1, "a railway and one more thing to grind on each mountain");
		else Check(Lines.empty() && Slope::Features().Solids.empty(), "the Test Slope stays empty");
		CheckSolids();
		CheckCrash();
		CheckModels();
	}
	if (Failures) { std::printf("%d feature checks FAILED\n", Failures); return 1; }
	std::printf("All feature checks passed.\n");
	return 0;
}
