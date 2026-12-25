#pragma once

// Race display: what to draw and where. Plain C++ with no Unreal types, tested by Tests/run.sh.
// SlopeHUD draws the result on the Canvas. Colours are normal screen colours (sRGB), 0 to 1.

#include "RiderSim.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace HudLayout
{
struct Rgba { float R = 1, G = 1, B = 1, A = 1; };
struct Point { double X = 0, Y = 0; };
struct Vertex { float X = 0, Y = 0; Rgba C; };
enum class Font { Regular, Bold, Black, Marker }; // Marker = graffiti lettering.
enum class Align { Left, Center, Right };

/**
 * Y is the middle of the line. Size is the height of the font in pixels. Scale is for animation only.
 * Angle turns the text around X, Y, in degrees clockwise. Edge is the width of the outline in pixels.
 */
struct Text
{
	std::string Words;
	float X = 0, Y = 0, Size = 0, Scale = 1, Angle = 0, Edge = 0;
	Align Side = Align::Left;
	Font Style = Font::Bold;
	Rgba C, EdgeColor;
};

struct DrawList
{
	std::vector<Vertex> Triangles; // Three for each triangle.
	std::vector<Text> Texts;       // In front of all triangles.
};

inline Rgba Hex(unsigned Value, double Alpha = 1)
{
	return {static_cast<float>((Value >> 16) & 255) / 255.f, static_cast<float>((Value >> 8) & 255) / 255.f, static_cast<float>(Value & 255) / 255.f, static_cast<float>(Alpha)};
}
inline Rgba Fade(Rgba C, double Part) { C.A *= static_cast<float>(std::clamp(Part, 0.0, 1.0)); return C; }
inline Rgba Mix(const Rgba& A, const Rgba& B, double Part)
{
	const float T = static_cast<float>(std::clamp(Part, 0.0, 1.0));
	return {A.R + (B.R - A.R) * T, A.G + (B.G - A.G) * T, A.B + (B.B - A.B) * T, A.A + (B.A - A.A) * T};
}

inline const Rgba Ink = Hex(0x0A1626), Ice = Hex(0xF4F9FF), Mist = Hex(0xA9BDD2), Amber = Hex(0xFFA51F), Coral = Hex(0xFF5238),
	Pink = Hex(0xFF2E8A), Mint = Hex(0x4BE3B0), Sky = Hex(0x58C4FF), Violet = Hex(0xA04BFF);

inline std::string Format(const char* Pattern, double Value) { char B[64]; std::snprintf(B, sizeof(B), Pattern, Value); return B; }

/** 12450 becomes "12 450". */
inline std::string Number(int Value)
{
	std::string S = std::to_string(std::abs(Value));
	for (int I = static_cast<int>(S.size()) - 3; I > 0; I -= 3) S.insert(static_cast<size_t>(I), " ");
	return Value < 0 ? "-" + S : S;
}
inline std::string Clock(double Seconds)
{
	char B[32];
	const int Hundredths = static_cast<int>(std::max(0.0, Seconds) * 100.0 + 1e-6);
	std::snprintf(B, sizeof(B), "%d:%02d.%02d", Hundredths / 6000, Hundredths / 100 % 60, Hundredths % 100);
	return B;
}
/** True if the name has a signature trick in it. Name gets only that part. */
inline bool FindSignature(const std::string& Trick, std::string& Name)
{
	for (int I = 1; I < RiderSim::GrabCount; ++I)
	{
		const RiderSim::GrabInfo& G = RiderSim::Info(static_cast<RiderSim::Grab>(I));
		if (G.bSignature && Trick.find(G.Name) != std::string::npos) { Name = G.Name; return true; }
	}
	return false;
}

/** Splits a long name at the space nearest to its middle. */
inline std::pair<std::string, std::string> SplitName(const std::string& Name, size_t Longest)
{
	if (Name.size() <= Longest) return {Name, ""};
	size_t Best = std::string::npos;
	const auto Far = [&Name](size_t At) { return std::abs(static_cast<double>(At) - static_cast<double>(Name.size()) / 2); };
	for (size_t I = Name.find(' '); I != std::string::npos; I = Name.find(' ', I + 1))
	{
		if (Name.compare(I, 3, " + ") == 0) continue; // The plus sign stays with the first part.
		if (Best == std::string::npos || Far(I) < Far(Best)) Best = I;
	}
	return Best == std::string::npos ? std::pair{Name, std::string()} : std::pair{Name.substr(0, Best), Name.substr(Best + 1)};
}

/** 0 at the start, a little more than 1, then 1. */
inline double Pop(double T)
{
	T = std::clamp(T, 0.0, 1.0) - 1.0;
	return 1.0 + 2.7 * T * T * T + 1.7 * T * T;
}
inline double EaseOut(double T) { T = 1.0 - std::clamp(T, 0.0, 1.0); return 1.0 - T * T * T; }

/** Things that the rider does not store: messages, smooth numbers, best values of the run and the countdown. */
class State
{
public:
	struct Message { std::string Title, Points, Note; Rgba C; double Age = 1e9, Life = 1.9; int Seed = 0; bool bBig = false; bool IsOn() const { return Age < Life; } };

	Message Trick;            // Graffiti in the upper middle.
	std::string Live;         // The trick that the rider does now.
	double LiveAge = 0;
	double GroundIn = 1e9;    // Seconds before the landing, about.
	Message Landing;          // Below the trick.
	double ShownScore = 0, ScoreGlow = 0, ShownBoost = 0, ShownSpeed = 0, Tuck = 0, ComboPulse = 0, FinishAge = 0, GoAge = 1e9, Clock = 0;
	double TopSpeed = 0, LongestAir = 0;
	int Tricks = 0, BestCombo = 0;
	std::array<float, 65> Profile{}; // Height along the course, 0 = lowest, 1 = highest.

	/** Seconds before the start. 0 = no countdown. */
	double CountdownTime = 1.8;
	double Countdown = 1.8;

	void Update(const RiderSim::Rider& R, double Dt, bool bPaused)
	{
		Dt = bPaused ? 0 : std::clamp(Dt, 0.0, 0.1);
		const RiderSim::Slope::Course& Course = RiderSim::Slope::Active();
		if (ProfileOf != Course.Name || ProfileEnd != Course.Finish) MakeProfile();

		// The clock of the rider goes back to 0 at each new run.
		if (!bStarted || R.Time < LastTime)
		{
			const double Wait = R.Pos.X < 20 ? CountdownTime : 0.0; // No countdown after a move with the debug menu.
			const int LastCrash = R.Crashes;
			const double Limit = CountdownTime;
			const auto Heights = Profile;
			const std::string Name = ProfileOf;
			const double End = ProfileEnd;
			*this = State();
			Profile = Heights; ProfileOf = Name; ProfileEnd = End;
			CountdownTime = Limit;
			Countdown = Wait;
			PrevCrashes = LastCrash;
			PrevTricks = R.TrickCount;
			ShownBoost = R.Boost;
			bStarted = true;
		}
		Clock += Dt;
		if (Countdown > 0)
		{
			Countdown = std::max(0.0, Countdown - Dt);
			// If the rider already moves, nothing waits for the countdown. Do not show it.
			if (R.Time > 0) Countdown = 0;
			if (Countdown <= 0) GoAge = 0;
		}
		else GoAge += Dt;

		for (Message* M : {&Trick, &Landing}) M->Age += Dt;
		ScoreGlow = std::max(0.0, ScoreGlow - 2.0 * Dt);
		ComboPulse = std::max(0.0, ComboPulse - 4.0 * Dt);
		const auto Move = [Dt](double& Now, double Want, double Speed) { Now += (Want - Now) * (1.0 - std::exp(-Speed * Dt)); };
		Move(ShownScore, R.Score, 8);
		if (std::abs(ShownScore - R.Score) < 1) ShownScore = R.Score;
		Move(ShownBoost, R.bRush ? R.RushLeft / std::max(0.1, R.T.RushTime) : R.Boost, 14);
		Move(ShownSpeed, R.SpeedKmh(), 18);
		Move(Tuck, R.bTucked && !R.bAir ? 1 : 0, 14);

		if (!R.bFinished)
		{
			TopSpeed = std::max(TopSpeed, R.SpeedKmh());
			if (PrevAir && !R.bAir) LongestAir = std::max(LongestAir, R.LastAirTime);
		}
		else FinishAge += Dt;

		if (R.Crashes > PrevCrashes)
		{
			Show(Trick, "CRASH", Format("-%.0f", R.T.CrashPenalty), PrevCombo > 0 ? "COMBO LOST" : "", Coral);
			Landing.Age = 1e9;
		}
		else
		{
			if (PrevAir && !R.bAir && R.LastAirTime > 0.6) ShowLanding(R);
			if (R.TrickCount > PrevTricks)
			{
				++Tricks;
				ComboPulse = 1;
				static const std::array<Rgba, 5> Paint = {Pink, Sky, Amber, Violet, Mint};
				const bool bRail = PrevRail >= 0 && R.Rail < 0; // Only an air trick can be a repeat.
				Show(Trick, R.LastTrick, "+" + Number(R.LastPoints), !bRail && R.bLastRepeat ? "REPEAT  HALF POINTS" : "", Paint[static_cast<size_t>(R.TrickCount) % Paint.size()]);
				std::string Name;
				Trick.Seed = R.TrickCount;
				Trick.bBig = FindSignature(R.LastTrick, Name);
				Trick.Life = Trick.bBig ? 2.8 : 1.9;
			}
			if (R.Combo == 0 && PrevCombo > 0)
			{
				const int Won = static_cast<int>(PrevPoints * std::min(4.0, 1.0 + 0.5 * (PrevCombo - 1)));
				BestCombo = std::max(BestCombo, Won);
				ScoreGlow = 1;
				if (PrevCombo > 1 && !Trick.IsOn()) Show(Trick, "Combo", "+" + Number(Won), std::to_string(PrevCombo) + " TRICKS", Mint);
			}
			if (R.bRush && !PrevRush) Show(Landing, "RUSH", "", "UNLIMITED BOOST", Pink);
		}

		const std::string Now = R.CrashLeft > 0 ? "" : R.CurrentTrick();
		LiveAge = Now == Live ? LiveAge + Dt : 0;
		Live = Now;
		GroundIn = 1e9;
		if (R.bAir && R.Vel.Z < 0)
		{
			const double Fall = -RiderSim::Slope::Active().Grade * R.Vel.X; // The snow also goes down.
			const double Down = std::max(1.0, Fall - R.Vel.Z);
			GroundIn = (R.Pos.Z - RiderSim::Slope::Height(R.Pos.X, R.Pos.Y)) / Down;
		}

		LastTime = R.Time;
		PrevTricks = R.TrickCount;
		PrevAir = R.bAir;
		PrevRush = R.bRush;
		PrevRail = R.Rail;
		PrevCombo = R.Combo;
		PrevPoints = R.ComboPoints;
		PrevCrashes = R.Crashes;
		if (R.bAir) { PrevYaw = R.Yaw; PrevFlip = R.Flip; }
	}

private:
	static void Show(Message& M, const std::string& Title, const std::string& Points, const std::string& Note, const Rgba& C)
	{
		M.Title = Title; M.Points = Points; M.Note = Note; M.C = C; M.Age = 0; M.Life = 1.9; M.bBig = false; ++M.Seed;
	}

	/** Quality comes from the angle of the board just before it touches the snow. */
	void ShowLanding(const RiderSim::Rider& R)
	{
		const auto Off = [](double Angle, double Period) { return std::abs(Angle - std::round(Angle / Period) * Period); };
		const double Error = std::max(Off(PrevYaw, 180) / R.T.CrashYaw, Off(PrevFlip, 360) / R.T.CrashFlip);
		const std::string Air = Format("AIR %.1f s", R.LastAirTime);
		if (R.Rail >= 0) Show(Landing, "RAIL LOCK", "", Air, Sky);
		else if (Error < 0.2) Show(Landing, "PERFECT LANDING", "", Air, Mint);
		else if (Error < 0.6) Show(Landing, "CLEAN LANDING", "", Air, Sky);
		else Show(Landing, "SKETCHY LANDING", "", Air, Amber);
	}

	void MakeProfile()
	{
		const RiderSim::Slope::Course& Course = RiderSim::Slope::Active();
		ProfileOf = Course.Name;
		ProfileEnd = Course.Finish;
		std::array<double, 65> Z{};
		for (size_t I = 0; I < Z.size(); ++I)
		{
			const double X = Course.Finish * static_cast<double>(I) / static_cast<double>(Z.size() - 1);
			Z[I] = RiderSim::Slope::Height(X, RiderSim::Slope::Center(X));
		}
		const double Low = *std::min_element(Z.begin(), Z.end()), High = *std::max_element(Z.begin(), Z.end());
		for (size_t I = 0; I < Z.size(); ++I) Profile[I] = static_cast<float>((Z[I] - Low) / std::max(1.0, High - Low));
	}

	bool bStarted = false, PrevAir = false, PrevRush = false;
	int PrevRail = -1, PrevCombo = 0, PrevPoints = 0, PrevCrashes = 0, PrevTricks = 0;
	double LastTime = 0, PrevYaw = 0, PrevFlip = 0, ProfileEnd = 0;
	std::string ProfileOf;
};

/** Draws shapes in design units. One design unit is one pixel in a window of 1600 x 900. */
class Painter
{
public:
	Painter(DrawList& InList, double InScale) : List(InList), S(InScale) {}

	void Triangle(Point A, Point B, Point C, const Rgba& CA, const Rgba& CB, const Rgba& CC)
	{
		for (const auto& [P, Color] : {std::pair{A, CA}, std::pair{B, CB}, std::pair{C, CC}})
		{
			List.Triangles.push_back({static_cast<float>(P.X * S), static_cast<float>(P.Y * S), Color});
		}
	}
	void Quad(Point A, Point B, Point C, Point D, const Rgba& CA, const Rgba& CB, const Rgba& CC, const Rgba& CD)
	{
		Triangle(A, B, C, CA, CB, CC);
		Triangle(A, C, D, CA, CC, CD);
	}

	/** A convex shape with a soft edge of one pixel. The Canvas has no smooth edges of its own. */
	template <typename ColorAt>
	void Shape(const std::vector<Point>& P, ColorAt Color)
	{
		const size_t N = P.size();
		Point Middle;
		for (const Point& Q : P) { Middle.X += Q.X / static_cast<double>(N); Middle.Y += Q.Y / static_cast<double>(N); }
		const double Edge = 0.5 / S;
		std::vector<Point> In(N), Out(N);
		for (size_t I = 0; I < N; ++I)
		{
			const Point A = Normal(P[(I + N - 1) % N], P[I], Middle), B = Normal(P[I], P[(I + 1) % N], Middle);
			const double Share = Edge / std::max(0.35, 0.5 * (1.0 + A.X * B.X + A.Y * B.Y));
			const Point Move{(A.X + B.X) * 0.5 * Share, (A.Y + B.Y) * 0.5 * Share};
			In[I] = {P[I].X - Move.X, P[I].Y - Move.Y};
			Out[I] = {P[I].X + Move.X, P[I].Y + Move.Y};
		}
		for (size_t I = 1; I + 1 < N; ++I) Triangle(In[0], In[I], In[I + 1], Color(P[0]), Color(P[I]), Color(P[I + 1]));
		for (size_t I = 0; I < N; ++I)
		{
			const size_t J = (I + 1) % N;
			const Rgba A = Color(P[I]), B = Color(P[J]);
			Quad(In[I], In[J], Out[J], Out[I], A, B, Fade(B, 0), Fade(A, 0));
		}
	}

	/** A box that leans to the right, like a rider in a carve. */
	void Slant(double X, double Y, double W, double H, const Rgba& Left, const Rgba& Right, double Lean = 0.25)
	{
		const double D = H * Lean;
		Shape(std::vector<Point>{{X + D, Y}, {X + W + D, Y}, {X + W, Y + H}, {X, Y + H}},
			[&](const Point& P) { return Mix(Left, Right, (P.X - X) / (W + D)); });
	}

	void Line(Point A, Point B, double Width, const Rgba& CA, const Rgba& CB)
	{
		const double L = std::max(1e-6, std::hypot(B.X - A.X, B.Y - A.Y));
		const Point N{-(B.Y - A.Y) / L, (B.X - A.X) / L};
		const auto At = [&N](const Point& P, double D) { return Point{P.X + N.X * D, P.Y + N.Y * D}; };
		const double In = std::max(0.0, Width / 2 - 0.5 / S), Out = Width / 2 + 0.5 / S;
		Quad(At(A, -In), At(B, -In), At(B, In), At(A, In), CA, CB, CB, CA);
		Quad(At(A, In), At(B, In), At(B, Out), At(A, Out), CA, CB, Fade(CB, 0), Fade(CA, 0));
		Quad(At(A, -In), At(B, -In), At(B, -Out), At(A, -Out), CA, CB, Fade(CB, 0), Fade(CA, 0));
	}

	/** Angles in degrees, clockwise from the right. Color gets the angle. */
	template <typename ColorAt>
	void Arc(Point M, double R0, double R1, double From, double To, ColorAt Color)
	{
		if (To <= From) return;
		const int Steps = std::max(1, static_cast<int>(std::ceil((To - From) / 4.0)));
		const double E = 0.5 / S;
		const std::array<double, 4> Radius = {R0 - E, R0 + E, R1 - E, R1 + E};
		for (int I = 0; I < Steps; ++I)
		{
			const double A = From + (To - From) * I / Steps, B = From + (To - From) * (I + 1) / Steps;
			const Rgba CA = Color(A), CB = Color(B);
			for (size_t Ring = 0; Ring < 3; ++Ring)
			{
				const double In = Ring == 0 ? 0 : 1, Out = Ring == 2 ? 0 : 1;
				Quad(On(M, Radius[Ring], A), On(M, Radius[Ring], B), On(M, Radius[Ring + 1], B), On(M, Radius[Ring + 1], A), Fade(CA, In), Fade(CB, In), Fade(CB, Out), Fade(CA, Out));
			}
		}
	}

	void Write(const std::string& Words, double X, double Y, double Size, const Rgba& C, Align Side = Align::Left, Font Style = Font::Bold, double Scale = 1)
	{
		if (Words.empty() || C.A < 0.01f) return;
		Text T;
		T.Words = Words;
		T.X = static_cast<float>(X * S);
		T.Y = static_cast<float>(Y * S);
		T.Size = static_cast<float>(Size * S);
		T.Scale = static_cast<float>(Scale);
		T.Side = Side;
		T.Style = Style;
		T.C = C;
		T.Edge = static_cast<float>(std::clamp(Size * S / 26.0, 1.0, 2.5)); // All text has a dark edge.
		T.EdgeColor = Fade(Ink, 0.8 * C.A);
		List.Texts.push_back(T);
	}

	/** Graffiti lettering: a thick dark edge, a second colour behind it and bright letters. */
	void Spray(const std::string& Words, double X, double Y, double Size, const Rgba& Front, const Rgba& Back, double Angle, double Scale, double Alpha)
	{
		if (Words.empty() || Alpha < 0.01) return;
		const double Thick = std::max(2.0 / S, Size * 0.075);
		for (int Pass = 0; Pass < 2; ++Pass)
		{
			const double Shift = Pass == 0 ? Size * 0.085 : 0.0;
			Write(Words, X + Shift, Y + Shift, Size, Fade(Pass == 0 ? Back : Front, Alpha), Align::Center, Font::Marker, Scale);
			if (List.Texts.empty()) return;
			Text& T = List.Texts.back();
			T.Angle = static_cast<float>(Angle);
			T.Edge = static_cast<float>(Thick * S);
			T.EdgeColor = Fade(Ink, Alpha);
		}
	}

	/** A closed shape around M. Radius gives the size at each step. The colour goes from Middle to Edge. */
	void Blob(Point M, const std::vector<Point>& Radius, const Rgba& Middle, const Rgba& Edge)
	{
		const size_t N = Radius.size();
		const auto At = [&](size_t I, double More)
		{
			const double A = 2 * RiderSim::Pi * static_cast<double>(I % N) / static_cast<double>(N);
			return Point{M.X + (Radius[I % N].X + More) * std::cos(A), M.Y + (Radius[I % N].Y + More) * std::sin(A)};
		};
		for (size_t I = 0; I < N; ++I)
		{
			Triangle(M, At(I, 0), At(I + 1, 0), Middle, Edge, Edge);
			if (Edge.A > 0) Quad(At(I, 0), At(I + 1, 0), At(I + 1, 1 / S), At(I, 1 / S), Edge, Edge, Fade(Edge, 0), Fade(Edge, 0));
		}
	}

	static Point On(const Point& M, double Radius, double Degrees)
	{
		return {M.X + Radius * std::cos(Degrees * RiderSim::Rad), M.Y + Radius * std::sin(Degrees * RiderSim::Rad)};
	}

private:
	static Point Normal(const Point& A, const Point& B, const Point& Middle)
	{
		const double L = std::max(1e-6, std::hypot(B.X - A.X, B.Y - A.Y));
		const Point N{(B.Y - A.Y) / L, -(B.X - A.X) / L};
		const double Out = N.X * ((A.X + B.X) / 2 - Middle.X) + N.Y * ((A.Y + B.Y) / 2 - Middle.Y);
		return Out < 0 ? Point{-N.X, -N.Y} : N;
	}

	DrawList& List;
	double S;
};

/** Size of one design unit in pixels. A split screen view is wide and low, so height counts too. */
inline double ScaleFor(double Width, double Height) { return std::clamp(std::min(Width / 1600.0, Height / 620.0), 0.5, 3.0); }

inline void DrawProgress(Painter& P, const State& St, const RiderSim::Rider& R, double W, const std::vector<double>& Others)
{
	const RiderSim::Slope::Course& Course = RiderSim::Slope::Active();
	const double Wide = 400, X0 = W / 2 - Wide / 2;
	const Rgba Panel = Fade(Ink, 0.62);
	P.Slant(W / 2 - 236, 18, 460, 102, Panel, Panel, 0.12);
	P.Write(Clock(R.Time), W / 2 - 76, 45, 42, Ice, Align::Left, Font::Black);
	P.Write(Format("%.0f m", std::max(0.0, Course.Finish - R.Pos.X)), W / 2 + 200, 48, 20, Mist, Align::Right);

	// The line is the real shape of the course, seen from the side.
	const double Top = 74, High = 32;
	const double Part = std::clamp(R.Pos.X / Course.Finish, 0.0, 1.0);
	const auto At = [&](double T)
	{
		const double U = std::clamp(T, 0.0, 1.0) * static_cast<double>(St.Profile.size() - 1);
		const size_t I = std::min(static_cast<size_t>(U), St.Profile.size() - 2);
		const double F = U - static_cast<double>(I);
		return Point{X0 + Wide * std::clamp(T, 0.0, 1.0), Top + High * (1.0 - (St.Profile[I] * (1 - F) + St.Profile[I + 1] * F))};
	};
	const int Steps = static_cast<int>(St.Profile.size()) - 1;
	for (int I = 0; I < Steps; ++I)
	{
		const double A = static_cast<double>(I) / Steps, B = static_cast<double>(I + 1) / Steps;
		const double Cut = std::clamp(Part, A, B);
		if (Cut > A) P.Line(At(A), At(Cut), 5, Mix(Sky, Mint, A), Mix(Sky, Mint, Cut));
		if (Cut < B) P.Line(At(Cut), At(B), 3, Fade(Ice, 0.35), Fade(Ice, 0.35));
	}
	const Point End = At(1);
	P.Line({End.X, End.Y - 14}, {End.X, End.Y + 5}, 3, Ice, Ice);
	const auto Marker = [&P](const Point& M, double Size, const Rgba& C)
	{
		P.Shape(std::vector<Point>{{M.X, M.Y - Size}, {M.X + Size, M.Y}, {M.X, M.Y + Size}, {M.X - Size, M.Y}}, [&C](const Point&) { return C; });
	};
	for (const double Other : Others) Marker(At(Other / Course.Finish), 6, Pink);
	Marker(At(Part), 10, Ink);
	Marker(At(Part), 7.5, Ice);
}

inline void DrawSpeed(Painter& P, const State& St, const RiderSim::Rider& R, double W, double H)
{
	const Point M{W - 140, H - 134};
	constexpr double From = 140, To = 400, Limit = 300;
	const auto Angle = [&](double Kmh) { return From + (To - From) * std::clamp(Kmh / Limit, 0.0, 1.0); };
	const Rgba Hot = R.bRush ? Pink : Coral;
	const auto SpeedColor = [&](double A)
	{
		const double T = (A - From) / (To - From);
		return T < 0.5 ? Mix(Ice, Sky, T * 2) : T < 0.7 ? Mix(Sky, Amber, (T - 0.5) * 5) : Mix(Amber, Hot, (T - 0.7) * 5);
	};
	P.Arc(M, 0, 112, 0, 360, [&](double) { return Fade(Ink, 0.62); });
	P.Arc(M, 88, 102, From, To, [](double) { return Fade(Ice, 0.14); });
	const double Now = Angle(St.ShownSpeed);
	P.Arc(M, 88, 102, From, Now, SpeedColor);
	P.Arc(M, 84, 106, Now - 1.2, Now + 1.2, [](double) { return Ice; });
	for (int Kmh = 0; Kmh <= 300; Kmh += 50)
	{
		const double A = Angle(Kmh);
		P.Line(Painter::On(M, 74, A), Painter::On(M, 83, A), 2.5, Fade(Ice, 0.6), Fade(Ice, 0.6));
	}
	P.Write(Format("%.0f", St.ShownSpeed), M.X, M.Y - 6, 72, Ice, Align::Center, Font::Black);
	P.Write("KM/H", M.X, M.Y + 36, 17, Mist, Align::Center);

	const Rgba Box = Mix(Fade(Ink, 0.75), Sky, St.Tuck);
	P.Slant(M.X - 50, M.Y + 66, 92, 28, Box, Box);
	P.Write("TUCK", M.X, M.Y + 80, 18, Mix(Mist, Ink, St.Tuck), Align::Center, Font::Black);
	if (R.Time < 12)
	{
		// Help for the first seconds only.
		P.Slant(M.X - 242, M.Y + 66, 128, 28, Fade(Ink, 0.62), Fade(Ink, 0.62));
		P.Write("W / STICK UP", M.X - 174, M.Y + 80, 15, Ice, Align::Center);
	}
}

inline void DrawBoost(Painter& P, const State& St, const RiderSim::Rider& R, double H)
{
	constexpr int Cells = 12;
	constexpr double X = 40, CellWide = 27, High = 26;
	const double Y = H - 66;
	P.Slant(26, H - 116, 374, 88, Fade(Ink, 0.62), Fade(Ink, 0.62), 0.2);

	const double Blink = 0.5 + 0.5 * std::sin(St.Clock * 9.0);
	const Rgba Label = R.bRush ? Mix(Pink, Ice, 0.4 * Blink) : R.bBoosting ? Amber : R.bBoostEmpty ? Mix(Coral, Ice, 0.5 * Blink) : Ice;
	P.Write(R.bRush ? "RUSH" : "BOOST", X + 12, H - 92, 27, Label, Align::Left, Font::Black);
	const std::string Note = R.bRush ? Format("UNLIMITED  %.1f s", R.RushLeft) : R.bBoosting ? "ON" : R.bBoostEmpty ? "EMPTY - DO TRICKS" : "SHIFT / R2";
	P.Write(Note, X + Cells * CellWide + 22, H - 91, 17, R.bRush || R.bBoosting || R.bBoostEmpty ? Label : Mist, Align::Right);

	const double Full = St.ShownBoost * Cells;
	for (int I = 0; I < Cells; ++I)
	{
		const double CellX = X + I * CellWide;
		P.Slant(CellX, Y, CellWide - 5, High, Fade(Ice, 0.13), Fade(Ice, 0.13));
		const double Part = std::clamp(Full - I, 0.0, 1.0);
		if (Part <= 0.02) continue;
		const double T = static_cast<double>(I) / (Cells - 1);
		Rgba C = R.bRush ? Mix(Hex(0xA03CFF), Pink, T) : Mix(Amber, Coral, T);
		// A light runs along the bar while boost is on.
		if (R.bRush || R.bBoosting) C = Mix(C, Ice, 0.55 * std::pow(std::max(0.0, std::sin(St.Clock * 10.0 - I * 0.7)), 3.0));
		P.Slant(CellX, Y, (CellWide - 5) * Part, High, C, C);
	}

	const double Wind = std::max({std::abs(R.WindYaw), std::abs(R.WindFlip), R.WindGrab});
	if (!R.bAir && Wind > 0.05)
	{
		const Rgba C = Wind > 0.95 ? Mix(Mint, Ice, 0.5 * Blink) : Sky;
		P.Slant(32, H - 160, 262, 34, Fade(Ink, 0.62), Fade(Ink, 0.62));
		P.Slant(170, H - 149, 110, 12, Fade(Ice, 0.15), Fade(Ice, 0.15));
		P.Slant(170, H - 149, 110 * Wind, 12, C, C);
		P.Write("TRICK CHARGE", 50, H - 143, 16, C);
	}
}

inline void DrawScore(Painter& P, const State& St)
{
	P.Slant(24, 18, 236, 102, Fade(Ink, 0.62), Fade(Ink, 0.62), 0.12);
	std::string Name = RiderSim::Slope::Active().Name;
	for (char& C : Name) C = C >= 'a' && C <= 'z' ? static_cast<char>(C - 32) : C;
	P.Write(Name, 52, 40, 19, Sky, Align::Left, Font::Black);
	P.Write(Number(static_cast<int>(std::lround(St.ShownScore))), 50, 74, 44, Mix(Ice, Mint, St.ScoreGlow), Align::Left, Font::Black);
	P.Write("SCORE", 50, 104, 15, Mist);
}

inline void DrawCombo(Painter& P, const State& St, const RiderSim::Rider& R, double W, double H)
{
	if (R.Combo <= 0) return;
	const double X = W - 270, Y = H - 362;
	const Rgba C = R.ComboFactor() >= 4 ? Pink : R.Combo > 1 ? Amber : Ice;
	P.Slant(X, Y, 226, 92, Fade(Ink, 0.70), Fade(Ink, 0.70), 0.14);
	P.Write(Format("x%.1f", R.ComboFactor()), X + 26, Y + 36, 46, C, Align::Left, Font::Black, 1.0 + 0.25 * St.ComboPulse);
	P.Write(R.Combo == 1 ? "1 TRICK" : std::to_string(R.Combo) + " TRICKS", X + 220, Y + 22, 16, Mist, Align::Right);
	P.Write(Number(R.ComboPoints), X + 220, Y + 46, 26, Ice, Align::Right, Font::Black);
	// Time to link the next trick. It stops in the air and on rails.
	const double Part = std::clamp(R.ComboLeft / std::max(0.1, R.T.ComboTime), 0.0, 1.0);
	P.Slant(X + 22, Y + 70, 194, 9, Fade(Ice, 0.15), Fade(Ice, 0.15));
	P.Slant(X + 22, Y + 70, 194 * Part, 9, Part < 0.3 ? Coral : C, Part < 0.3 ? Coral : C);
}

/** Repeatable random numbers, so that a splat keeps its shape while it is on the screen. */
class Dice
{
public:
	explicit Dice(int Seed) : N(static_cast<unsigned>(Seed) * 2654435761u + 12345u) { Roll(0, 1); Roll(0, 1); }
	double Roll(double A, double B)
	{
		N ^= N << 13; N ^= N >> 17; N ^= N << 5;
		return A + (B - A) * ((N >> 8) / 16777216.0);
	}

private:
	unsigned N;
};

/** Paint on the wall behind the letters: spray fog, a splat with drops, and drips that run down. */
inline void DrawSplat(Painter& P, Point M, double Wide, double High, const Rgba& C, double Tilt, int Seed, double Age, double Alpha)
{
	Dice D(Seed);
	const double Open = 0.35 + 0.65 * Pop(Age / 0.18);
	const auto Along = [&](double X) { return X * std::tan(Tilt * RiderSim::Rad); };
	for (int I = -2; I <= 2; ++I)
	{
		// Thin paint outside the hard edge, as from a spray can.
		const double X = I * Wide * 0.42;
		const std::vector<Point> Fog(20, Point{Wide * 0.55 * Open, High * 1.35 * Open});
		P.Blob({M.X + X * Open, M.Y + Along(X)}, Fog, Fade(C, 0.42 * Alpha), Fade(C, 0));
	}
	// Broad strokes, one after the other.
	for (int Row = 0; Row < 3; ++Row)
	{
		const double Y = (Row - 1) * High * 0.46, Shift = D.Roll(-0.08, 0.08) * Wide;
		const double In = EaseOut((Age - 0.03 * Row) / 0.16);
		const double X0 = -Wide * D.Roll(0.90, 1.04) + Shift, X1 = X0 + (2 * Wide * D.Roll(0.92, 1.02)) * In;
		const double Half = High * 0.30;
		std::vector<Point> Stroke;
		for (int I = 0; I <= 6; ++I) { const double X = X0 + (X1 - X0) * I / 6; Stroke.push_back({M.X + X, M.Y + Along(X) + Y - Half + D.Roll(-0.06, 0.06) * High * (I > 0 && I < 6 ? 0.3 : 1)}); }
		for (int I = 6; I >= 0; --I) { const double X = X0 + (X1 - X0) * I / 6 - 8; Stroke.push_back({M.X + X, M.Y + Along(X) + Y + Half}); }
		if (In <= 0.05) continue;
		P.Shape(Stroke, [&](const Point&) { return Fade(C, 0.80 * Alpha); });
		for (int I = 0; I < 9; ++I)
		{
			// Dry brush lines past the end of the stroke.
			const double LineY = Y + Half * D.Roll(-0.95, 0.95), Long = Wide * D.Roll(0.04, 0.26) * In, Thick = Half * D.Roll(0.06, 0.24);
			const double A = I % 3 == 0 ? X0 : X1 - 4, B = I % 3 == 0 ? X0 - 0.6 * Long : X1 + Long;
			P.Line({M.X + A, M.Y + Along(A) + LineY}, {M.X + B, M.Y + Along(B) + LineY}, Thick, Fade(C, 0.80 * Alpha), Fade(C, 0.25 * Alpha));
		}
	}
	for (int Side = -1; Side <= 1; Side += 2)
	{
		// A burst at each end.
		const double X = Side * Wide * 0.96;
		std::vector<Point> Edge;
		for (int I = 0; I < 40; ++I)
		{
			const double Size = High * (I % 4 == 0 ? D.Roll(0.70, 1.15) : D.Roll(0.42, 0.52)) * Open;
			Edge.push_back({Size, Size * 0.85});
		}
		P.Blob({M.X + X * Open, M.Y + Along(X)}, Edge, Fade(C, 0.92 * Alpha), Fade(C, 0.92 * Alpha));
	}
	for (int I = 0; I < 26; ++I)
	{
		const double Side = I % 2 == 0 ? 1 : -1;
		const double X = Side * Wide * D.Roll(0.75, 1.38), Y = D.Roll(-1.5, 1.5) * High;
		const double Size = D.Roll(1.5, I % 5 == 0 ? 10.0 : 4.5) * High / 60;
		P.Blob({M.X + X * Open, M.Y + Along(X) + Y * Open}, std::vector<Point>(10, Point{Size, Size}), Fade(C, 0.9 * Alpha), Fade(C, 0.9 * Alpha));
	}
	for (int I = 0; I < 7; ++I)
	{
		const double X = Wide * (-0.88 + 1.76 * (I + D.Roll(0.15, 0.85)) / 7);
		const double Thick = D.Roll(3.0, 6.5) * High / 60;
		const double Long = D.Roll(0.5, 1.5) * High * EaseOut((Age - 0.12) / D.Roll(0.7, 1.6));
		const Point Top{M.X + X, M.Y + Along(X) + High * 0.62};
		if (Long < 2) continue;
		P.Line(Top, {Top.X, Top.Y + Long}, Thick, Fade(C, 0.92 * Alpha), Fade(C, 0.92 * Alpha));
		P.Blob({Top.X, Top.Y + Long}, std::vector<Point>(12, Point{Thick * 0.75, Thick * 0.95}), Fade(C, 0.95 * Alpha), Fade(C, 0.95 * Alpha));
	}
}

/** Font size that keeps a line of marker letters inside the width. Capitals need about 0.72 of the size. */
inline double FitSize(const std::string& Words, double Wanted, double Width)
{
	return std::min(Wanted, Width / (0.72 * std::max<double>(1, static_cast<double>(Words.size()))));
}

inline void DrawTrick(Painter& P, const State::Message& M, double W, double Y)
{
	const double Out = std::clamp((M.Life - M.Age) / 0.28, 0.0, 1.0);
	const double Alpha = std::min(1.0, M.Age / 0.05) * Out;
	const double Grow = (1.0 + 0.9 * (1.0 - EaseOut(M.Age / 0.13))) * (1.0 + 0.12 * (1.0 - Out)); // It hits the wall, and grows a little when it goes.
	constexpr double Tilt = -5;
	const bool bCrash = !M.Points.empty() && M.Points[0] == '-';
	const Rgba Back = M.bBig ? Amber : bCrash ? Ink : Mix(M.C, Ink, 0.45);

	std::string First, Second;
	if (M.bBig)
	{
		// The signature name is large. The rest of the trick is a small line above it.
		FindSignature(M.Title, Second);
		First = M.Title;
		First.erase(First.find(Second), Second.size());
		while (!First.empty() && (First.back() == ' ' || First.back() == '+')) First.pop_back();
	}
	else
	{
		const auto Parts = SplitName(M.Title, 22);
		First = Parts.first;
		Second = Parts.second;
	}
	const std::string& Main = Second.empty() ? First : Second;
	const std::string Small = Second.empty() ? "" : First;
	const double Size = FitSize(Main, M.bBig ? 112 : Small.empty() ? 70 : 58, M.bBig ? 1080 : 760);
	const double SmallSize = M.bBig ? FitSize(Small, 40, 700) : FitSize(Small, 58, 760);
	const double Rows = Small.empty() ? 0 : M.bBig ? 0.12 : 0.5;
	const double Longest = std::max(static_cast<double>(Main.size()) * Size, M.bBig ? 0.0 : static_cast<double>(Small.size()) * SmallSize);
	const double Half = std::max(120.0, 0.32 * Longest);
	const double High = Size * (Small.empty() || M.bBig ? 0.62 : 0.95);
	if (M.bBig) DrawSplat(P, {W / 2 + 26, Y + 20}, Half * 0.96, High * 1.12, Violet, Tilt, M.Seed + 77, M.Age, Alpha);
	DrawSplat(P, {W / 2, Y}, Half, High, M.bBig ? Pink : bCrash ? Ink : M.C, Tilt, M.Seed, M.Age, Alpha);

	const double Line = Size * 0.92;
	P.Spray(Main, W / 2, Y + Line * Rows, Size, bCrash ? Coral : Ice, Back, Tilt, Grow, Alpha);
	if (!Small.empty()) P.Spray(Small, W / 2 - (M.bBig ? Half * 0.3 : 0), Y + (M.bBig ? -Size * 0.78 : -Line * 0.5), SmallSize, Ice, Back, Tilt, Grow, Alpha);

	// The points come a moment later, at the lower right.
	const double Late = M.Age - 0.12;
	if (!M.Points.empty() && Late > 0)
	{
		const double PointSize = M.bBig ? 84 : 54;
		const double X = W / 2 + Half * 0.72;
		P.Spray(M.Points, X, Y + High * (M.bBig ? 1.12 : 0.95) + PointSize * 0.42 + (X - W / 2) * std::tan(Tilt * RiderSim::Rad), PointSize, bCrash ? Ice : Hex(0xFFE23D), bCrash ? Coral : Ink, Tilt - 4,
			1.0 + 1.1 * (1.0 - EaseOut(Late / 0.13)), Alpha * std::min(1.0, Late / 0.05));
	}
	if (!M.Note.empty())
	{
		const double NoteX = W / 2 - Half * 0.55, NoteY = Y + High + 32;
		P.Slant(NoteX - 100, NoteY - 13, 194, 26, Fade(Ink, 0.8 * Alpha), Fade(Ink, 0.8 * Alpha));
		P.Write(M.Note, NoteX, NoteY, 17, Fade(Ice, Alpha), Align::Center);
	}
}

/** The trick that the rider does now, before it is scored. */
inline void DrawLive(Painter& P, const State& St, const RiderSim::Rider& R, double W, double Y)
{
	if (St.Live.empty()) return;
	const bool bSignature = R.bAir && RiderSim::Info(R.GrabNow).bSignature;
	const Rgba Color = bSignature ? Pink : R.Rail >= 0 ? Amber : Sky;
	const double Size = FitSize(St.Live, bSignature ? 54 : 40, 720);
	const double Half = 0.33 * Size * static_cast<double>(St.Live.size()) + 24;
	const Rgba Clear = Fade(Ink, 0), Dark = Fade(Ink, 0.55);
	P.Quad({W / 2 - Half, Y - 30}, {W / 2, Y - 30}, {W / 2, Y + 30}, {W / 2 - Half, Y + 30}, Clear, Dark, Dark, Clear);
	P.Quad({W / 2, Y - 30}, {W / 2 + Half, Y - 30}, {W / 2 + Half, Y + 30}, {W / 2, Y + 30}, Dark, Clear, Clear, Dark);
	P.Spray(St.Live, W / 2, Y, Size, Ice, Color, -3, 1.0 + 0.35 * (1.0 - EaseOut(St.LiveAge / 0.12)), 1);
	if (R.Tweak > 0.02)
	{
		// A grab that is held longer gives more points.
		P.Slant(W / 2 - 70, Y + 38, 136, 9, Fade(Ink, 0.7), Fade(Ink, 0.7));
		P.Slant(W / 2 - 70, Y + 38, 136 * std::min(1.0, R.Tweak), 9, Color, Mix(Color, Ice, 0.6));
	}
	if (bSignature)
	{
		// It only counts if the player lets go before the landing.
		const bool bNow = St.GroundIn < 0.9;
		const double Blink = bNow ? 0.5 + 0.5 * std::sin(St.Clock * 24) : 0;
		const Rgba Plate = bNow ? Mix(Coral, Amber, Blink) : Fade(Ink, 0.8);
		P.Slant(W / 2 - 170, Y + 56, 332, 34, Plate, Plate);
		P.Write(bNow ? "LET GO NOW!" : "LET GO BEFORE THE LANDING", W / 2, Y + 73, bNow ? 24 : 18, Ice, Align::Center, Font::Black);
	}
}

inline void DrawMessages(Painter& P, const State& St, const RiderSim::Rider& R, double W, double H)
{
	const double Y = std::max(202.0, 0.25 * H);
	// The name of a new trick waits until the old one is nearly gone.
	const bool bTrick = St.Trick.IsOn() && (St.Live.empty() || St.Trick.Age < 0.9);
	if (bTrick) DrawTrick(P, St.Trick, W, Y);
	else DrawLive(P, St, R, W, Y - 20);

	if (St.Landing.IsOn())
	{
		const State::Message& M = St.Landing;
		const double Out = std::clamp((M.Life - M.Age) / 0.25, 0.0, 1.0);
		const double Alpha = std::min(1.0, M.Age / 0.08) * Out;
		// At the left side, so that it never covers the trick or the course.
		const double X = 34 - 30 * (1 - EaseOut(M.Age / 0.2)), LineY = std::min(H - 200, 0.52 * H);
		P.Slant(X, LineY - 17, 330, 34, Fade(Ink, 0.75 * Alpha), Fade(Ink, 0.75 * Alpha));
		P.Slant(X, LineY - 17, 7, 34, Fade(M.C, Alpha), Fade(M.C, Alpha));
		P.Write(M.Title, X + 24, LineY, 20, Fade(M.C, Alpha), Align::Left, Font::Black);
		P.Write(M.Note, X + 324, LineY, 17, Fade(Ice, Alpha), Align::Right);
	}
}

inline void DrawCountdown(Painter& P, const State& St, double W, double H)
{
	const bool bGo = St.Countdown <= 0;
	if (bGo && St.GoAge > 0.8) return;
	const double Beat = St.CountdownTime / 3.0;
	const int Left = bGo ? 0 : std::clamp(static_cast<int>(std::ceil(St.Countdown / Beat)), 1, 3);
	const double Age = bGo ? St.GoAge : Left * Beat - St.Countdown;
	const double Out = bGo ? std::clamp((0.8 - Age) / 0.3, 0.0, 1.0) : 1.0;
	const double Size = (bGo ? 118 + 60 * EaseOut(Age / 0.5) : 112) * (0.7 + 0.3 * Pop(Age / 0.2));
	const Point M{W / 2, std::max(290.0, H * 0.42)};
	const Rgba C = bGo ? Mint : Left == 1 ? Amber : Sky;
	const auto Diamond = [&](double Radius, const Rgba& Color)
	{
		P.Shape(std::vector<Point>{{M.X, M.Y - Radius}, {M.X + Radius, M.Y}, {M.X, M.Y + Radius}, {M.X - Radius, M.Y}}, [&Color](const Point&) { return Color; });
	};
	Diamond(Size, Fade(C, 0.95 * Out));
	Diamond(Size - 9, Fade(Ink, 0.9 * Out));
	P.Write(bGo ? "GO!" : std::to_string(Left), M.X, M.Y, bGo ? 76 : 110, Fade(bGo ? C : Ice, Out), Align::Center, Font::Black, 1.5 - 0.5 * EaseOut(Age / 0.2));
}

inline void DrawFinish(Painter& P, const State& St, const RiderSim::Rider& R, double W, double H)
{
	const double Open = EaseOut(St.FinishAge / 0.35);
	const double Wide = 600, High = 356;
	const double X = W / 2 - Wide / 2 - 90 * (1 - Open), Y = std::max(136.0, H / 2 - High / 2 - 20);
	P.Slant(X, Y, Wide, High, Fade(Ink, 0.86 * Open), Fade(Ink, 0.86 * Open), 0.08);
	P.Slant(X + 24, Y, Wide - 1, 8, Fade(Sky, Open), Fade(Mint, Open), 0.08);
	P.Write("FINISH", X + 52, Y + 52, 50, Fade(Ice, Open), Align::Left, Font::Black);
	std::string Name = RiderSim::Slope::Active().Name;
	P.Write(Name, X + Wide - 26, Y + 54, 22, Fade(Sky, Open), Align::Right);

	const auto Row = [&](int Index, const char* Label, const std::string& Value, bool bMain)
	{
		// The rows come in one after the other.
		const double In = EaseOut((St.FinishAge - 0.2 - 0.08 * Index) / 0.25);
		const double RowY = Y + (bMain ? 108 + 48 * Index : 142 + 30 * Index), Shift = 40 * (1 - In);
		P.Write(Label, X + 46 + Shift - 2.6 * Index, RowY, bMain ? 22 : 18, Fade(Mist, In));
		P.Write(Value, X + Wide - 32 - 2.6 * Index + Shift, RowY, bMain ? 42 : 21, Fade(bMain ? Ice : Mist, In), Align::Right, bMain ? Font::Black : Font::Bold);
	};
	const double Count = EaseOut((St.FinishAge - 0.3) / 0.9);
	Row(0, "TIME", Clock(R.Time), true);
	Row(1, "SCORE", Number(static_cast<int>(std::lround(R.Score * Count))), true);
	Row(2, "TOP SPEED", Format("%.0f km/h", St.TopSpeed), false);
	Row(3, "LONGEST AIR", Format("%.1f s", St.LongestAir), false);
	Row(4, "TRICKS / BEST COMBO", std::to_string(St.Tricks) + "  /  " + Number(St.BestCombo), false);
	Row(5, "CRASHES", std::to_string(R.Crashes), false);
	P.Write("R  OR  TRIANGLE:  RIDE AGAIN", W / 2, Y + High - 26, 18, Fade(Ice, Open * (0.65 + 0.35 * std::sin(St.Clock * 4))), Align::Center);
}

/** Width and Height are the size of one player's view in pixels. Others = course positions of the other riders. */
inline void Build(DrawList& List, const State& St, const RiderSim::Rider& R, double Width, double Height, const std::vector<double>& Others)
{
	List.Triangles.clear();
	List.Texts.clear();
	const double S = ScaleFor(Width, Height);
	const double W = Width / S, H = Height / S;
	Painter P(List, S);
	DrawScore(P, St);
	DrawProgress(P, St, R, W, Others);
	if (R.bFinished)
	{
		DrawFinish(P, St, R, W, H);
		return;
	}
	DrawSpeed(P, St, R, W, H);
	DrawBoost(P, St, R, H);
	DrawCombo(P, St, R, W, H);
	DrawMessages(P, St, R, W, H);
	DrawCountdown(P, St, W, H);
	if (R.Rail >= 0)
	{
		P.Slant(W / 2 - 280, H - 84, 552, 40, Fade(Ink, 0.70), Fade(Ink, 0.70));
		P.Slant(W / 2 - 280, H - 84, 8, 40, Amber, Amber);
		P.Write("RAIL", W / 2 - 252, H - 64, 22, Amber, Align::Left, Font::Black);
		P.Write(R.Charge > 0 ? "RELEASE JUMP" : "STEER: SLIDE    W / S: PRESS    JUMP + SPIN: OFF", W / 2 + 262, H - 64, 18, Ice, Align::Right);
	}
}
}
