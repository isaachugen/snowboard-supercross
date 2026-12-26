#pragma once

// Particles for snow, sparks, wind and glow. Plain C++ with no Unreal types, tested by Tests/run.sh.
// Units: metres, seconds. It reads only public fields of RiderSim::Rider.

#include "RiderSim.h"
#include "SnowRibbon.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace SnowFx
{
using RiderSim::Vec;

inline Vec Cross(const Vec& A, const Vec& B)
{
	return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X};
}

/** One mesh section each. The number of quads never changes, so a section never needs new memory. */
enum Layer : int
{
	Snow,    // Spray, bursts and trails.                  Material M_FxSnow.
	Hot,     // Glow ribbons first, then sparks.           Material M_FxStreak with gain.
	Glow,    // Soft light points in boost and Rush.       Material M_FxGlow.
	Shadow,  // Soft shadow below a rider in the air.      Material M_FxShadow.
	Flakes,  // Falling and blowing snow, own camera only. Material M_FxSnow.
	Wind,    // Speed lines, own camera only.              Material M_FxStreak.
	Target,  // Ring where the rider will land, own camera only. Material M_FxShadow.
	LayerCount
};
constexpr int RibbonPoints = 26;
constexpr int RibbonQuads = 2 * (RibbonPoints - 1);
constexpr int FlakeCount = 240;
constexpr int DriftCount = 60;
constexpr int ShadowCells = 6;  // The shadow is a small grid, so that it follows the shape of the snow.
constexpr int RingQuads = 40;
/** Hard limits. When a layer is full, new particles are dropped. */
constexpr std::array<int, LayerCount> Capacity = {6000, RibbonQuads + 150, 90, ShadowCells * ShadowCells, FlakeCount + DriftCount, 36, RingQuads};

struct Color { float R = 1, G = 1, B = 1; };
struct Vertex { float X = 0, Y = 0, Z = 0, R = 0, G = 0, B = 0, A = 0; };
struct View { Vec Pos, Forward{1, 0, 0}, Right{0, 1, 0}, Up{0, 0, 1}; };

struct Particle
{
	Vec Pos, Vel;
	Color Tint;
	double Age = 0, Life = 1;
	double Size0 = 0.1, Size1 = 0.1; // Radius at the start and the end.
	double Alpha = 1, FadeIn = 0.05;
	double Gravity = 0, Drag = 0;
	double Angle = 0, Turn = 0;
	double Stretch = 0;              // Seconds of movement that the sprite covers. 0 = round.
	double FloorZ = -1e9, FloorX = 0, FloorY = 0; // Plane of the snow: Z = FloorZ + FloorX * X + FloorY * Y.
};

/** A fixed block of particles. A removed particle is replaced by the last one. */
class Pool
{
public:
	explicit Pool(int Limit) : Items(static_cast<size_t>(Limit)) {}
	int Num() const { return Count; }
	int Max() const { return static_cast<int>(Items.size()); }
	void Clear() { Count = 0; }
	const Particle& operator[](int I) const { return Items[static_cast<size_t>(I)]; }

	bool Add(const Particle& P)
	{
		if (Count >= Max()) return false;
		Items[static_cast<size_t>(Count++)] = P;
		return true;
	}

	void Step(double Dt)
	{
		for (int I = 0; I < Count;)
		{
			Particle& P = Items[static_cast<size_t>(I)];
			P.Age += Dt;
			if (P.Age >= P.Life)
			{
				P = Items[static_cast<size_t>(--Count)];
				continue;
			}
			P.Vel = P.Vel * std::exp(-P.Drag * Dt);
			P.Vel.Z -= P.Gravity * Dt;
			P.Pos = P.Pos + P.Vel * Dt;
			P.Angle += P.Turn * Dt;
			const double Floor = P.FloorZ + P.FloorX * P.Pos.X + P.FloorY * P.Pos.Y;
			if (P.Pos.Z < Floor)
			{
				// Snow stays where it falls.
				P.Pos.Z = Floor;
				P.Vel = P.Vel * std::exp(-9.0 * Dt);
				P.Vel.Z = std::max(P.FloorX * P.Vel.X + P.FloorY * P.Vel.Y, P.Vel.Z); // Along the slope, not level: level snow would float away from it.
			}
			++I;
		}
	}

private:
	std::vector<Particle> Items;
	int Count = 0;
};

class System
{
public:
	/** Part of the normal number of particles. Use less in split screen. */
	double Density = 1.0;

	System() : Spray(Capacity[Snow]), Sparks(Capacity[Hot] - RibbonQuads), Motes(Capacity[Glow]), Drifts(DriftCount), Lines(Capacity[Wind])
	{
		for (int L = 0; L < LayerCount; ++L) Vertices[static_cast<size_t>(L)].resize(static_cast<size_t>(Capacity[static_cast<size_t>(L)]) * 4);
	}

	const std::vector<Vertex>& Get(Layer L) const { return Vertices[L]; }
	int Live(Layer L) const { return Used[L]; }
	double Carve() const { return CarveNow; }

	/** Texture position of a quad corner. It never changes. */
	static void Corner(int LayerIndex, int Quad, int Index, float& U, float& V)
	{
		U = Index == 1 || Index == 2 ? 1.0f : 0.0f;
		V = Index >= 2 ? 1.0f : 0.0f;
		if (LayerIndex == Shadow)
		{
			U = (static_cast<float>(Quad % ShadowCells) + U) / ShadowCells;
			V = (static_cast<float>(Quad / ShadowCells) + V) / ShadowCells;
		}
		// Ribbons and the ring do not become thin at the ends of each quad, so U stays in the middle.
		else if (LayerIndex == Target || (LayerIndex == Hot && Quad < RibbonQuads)) U = 0.5f;
	}

	/** Where and when the rider touches the snow again, without more input. */
	static bool FindLanding(const RiderSim::Rider& R, Vec& Place, double& Seconds, int* Below = nullptr)
	{
		constexpr double Dt = 0.05;
		Vec P = R.Pos, V = R.Vel;
		int Tunnel = R.Tunnel;
		for (Seconds = Dt; Seconds < 8; Seconds += Dt)
		{
			V.Z -= (V.Z > 0 ? R.T.GravityUp : R.T.GravityDown) * Dt;
			if (V.Size() > R.T.MaxSpeed) V = V.Unit() * R.T.MaxSpeed;
			const Vec Old = P;
			P = P + V * Dt;
			Tunnel = RiderSim::Slope::NextTunnel(Tunnel, Old, P);
			RiderSim::Slope::HoldInTunnel(Tunnel, P, V, Dt);
			const double Ground = RiderSim::Slope::GroundHeight(Tunnel, P.X, P.Y);
			if (P.Z > Ground) continue;
			Place = P - V * std::min(Dt, (Ground - P.Z) / std::max(5.0, -V.Z));
			Place.Z = RiderSim::Slope::GroundHeight(Tunnel, Place.X, Place.Y);
			if (Below) *Below = Tunnel;
			return true;
		}
		return false;
	}

	/** 1 = the rider is in an ice tunnel. */
	double InTunnel() const { return Roof; }

	void Step(const RiderSim::Rider& R, const View& Camera, double Dt)
	{
		Eye = Camera;
		Dt = std::clamp(Dt, 0.0, 0.05);
		if (!bStarted || R.Time < LastTime || (R.Pos - LastPos).Size() > 25.0) Reset(R);
		if (Dt > 0)
		{
			// Game speed in the debug menu: the clock of the rider shows how fast the run goes.
			const double Raw = R.bFinished || R.Time <= 0 ? 1.0 : std::clamp((R.Time - LastTime) / Dt, 0.0, 2.0);
			Rate += (Raw - Rate) * std::min(1.0, 6.0 * Dt);
			Dt *= Rate;
			Emit(R, Dt);
			for (Pool* P : {&Spray, &Sparks, &Motes, &Drifts, &Lines}) P->Step(Dt);
			StepFlakes(Dt);
			Roof += ((SnowRibbon::TunnelBelow(R) >= 0 ? 1.0 : 0.0) - Roof) * std::min(1.0, 7.0 * Dt);
			if (const int Tunnel = SnowRibbon::TunnelBelow(R); Tunnel >= 0)
			{
				const TunnelMesh::Tone L = TunnelMesh::Arrives(TunnelMesh::PlanOf(Tunnel), R.Pos + Vec{0, 0, 0.8}, {0, 0, 1});
				const auto Soft = [](double V) { return static_cast<float>(std::clamp(0.12 + 0.95 * V, 0.0, 1.0)); };
				RoofLight = {Soft(L.R), Soft(L.G), Soft(L.B)};
			}
			StepRibbon(R, Dt);
			const bool bShow = R.bAir && R.AirTime > 0.15;
			MarkerAlpha += ((bShow ? 1.0 : 0.0) - MarkerAlpha) * std::min(1.0, (bShow ? 8.0 : 20.0) * Dt);
		}
		Remember(R);
		Build();
		BuildGround(R);
		Clean();
	}

private:
	double Rand()
	{
		Seed ^= Seed << 13; Seed ^= Seed >> 17; Seed ^= Seed << 5;
		return (Seed >> 8) / 16777216.0;
	}
	double Rand(double A, double B) { return A + (B - A) * Rand(); }

	/** Whole number of particles for this step. The rest is kept for the next step. */
	int Owed(double& Rest, double PerSecond, double Dt)
	{
		Rest += PerSecond * Density * Dt;
		const int N = static_cast<int>(Rest);
		Rest -= N;
		return std::min(N, 260);
	}

	void Remember(const RiderSim::Rider& R)
	{
		LastTime = R.Time;
		LastPos = R.Pos;
		LastHeading = R.Heading;
		LastCrashes = R.Crashes;
		bLastAir = R.bAir;
	}

	void Reset(const RiderSim::Rider& R)
	{
		for (Pool* P : {&Spray, &Sparks, &Motes, &Drifts, &Lines}) P->Clear();
		RibbonAge.fill(1e9);
		RibbonStep = 0;
		TurnRate = CarveNow = Heat = MarkerAlpha = Roof = 0;
		Rate = 1;
		for (Vec& F : Flake)
		{
			F = Eye.Pos + Vec{Rand(-BoxSide, BoxSide), Rand(-BoxSide, BoxSide), Rand(-BoxHigh, BoxHigh)};
		}
		bStarted = true;
		Remember(R);
	}

	/** The snow below the rider as a plane. One height lookup is enough for all particles of a frame. */
	void SetFloor(Particle& P) const { P.FloorZ = PlaneZ; P.FloorX = PlaneX; P.FloorY = PlaneY; }

	/** Fine cloud of snow: large, soft and light. */
	void Puff(const Vec& Pos, const Vec& Vel, double Size, double Grow, double Alpha, double Life)
	{
		Particle P;
		P.Pos = Pos;
		P.Vel = Vel;
		P.Size0 = Size;
		P.Size1 = Size * Grow;
		P.Alpha = Alpha;
		P.Life = Life;
		P.Drag = 1.6;
		P.Gravity = 5.0;
		P.Angle = Rand(0, 2 * RiderSim::Pi);
		P.Turn = Rand(-1.2, 1.2);
		const float Shade = static_cast<float>(Rand(0.80, 1.0));
		P.Tint = {0.98f * Shade, 0.99f * Shade, Shade};
		SetFloor(P);
		Spray.Add(P);
	}

	/** Small grain that flies in a clear arc. */
	void Grain(const Vec& Pos, const Vec& Vel, double Size, double Life)
	{
		Particle P;
		P.Pos = Pos;
		P.Vel = Vel;
		P.Size0 = Size;
		P.Size1 = Size * 0.6;
		P.Alpha = 0.95;
		P.FadeIn = 0.01;
		P.Life = Life;
		P.Drag = 0.5;
		P.Gravity = 17.0;
		P.Stretch = 0.012;
		P.Tint = Rand() < 0.35 ? Color{0.66f, 0.78f, 0.95f} : Color{0.97f, 0.99f, 1.0f};
		SetFloor(P);
		Spray.Add(P);
	}

	void Emit(const RiderSim::Rider& R, double Dt)
	{
		const double Speed = R.Vel.Size();
		const double Fast = std::clamp((Speed - 6.0) / 34.0, 0.0, 1.3);
		const bool bSnow = !R.bAir && R.Rail < 0;
		const Vec N = R.GroundUp();
		PlaneX = -N.X / N.Z;
		PlaneY = -N.Y / N.Z;
		PlaneZ = R.Ground(R.Pos.X, R.Pos.Y) - PlaneX * R.Pos.X - PlaneY * R.Pos.Y;

		const Vec Move = R.Pos - LastPos;
		// The board as the player sees it: in a hard turn it stands more across the path.
		const double Slip = bSnow ? SnowRibbon::SlipAngle(R.Heading, R.Vel) : 0.0, Shown = SnowRibbon::ShownSlip(Slip);
		const double Drift = bSnow ? std::abs(std::sin(Shown * RiderSim::Rad)) : 0.0;
		const double Extra = (Shown - Slip) * RiderSim::Rad;
		const Vec Ahead = R.Forward();
		const Vec F = Ahead * std::cos(Extra) + Cross(N, Ahead).Unit() * std::sin(Extra);
		const Vec Side = Cross(N, F).Unit(); // To the right of the board.
		const double Turned = bSnow && !bLastAir && Dt > 1e-6 ? (R.Heading - LastHeading) * RiderSim::Rad / Dt : 0.0;
		TurnRate += (std::clamp(Turned, -3.0, 3.0) - TurnRate) * std::min(1.0, 14.0 * Dt);
		CarveNow = bSnow ? std::clamp(std::abs(TurnRate) * Speed / 36.0, 0.0, 1.25) : 0.0;

		// A point on the path since the last frame, so that the spray has no gaps at high speed.
		const auto OnPath = [&](double Along) { return LastPos + Move * Rand() + F * Along + N * 0.08; };

		if (bSnow && R.CrashLeft <= 0 && Speed > 4)
		{
			// The snow goes to the outside of the turn, up and a little back from the rider.
			const double Out = TurnRate > 0 ? -1.0 : 1.0;
			const double Power = std::min(1.5, CarveNow * Fast * (1.0 + 0.9 * Drift));
			// The edge does not cut evenly, so the sheet of snow has thick and thin parts, like fingers.
			Way += Move.Size();
			const double Finger = 0.55 + 0.9 * RiderSim::Slope::Patches(Way / 1.3 + 40, 7.5);
			// Many thin clouds make one dense veil without visible balls. Fine grains fly in it.
			// One sheet: what goes far to the side also goes high. The rear foot throws more than the front foot.
			for (int I = Owed(PuffRest, 3000 * Power * Finger, Dt); I > 0; --I)
			{
				const double Far = Rand(), Rise = 0.55 + 0.45 * Rand();
				Puff(OnPath(0.6 - 1.4 * std::sqrt(Rand())) + Side * (0.14 * Out), R.Vel * Rand(0.68, 0.90)
					+ (Side * (Out * (1.0 + 4.4 * Far)) + N * ((0.8 + 5.2 * Far) * Rise)) * ((0.35 + 0.65 * Power) * (0.7 + 0.3 * Finger)),
					Rand(0.07, 0.13), Rand(1.8, 2.8), Rand(0.24, 0.44), Rand(0.35, 0.75));
			}
			for (int I = Owed(GrainRest, 3600 * Power * Finger, Dt); I > 0; --I)
			{
				const double Far = Rand();
				Grain(OnPath(Rand(-0.8, 0.7)) + Side * (0.14 * Out), R.Vel * Rand(0.70, 0.96)
					+ (Side * (Out * (1.2 + 6.0 * Far)) + N * ((1.0 + 6.8 * Far) * Rand(0.5, 1.1))) * (0.4 + 0.6 * Power), Rand(0.007, 0.020), Rand(0.30, 0.75));
			}
			// Fast and straight, only a little snow leaves both sides of the board. It goes about 30 cm high.
			const double Cut = std::clamp((Speed - 13.0) / 27.0, 0.0, 1.2) * (R.bTucked ? 0.8 : 1.0);
			for (const double Edge : {-1.0, 1.0})
			{
				// In a turn, the inner side is in the air.
				const double Part = Cut * (Edge == Out ? 1.0 : std::max(0.0, 1.0 - 1.6 * CarveNow));
				double& Rest = Edge < 0 ? LeftRest : RightRest;
				for (int I = Owed(Rest, 680 * Part * Finger, Dt); I > 0; --I)
				{
					const double Far = Rand();
					const Vec At = OnPath(0.55 - 1.2 * Rand()) + Side * (0.13 * Edge);
					const Vec Throw = R.Vel * Rand(0.66, 0.88) + (Side * (Edge * (0.6 + 2.2 * Far)) + N * (0.4 + 1.2 * Far * Rand(0.4, 1.0))) * (0.6 + 0.4 * Part);
					if (I % 2 == 0) Puff(At, Throw, Rand(0.025, 0.06), Rand(2.0, 3.6), Rand(0.16, 0.34), Rand(0.20, 0.45));
					else Grain(At, Throw + N * Rand(0.0, 1.2), Rand(0.008, 0.022), Rand(0.20, 0.40));
				}
			}
			// The tail always lifts a little snow. In a tuck it is a thin, long trail.
			for (int I = Owed(TailRest, (R.bTucked ? 420 : 300) * Fast, Dt); I > 0; --I)
			{
				Puff(OnPath(-0.8) + Side * Rand(-0.12, 0.12), R.Vel * (R.bTucked ? 0.72 : 0.7) + Side * Rand(-0.6, 0.6) + N * Rand(0.3, 1.3),
					Rand(0.03, 0.06), Rand(2.5, 4.0), (R.bTucked ? 0.20 : 0.13) * Rand(0.6, 1.4), (R.bTucked ? 0.9 : 0.6) * Rand(0.6, 1.0)); // Many thin clouds: no separate balls.
			}
		}

		const bool bCrashed = R.Crashes > LastCrashes;
		if (bCrashed || (bLastAir && bSnow && R.Impact > 0.08))
		{
			Burst(R, N, bCrashed ? 1.3 : R.Impact);
		}
		if (R.CrashLeft > 0 && bSnow)
		{
			// The rider slides and throws snow to all sides.
			for (int I = Owed(PuffRest, 14 * Speed, Dt); I > 0; --I)
			{
				Puff(OnPath(Rand(-0.7, 0.7)) + Side * Rand(-0.6, 0.6), R.Vel * Rand(0.4, 0.9) + Side * Rand(-3, 3) + N * Rand(1.0, 4.5),
					Rand(0.14, 0.3), 4.0, Rand(0.3, 0.5), Rand(0.5, 1.0));
			}
		}

		if (R.Rail >= 0)
		{
			for (int I = Owed(SparkRest, 170, Dt); I > 0; --I)
			{
				Particle P;
				P.Pos = LastPos + Move * Rand() + F * Rand(-0.7, 0.1) + Vec{0, 0, 0.04};
				P.Vel = R.Vel * Rand(0.55, 0.95) + Vec{0, Rand(-4.0, 4.0), Rand(-1.0, 4.5)};
				P.Life = Rand(0.18, 0.5);
				P.Size0 = Rand(0.012, 0.028);
				P.Size1 = 0.006;
				P.Gravity = 14;
				P.Drag = 0.8;
				P.FadeIn = 0;
				P.Stretch = 0.045;
				P.Tint = Rand() < 0.4 ? Color{1.0f, 0.85f, 0.5f} : Color{1.0f, 0.42f, 0.08f};
				SetFloor(P);
				Sparks.Add(P);
			}
		}

		// Light points fly off the board in boost, and also in the air during a Rush.
		const bool bHot = R.bBoosting || R.bRush;
		if (bHot && R.CrashLeft <= 0)
		{
			for (int I = Owed(MoteRest, R.bRush ? 75 : 50, Dt); I > 0; --I)
			{
				Particle P;
				P.Pos = LastPos + Move * Rand() + F * Rand(-0.9, 0.2) + Side * Rand(-0.25, 0.25) + N * 0.15;
				P.Vel = R.Vel * Rand(0.5, 0.8) + Side * Rand(-1.6, 1.6) + N * Rand(0.4, 3.0);
				P.Life = Rand(0.3, 0.75);
				P.Size0 = Rand(0.035, 0.08);
				P.Size1 = 0.01;
				P.Drag = 1.2;
				P.Alpha = 0.9;
				P.Tint = HotTint(R);
				Motes.Add(P);
			}
		}

		// Low clouds that the wind moves over the snow, near the path ahead.
		for (int I = Owed(DriftRest, R.Tunnel >= 0 ? 0 : 16, Dt); I > 0; --I)
		{
			Particle P;
			const double X = R.Pos.X + Rand(4.0, 26.0) + 0.7 * R.Vel.X;
			const double Y = R.Pos.Y + Rand(-16.0, 16.0) + 0.7 * R.Vel.Y;
			P.Pos = {X, Y, RiderSim::Slope::Height(X, Y) + Rand(0.15, 0.5)};
			P.Vel = Breeze * Rand(1.6, 2.8);
			P.Life = Rand(1.2, 2.2);
			P.Size0 = Rand(0.7, 1.3);
			P.Size1 = P.Size0 * 1.8;
			P.FadeIn = 0.4;
			P.Alpha = Rand(0.06, 0.14);
			P.Stretch = 0.9;
			P.Tint = {0.90f, 0.95f, 1.0f};
			Drifts.Add(P);
		}

		// Speed lines around the direction of travel. The middle of the picture stays clear.
		const double Rush = std::clamp((Speed * 3.6 - 135.0) / 110.0, 0.0, 1.0) + (R.bBoosting && Speed > 20 ? 0.25 : 0.0);
		for (int I = Owed(LineRest, 60 * Rush, Dt); I > 0; --I)
		{
			const double Angle = Rand(0, 2 * RiderSim::Pi);
			const double Radius = Rand(3.4, 7.5);
			Particle P;
			P.Pos = Eye.Pos + R.Vel.Unit() * Rand(24.0, 40.0) + Eye.Right * (std::cos(Angle) * Radius * 1.5) + Eye.Up * (std::sin(Angle) * Radius);
			P.Vel = R.Vel * -0.12;
			P.Life = std::max(0.2, 42.0 / std::max(20.0, Speed));
			P.Size0 = P.Size1 = Rand(0.010, 0.022);
			P.Alpha = std::min(0.75, 0.25 + 0.5 * Rush);
			P.FadeIn = 0.1;
			P.Stretch = Rand(0.35, 0.7);
			P.Tint = {0.62f, 0.78f, 1.0f}; // A little blue, so that the lines also show on snow.
			Lines.Add(P);
		}
	}

	void Burst(const RiderSim::Rider& R, const Vec& N, double Strength)
	{
		const Vec Along = (R.Vel - N * R.Vel.Dot(N));
		const Vec A = Along.Unit(), B = Cross(N, A).Unit();
		const auto Ring = [&](double Low, double High)
		{
			const double Angle = Rand(0, 2 * RiderSim::Pi);
			return (A * (0.6 * std::cos(Angle)) + B * std::sin(Angle)) * (Rand(Low, High) * (0.4 + 0.6 * Strength));
		};
		for (int I = static_cast<int>((25 + 85 * Strength) * Density); I > 0; --I)
		{
			Puff(R.Pos + N * 0.1 + Ring(0.1, 0.9), Along * Rand(0.55, 0.85) + Ring(2.0, 9.0) + N * (Rand(0.5, 9.0) * (0.35 + 0.65 * Strength)),
				Rand(0.14, 0.32), Rand(2.0, 3.8), Rand(0.40, 0.75), Rand(0.55, 1.25));
		}
		for (int I = static_cast<int>((30 + 130 * Strength) * Density); I > 0; --I)
		{
			Grain(R.Pos + N * 0.1 + Ring(0.1, 0.8), Along * Rand(0.6, 0.95) + Ring(2.0, 11.0) + N * (Rand(1.0, 12.0) * (0.35 + 0.65 * Strength)),
				Rand(0.02, 0.07), Rand(0.5, 1.1));
		}
	}

	static Color HotTint(const RiderSim::Rider& R) { return R.bRush ? Color{1.0f, 0.03f, 0.35f} : Color{1.0f, 0.27f, 0.01f}; }

	void StepFlakes(double Dt)
	{
		const auto Wrap = [](double& Value, double Middle, double Half)
		{
			const double Off = Value - Middle;
			if (std::abs(Off) > Half) Value = Middle + Off - 2 * Half * std::floor((Off + Half) / (2 * Half));
		};
		const Vec Middle = Eye.Pos + Eye.Forward * (0.6 * BoxSide);
		CameraVel = LastEye.Size() > 0 && Dt > 1e-6 ? (Eye.Pos - LastEye) * (1.0 / Dt) : Vec{};
		if (CameraVel.Size() > 120) CameraVel = {};
		LastEye = Eye.Pos;
		for (size_t I = 0; I < Flake.size(); ++I)
		{
			const double Weight = 0.7 + 0.6 * static_cast<double>(I % 7) / 6.0;
			Flake[I] = Flake[I] + (Breeze + Vec{0, 0, -1.6 * Weight}) * Dt;
			Wrap(Flake[I].X, Middle.X, BoxSide);
			Wrap(Flake[I].Y, Middle.Y, BoxSide);
			Wrap(Flake[I].Z, Middle.Z, BoxHigh);
		}
	}

	void StepRibbon(const RiderSim::Rider& R, double Dt)
	{
		const bool bHot = (R.bBoosting || R.bRush) && R.CrashLeft <= 0;
		Heat += ((bHot ? 1.0 : 0.0) - Heat) * std::min(1.0, (bHot ? 12.0 : 5.0) * Dt);
		if (bHot) RibbonTint = HotTint(R);
		const Vec F = R.bAir ? R.Vel.Unit() : R.Forward();
		const Vec Side = Vec{-F.Y, F.X, 0}.Unit();
		const Vec Tail = R.Pos - F * 0.7 + Vec{0, 0, 0.12};
		for (double& A : RibbonAge) A += Dt;
		// Point 0 is always at the board. A new point starts after each fixed distance.
		RibbonStep += (R.Pos - LastPos).Size();
		if (RibbonStep > 0.7)
		{
			RibbonStep = 0;
			for (size_t I = RibbonPoints - 1; I > 0; --I)
			{
				RibbonPos[I] = RibbonPos[I - 1];
				RibbonSide[I] = RibbonSide[I - 1];
				RibbonAge[I] = RibbonAge[I - 1];
				RibbonHeat[I] = RibbonHeat[I - 1];
			}
		}
		RibbonPos[0] = Tail;
		RibbonSide[0] = Side;
		RibbonAge[0] = 0;
		RibbonHeat[0] = Heat;
	}

	void Build()
	{
		Used.fill(0);
		for (int I = 0; I < Spray.Num(); ++I) Quad(Snow, Spray[I], {});
		BuildRibbon();
		for (int I = 0; I < Sparks.Num(); ++I) Quad(Hot, Sparks[I], {});
		for (int I = 0; I < Motes.Num(); ++I) Quad(Glow, Motes[I], {});

		const int Falling = static_cast<int>(FlakeCount * std::clamp(Density, 0.0, 1.0));
		for (int I = 0; I < Falling; ++I)
		{
			Particle P;
			P.Pos = Flake[static_cast<size_t>(I)];
			P.Vel = Breeze + Vec{0, 0, -1.6};
			P.Size0 = P.Size1 = 0.014 + 0.018 * static_cast<double>(I % 5) / 4.0;
			P.Age = 0.5;
			P.FadeIn = 0;
			P.Stretch = 0.011; // About the time that a camera shutter is open.
			P.Alpha = 0.85 * (1 - 0.9 * Roof) * std::clamp((P.Pos - Eye.Pos).Dot(Eye.Forward) * 0.5 - 0.6, 0.0, 1.0) * std::clamp((1.6 * BoxSide - (P.Pos - Eye.Pos).Size()) / 5.0, 0.0, 1.0);
			Quad(Flakes, P, CameraVel);
		}
		for (int I = 0; I < Drifts.Num(); ++I) Quad(Flakes, Drifts[I], {});
		for (int I = 0; I < Lines.Num(); ++I) Quad(Wind, Lines[I], {});
	}

	/** Quads without a particle have no area. They stay near the rider, so that the bounds stay small. */
	void Clean()
	{
		Vertex Empty;
		Empty.X = static_cast<float>(LastPos.X);
		Empty.Y = static_cast<float>(LastPos.Y);
		Empty.Z = static_cast<float>(LastPos.Z);
		for (size_t L = 0; L < LayerCount; ++L)
		{
			std::fill(Vertices[L].begin() + Used[L] * 4, Vertices[L].end(), Empty);
		}
	}

	/** The visible floor of a tunnel is a little lower than the riding height. */
	static Vec OnSnow(int Tunnel, double X, double Y, double Lift) { return {X, Y, RiderSim::Slope::GroundHeight(Tunnel, X, Y) + Lift - (Tunnel >= 0 ? 0.08 : 0.0)}; }

	/** The shadow is directly below the rider. The ring is at the landing point and closes as the rider comes down. */
	void BuildGround(const RiderSim::Rider& R)
	{
		if (MarkerAlpha < 0.02 || !R.bAir) return;
		const double High = std::max(0.0, R.Pos.Z - R.Ground(R.Pos.X, R.Pos.Y));
		const double Half = 1.1 + 0.05 * std::min(20.0, High);
		std::array<Vec, (ShadowCells + 1) * (ShadowCells + 1)> Grid;
		for (int I = 0; I <= ShadowCells; ++I)
		{
			for (int J = 0; J <= ShadowCells; ++J)
			{
				Grid[static_cast<size_t>(I * (ShadowCells + 1) + J)] = OnSnow(R.Tunnel, R.Pos.X + Half * (2.0 * J / ShadowCells - 1), R.Pos.Y + Half * (2.0 * I / ShadowCells - 1), 0.10);
			}
		}
		const double Dark = MarkerAlpha * (0.72 - 0.018 * std::min(20.0, High));
		for (int I = 0; I < ShadowCells; ++I)
		{
			for (int J = 0; J < ShadowCells; ++J)
			{
				const size_t A = static_cast<size_t>(I * (ShadowCells + 1) + J), B = A + ShadowCells + 1;
				PutQuad(Shadow, {Grid[A], Grid[A + 1], Grid[B + 1], Grid[B]}, {0.02f, 0.05f, 0.12f}, Dark);
			}
		}

		Vec Place;
		double Seconds = 0;
		int Below = -1;
		if (!FindLanding(R, Place, Seconds, &Below)) return;
		const double Radius = 1.0 + 1.6 * std::min(2.5, Seconds);
		const double Wide = 0.20 + 0.006 * (Place - Eye.Pos).Size();
		const Color Tint = Seconds < 0.5 ? Color{1.0f, 0.20f, 0.02f} : Color{0.0f, 0.24f, 0.85f};
		for (int I = 0; I < RingQuads; ++I)
		{
			const auto At = [&](int Step, double Size)
			{
				const double A = 2 * RiderSim::Pi * Step / RingQuads;
				return OnSnow(Below, Place.X + Size * std::cos(A), Place.Y + Size * std::sin(A), 0.14);
			};
			PutQuad(Target, {At(I, Radius - Wide), At(I + 1, Radius - Wide), At(I + 1, Radius + Wide), At(I, Radius + Wide)}, Tint, 0.85 * MarkerAlpha);
		}
	}

	void PutQuad(Layer L, const std::array<Vec, 4>& Corners, const Color& Tint, double Alpha)
	{
		if (Used[L] >= Capacity[L]) return;
		Vertex* Out = &Vertices[L][static_cast<size_t>(Used[L]++) * 4];
		for (size_t I = 0; I < 4; ++I) Put(Out[I], Corners[I], Tint, Alpha);
	}

	static void Put(Vertex& Out, const Vec& P, const Color& C, double Alpha)
	{
		Out = {static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z), C.R, C.G, C.B, static_cast<float>(std::clamp(Alpha, 0.0, 1.0))};
	}

	void Quad(Layer L, const Particle& P, const Vec& Relative)
	{
		const Vec To = P.Pos - Eye.Pos;
		const double Depth = To.Dot(Eye.Forward);
		const double Part = P.Age / P.Life;
		const double Size = P.Size0 + (P.Size1 - P.Size0) * std::sqrt(Part);
		// Large sprites fade out before they reach the camera. They must not hide the course.
		const double Near = std::clamp((Depth - 0.6) / (0.8 + 5.0 * Size), 0.0, 1.0);
		const double In = P.FadeIn > 0 ? std::min(1.0, P.Age / P.FadeIn) : 1.0;
		const double Alpha = P.Alpha * In * Near * (1.0 - Part * Part);
		if (Alpha < 0.004 || Used[L] >= Capacity[L]) return;

		Vec A, B;
		const Vec Motion = P.Vel - Relative;
		const Vec Look = To.Unit();
		const Vec Flat = Motion - Look * Motion.Dot(Look);
		if (P.Stretch > 0 && Flat.Size() * P.Stretch > 0.2 * Size)
		{
			// Long in the direction of movement, as in a photo. The full 3D length keeps the perspective of long lines.
			const Vec Dir = Motion.Unit();
			A = Dir * (Size + 0.5 * Motion.Size() * P.Stretch);
			B = Cross(Look, Dir).Unit() * Size;
		}
		else
		{
			const double C = std::cos(P.Angle) * Size, S = std::sin(P.Angle) * Size;
			A = Eye.Right * C + Eye.Up * S;
			B = Eye.Up * C - Eye.Right * S;
		}
		Vertex* Out = &Vertices[L][static_cast<size_t>(Used[L]++) * 4];
		const std::array<Vec, 4> Corners = {P.Pos - A - B, P.Pos + A - B, P.Pos + A + B, P.Pos - A + B};
		for (size_t I = 0; I < 4; ++I)
		{
			Color Tint = P.Tint;
			if (L == Snow && Roof > 0.01)
			{
				const float Dim = static_cast<float>(Roof);
				Tint.R *= 1 + (RoofLight.R - 1) * Dim;
				Tint.G *= 1 + (RoofLight.G - 1) * Dim;
				Tint.B *= 1 + (RoofLight.B - 1) * Dim;
			}
			if (L == Snow && P.Stretch <= 0)
			{
				// The lower half of a cloud is in shadow. This shows its shape on white snow.
				const double Up = std::clamp(0.5 + 0.5 * (Corners[I].Z - P.Pos.Z) / (1.4 * Size), 0.0, 1.0);
				Tint.R *= static_cast<float>(0.60 + 0.40 * Up);
				Tint.G *= static_cast<float>(0.70 + 0.30 * Up);
				Tint.B *= static_cast<float>(0.84 + 0.16 * Up);
			}
			Put(Out[I], Corners[I], Tint, Alpha);
		}
	}

	void BuildRibbon()
	{
		Vertex* Out = Vertices[Hot].data();
		Used[Hot] = RibbonQuads;
		for (int Edge = 0; Edge < 2; ++Edge)
		{
			for (size_t I = 0; I + 1 < RibbonPoints; ++I, Out += 4)
			{
				const auto At = [&](size_t J, Vec& Left, Vec& Right, double& Alpha)
				{
					const double Age = RibbonAge[J];
					const double Fade = std::max(0.0, 1.0 - static_cast<double>(J) / (RibbonPoints - 1)) * std::clamp(1.0 - Age / 0.55, 0.0, 1.0);
					const double Close = std::clamp(((RibbonPos[J] - Eye.Pos).Dot(Eye.Forward) - 2.0) / 3.5, 0.0, 1.0);
					Alpha = Age > 1e6 ? 0.0 : 0.9 * RibbonHeat[J] * Fade * Close;
					const Vec Middle = RibbonPos[J] + RibbonSide[J] * ((Edge == 0 ? -1.0 : 1.0) * (0.16 + 0.25 * Age)) + Vec{0, 0, 0.5 * Age};
					const Vec Next = J + 1 < RibbonPoints ? RibbonPos[J] - RibbonPos[J + 1] : RibbonPos[J - 1] - RibbonPos[J];
					const Vec Wide = Cross((Middle - Eye.Pos).Unit(), Next.Unit()).Unit() * (0.06 + 0.08 * Age);
					Left = Middle - Wide;
					Right = Middle + Wide;
				};
				Vec L0, R0, L1, R1;
				double A0, A1;
				At(I, L0, R0, A0);
				At(I + 1, L1, R1, A1);
				if (A0 <= 0 && A1 <= 0) L0 = R0 = L1 = R1 = LastPos;
				Put(Out[0], L0, RibbonTint, A0);
				Put(Out[1], L1, RibbonTint, A1);
				Put(Out[2], R1, RibbonTint, A1);
				Put(Out[3], R0, RibbonTint, A0);
			}
		}
	}

	static constexpr double BoxSide = 11.0, BoxHigh = 7.0; // Half size of the box with falling snow.
	const Vec Breeze{-0.6, 2.4, 0};

	Pool Spray, Sparks, Motes, Drifts, Lines;
	std::array<Vec, FlakeCount> Flake{};
	std::array<std::vector<Vertex>, LayerCount> Vertices;
	std::array<int, LayerCount> Used{};
	std::array<Vec, RibbonPoints> RibbonPos{}, RibbonSide{};
	std::array<double, RibbonPoints> RibbonAge{}, RibbonHeat{};
	double RibbonStep = 0, Heat = 0, MarkerAlpha = 0;
	double Roof = 0;           // 1 = in an ice tunnel.
	Color RoofLight;           // The light there. The particles have no light of their own.
	Color RibbonTint{1.0f, 0.27f, 0.01f};

	View Eye;
	Vec LastPos, LastEye, CameraVel;
	double LastTime = 0, LastHeading = 0;
	int LastCrashes = 0;
	bool bLastAir = false, bStarted = false;
	double TurnRate = 0, CarveNow = 0, Rate = 1;
	double PlaneZ = 0, PlaneX = 0, PlaneY = 0;
	double PuffRest = 0, GrainRest = 0, TailRest = 0, SparkRest = 0, MoteRest = 0, DriftRest = 0, LineRest = 0, LeftRest = 0, RightRest = 0;
	double Way = 0; // Metres on the snow.
	uint32_t Seed = 2463534242u;
};
}
