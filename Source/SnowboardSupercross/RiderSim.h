#pragma once

// Rider movement and the grey test slope. Plain C++ with no Unreal types, so that
// Tests/run.sh can test it without the engine. Units: metres, seconds, degrees.
// Axes: X = downhill, Y = right, Z = up.

#include <algorithm>
#include <cmath>

namespace RiderSim
{
constexpr double Pi = 3.14159265358979323846;
constexpr double Rad = Pi / 180.0;

struct Vec
{
	double X = 0, Y = 0, Z = 0;
	Vec operator+(const Vec& B) const { return {X + B.X, Y + B.Y, Z + B.Z}; }
	Vec operator-(const Vec& B) const { return {X - B.X, Y - B.Y, Z - B.Z}; }
	Vec operator*(double S) const { return {X * S, Y * S, Z * S}; }
	double Dot(const Vec& B) const { return X * B.X + Y * B.Y + Z * B.Z; }
	double Size() const { return std::sqrt(Dot(*this)); }
	Vec Unit() const { const double S = Size(); return S > 1e-9 ? *this * (1.0 / S) : Vec{1, 0, 0}; }
};

/** All values that change the feel. Start values come from PLAN.md. */
struct Tuning
{
	double GroundGravity = 21.0;
	double GravityUp = 29.0;
	double GravityDown = 21.0;
	double Friction = 0.05;
	double Drag = 0.0040;          // Sets the cruise speed, near 153 km/h.
	double CrouchDrag = 0.0036;
	double TuckDrag = 0.0027;
	double TuckAccel = 3.5;        // Extra push in a tuck, m/s2.
	double TuckTurn = 0.55;        // Part of the normal turn rate that stays in a tuck.
	double BoostAccel = 5.5;
	double MaxSpeed = 290.0 / 3.6;
	double Grip = 6.0;             // How fast sideways slip stops.
	double TurnSlow = 110.0;       // Degrees per second at low speed.
	double TurnFast = 55.0;        // Degrees per second at cruise speed.
	double JumpMin = 4.0;
	double JumpMax = 11.0;
	double JumpChargeTime = 0.6;
	double LaunchFlat = 2.0;       // Forward speed added by a full jump on the open slope, m/s.
	double LaunchLip = 6.0;        // The same at a ramp lip.
	double SpinRate = 650.0;
	double SpinResponse = 9.0;     // How fast a spin starts and stops.
	double WindTime = 0.5;         // Seconds of pre-hold on the snow for a full spin charge.
	double WindRelease = 3.0;      // How fast the charge fades when the player lets go.
	double WindBoost = 1.7;        // Spin speed at take-off with a full charge. 1 = normal speed.
	double WindFade = 1.6;         // How fast the extra speed fades in the air while the player holds the spin.
	double GrabWind = 0.25;        // Grab time given at take-off for a full grab charge.
	double LandAssist = 7.0;       // Finishes a rotation when there is no spin input. Never turns back.
	double AssistSpeed = 420.0;    // Highest assist speed, degrees per second.
	double HoldYaw = 40.0;         // This far past a safe angle, the assist stops. It does not add a half turn.
	double HoldFlip = 45.0;
	int CrashPenalty = 1000;
	double CrashYaw = 60.0;
	double CrashFlip = 75.0;
	double CrashTime = 1.2;
	double BoostUse = 0.25;        // Part of the meter used per second.
};

/** The grey test course: one steep slope with ramps and raised sides. */
namespace Slope
{
	constexpr double Length = 2600.0;
	constexpr double Finish = 2400.0;
	constexpr double HalfWidth = 75.0;
	constexpr double Grade = 0.42;
	constexpr double RampLength = 35.0;
	constexpr double RampHeight = 17.0;
	constexpr double RampHalfWidth = 11.0;
	constexpr int RampCount = 6;

	struct Ramp { double X, Y; };
	inline Ramp GetRamp(int I)
	{
		constexpr double Side[RampCount] = {0, -20, 18, 0, 24, 0};
		return {260.0 + 350.0 * I, Side[I]};
	}

	constexpr double DropLength = 1.0; // The ice face below a lip.

	/** The course without ramps. */
	inline double BaseHeight(double X, double Y)
	{
		const double Edge = std::max(0.0, std::abs(Y) - 45.0);
		return -Grade * X + 0.012 * Edge * Edge;
	}

	/** Part of the full ramp height across the ramp, 0 to 1. */
	inline double RampAcross(const Ramp& R, double Y)
	{
		return std::clamp(1.0 - (std::abs(Y - R.Y) - RampHalfWidth) / 8.0, 0.0, 1.0);
	}

	inline double Height(double X, double Y)
	{
		double Z = BaseHeight(X, Y);
		for (int I = 0; I < RampCount; ++I)
		{
			const Ramp R = GetRamp(I);
			const double U = X - R.X;
			if (U <= 0 || U >= RampLength + DropLength) continue;
			const double Along = U < RampLength ? (U / RampLength) * (U / RampLength) : 1.0 - (U - RampLength) / DropLength;
			Z += RampHeight * Along * RampAcross(R, Y);
		}
		return Z;
	}

	/** True on the ice face below a lip. The snow mesh leaves this part open. */
	inline bool IsDrop(double X, double Y)
	{
		for (int I = 0; I < RampCount; ++I)
		{
			const Ramp R = GetRamp(I);
			const double U = X - R.X - RampLength;
			if (U > 0 && U < DropLength && RampAcross(R, Y) > 0) return true;
		}
		return false;
	}

	inline Vec Normal(double X, double Y)
	{
		constexpr double E = 0.25;
		return Vec{(Height(X - E, Y) - Height(X + E, Y)) / (2 * E),
			(Height(X, Y - E) - Height(X, Y + E)) / (2 * E), 1.0}.Unit();
	}
}

struct Controls
{
	double Steer = 0;     // -1 left, 1 right
	double SpinYaw = 0;   // -1 left, 1 right
	double SpinFlip = 0;  // 1 front flip, -1 back flip
	bool bCrouch = false; // Release to jump.
	bool bTuck = false;   // Less drag, slower turns. Does not jump.
	bool bBoost = false;
	bool bGrab = false;
};

struct Rider
{
	Tuning T;
	Vec Pos{5, 0, Slope::Height(5, 0)};
	Vec Vel{8, 0, -8 * Slope::Grade};
	double Heading = 0;       // Board direction on the snow. 0 = downhill.
	bool bAir = false;
	double Yaw = 0, Flip = 0; // Rotation since take-off.
	double YawRate = 0, FlipRate = 0;
	double YawDir = 0, FlipDir = 0; // Last spin direction: -1, 0 or 1.
	double Impact = 0;        // Landing strength for camera effects. Fades from 1 to 0.
	double Kick = 0;          // Take-off strength for camera effects. Fades from 1 to 0.
	bool bTucked = false;
	double AirTime = 0, LastAirTime = 0, GrabTime = 0;
	double Charge = 0;
	double WindYaw = 0, WindFlip = 0, WindGrab = 0; // Pre-hold charge: -1 to 1, grab 0 to 1.
	double CrashLeft = 0;
	int Crashes = 0;
	double Boost = 0.3;       // Meter, 0 to 1.
	bool bBoosting = false;
	bool bBoostEmpty = false; // The player asks for boost, but the meter is empty.
	int Score = 0;
	int LastSpin = 0, LastFlips = 0, LastPoints = 0;
	bool bLastGrab = false, bLastRepeat = false;
	double Time = 0;
	bool bFinished = false;

	double SpeedKmh() const { return Vel.Size() * 3.6; }

	void Step(const Controls& In, double Dt)
	{
		if (!bFinished) Time += Dt;
		const Controls C = CrashLeft > 0 ? Controls{} : In;
		CrashLeft = std::max(0.0, CrashLeft - Dt);
		Kick *= std::exp(-2.5 * Dt);
		Impact *= std::exp(-5.0 * Dt);
		if (bAir) StepAir(C, Dt); else StepGround(C, Dt);
		Pos.Y = std::clamp(Pos.Y, -Slope::HalfWidth, Slope::HalfWidth);
		if (Pos.X >= Slope::Finish) bFinished = true;
	}

	/** Board direction along the snow surface. */
	Vec Forward() const
	{
		const Vec N = Slope::Normal(Pos.X, Pos.Y);
		const Vec D{std::cos(Heading * Rad), std::sin(Heading * Rad), 0};
		return (D - N * D.Dot(N)).Unit();
	}

private:
	/** Difference to the nearest multiple of Period. */
	static double Off(double Angle, double Period) { return Angle - std::round(Angle / Period) * Period; }

	/** Charges toward the held input, or fades when there is no input. */
	double Wind(double Now, double Held, double Dt) const
	{
		if (Held == 0) return Now * std::exp(-T.WindRelease * Dt);
		const double Step = Dt / T.WindTime;
		return Now + std::clamp(Held - Now, -Step, Step);
	}

	/** Spin speed moves to the held input. Extra speed from a charge fades slowly while the player holds it. */
	double SpinTo(double Rate, double Held, double Dt) const
	{
		const double Target = Held * T.SpinRate;
		const bool bExtra = Held != 0 && Rate * Target > 0 && std::abs(Rate) > std::abs(Target);
		return Rate + (Target - Rate) * (1.0 - std::exp(-(bExtra ? T.WindFade : T.SpinResponse) * Dt));
	}

	/**
	 * Rotates one axis for one step. With no input, a rotation only continues in its own
	 * direction: it stops just past a safe angle, or finishes at the next safe angle.
	 */
	void Rotate(double& Angle, double& Rate, double& Dir, double Held, double Period, double Hold, double Dt) const
	{
		if (Held != 0)
		{
			Rate = SpinTo(Rate, Held, Dt);
			if (Rate != 0) Dir = Rate > 0 ? 1 : -1;
			Angle += Rate * Dt;
			return;
		}
		if (Dir == 0) return;
		const double A = Angle * Dir;
		double R = std::max(0.0, Rate * Dir);
		const double End = A + R / T.SpinResponse; // Where the rotation stops without help.
		const double Safe = std::floor(End / Period + 1e-9) * Period;
		const double Blend = 1.0 - std::exp(-T.SpinResponse * Dt);
		if (End - Safe <= Hold)
		{
			R -= R * Blend;
			Angle += Dir * R * Dt;
		}
		else
		{
			const double Next = Safe + Period;
			const double Want = std::clamp((Next - A) * T.LandAssist, 60.0, T.AssistSpeed);
			R += (Want - R) * Blend;
			if (A + R * Dt >= Next)
			{
				Angle = Dir * Next;
				R = 0;
			}
			else
			{
				Angle += Dir * R * Dt;
			}
		}
		Rate = Dir * R;
	}

	void StepGround(const Controls& C, double Dt)
	{
		const double Speed = Vel.Size();
		const double Fast = std::min(Speed / 39.0, 1.0);
		bTucked = C.bTuck;
		const double Turn = C.bTuck ? T.TuckTurn : 1.0;
		// Any small angle that is left after a landing settles on the snow.
		Yaw *= std::exp(-12.0 * Dt);
		Flip *= std::exp(-12.0 * Dt);
		Heading = std::clamp(Heading + C.Steer * Turn * (T.TurnSlow + (T.TurnFast - T.TurnSlow) * Fast) * Dt, -85.0, 85.0);

		const Vec N = Slope::Normal(Pos.X, Pos.Y);
		const Vec G{0, 0, -T.GroundGravity};
		Vec A = G - N * G.Dot(N);
		A = A - Vel.Unit() * (T.Friction * T.GroundGravity * N.Z + (C.bTuck ? T.TuckDrag : C.bCrouch ? T.CrouchDrag : T.Drag) * Speed * Speed);

		const Vec F = Forward();
		if (C.bTuck) A = A + F * T.TuckAccel;
		bBoosting = C.bBoost && Boost > 0;
		bBoostEmpty = C.bBoost && !bBoosting;
		if (bBoosting)
		{
			A = A + F * T.BoostAccel;
			Boost = std::max(0.0, Boost - T.BoostUse * Dt);
		}
		Vel = Vel + A * Dt;

		// The board edge stops sideways slip.
		const Vec Slip = Vel - F * Vel.Dot(F);
		Vel = Vel - Slip * (1.0 - std::exp(-T.Grip * Dt));
		if (Vel.Size() > T.MaxSpeed) Vel = Vel.Unit() * T.MaxSpeed;

		WindYaw = Wind(WindYaw, C.SpinYaw, Dt);
		WindFlip = Wind(WindFlip, C.SpinFlip, Dt);
		WindGrab = Wind(WindGrab, C.bGrab ? 1.0 : 0.0, Dt);

		if (C.bCrouch)
		{
			Charge = std::min(1.0, Charge + Dt / T.JumpChargeTime);
		}
		else if (Charge > 0)
		{
			// A lip is where the snow is much less steep than the course.
			const double Rise = -(N.X * F.X + N.Y * F.Y) / N.Z / std::max(0.2, std::hypot(F.X, F.Y));
			const double Lip = std::clamp((Rise + Slope::Grade) / 0.6, 0.0, 1.0);
			const double Flat = std::max(1e-6, std::hypot(Vel.X, Vel.Y));
			const double Launch = (T.LaunchFlat + (T.LaunchLip - T.LaunchFlat) * Lip) * Charge;
			Vel = Vel + Vec{Vel.X / Flat, Vel.Y / Flat, 0} * Launch;
			Vel.Z += T.JumpMin + (T.JumpMax - T.JumpMin) * Charge;
			Kick = Charge * (0.4 + 0.6 * Lip);
			TakeOff();
		}

		Pos = Pos + Vel * Dt;
		const double Ground = Slope::Height(Pos.X, Pos.Y);
		if (bAir) return;
		if (Pos.Z > Ground + 0.05)
		{
			TakeOff();
			return;
		}
		Pos.Z = Ground;
		const Vec N2 = Slope::Normal(Pos.X, Pos.Y);
		const double Into = Vel.Dot(N2);
		if (Into < 0) Vel = Vel - N2 * Into;
	}

	void TakeOff()
	{
		bAir = true;
		bBoosting = bBoostEmpty = false;
		Yaw = Flip = AirTime = Charge = 0;
		// The charge works for a jump and for riding off an edge.
		YawRate = WindYaw * T.SpinRate * T.WindBoost;
		FlipRate = WindFlip * T.SpinRate * T.WindBoost;
		YawDir = YawRate > 0 ? 1 : YawRate < 0 ? -1 : 0;
		FlipDir = FlipRate > 0 ? 1 : FlipRate < 0 ? -1 : 0;
		GrabTime = WindGrab * T.GrabWind;
	}

	void StepAir(const Controls& C, double Dt)
	{
		AirTime += Dt;
		Vel.Z -= (Vel.Z > 0 ? T.GravityUp : T.GravityDown) * Dt;
		if (Vel.Size() > T.MaxSpeed) Vel = Vel.Unit() * T.MaxSpeed;
		Pos = Pos + Vel * Dt;

		// Keep the charge through small bumps, so that it is still there at the ramp.
		if (AirTime > 0.3) WindYaw = WindFlip = WindGrab = 0;
		Rotate(Yaw, YawRate, YawDir, C.SpinYaw, 180, T.HoldYaw, Dt);
		Rotate(Flip, FlipRate, FlipDir, C.SpinFlip, 360, T.HoldFlip, Dt);
		if (C.bGrab) GrabTime += Dt;

		const double Ground = Slope::Height(Pos.X, Pos.Y);
		if (Pos.Z <= Ground)
		{
			Pos.Z = Ground;
			Land();
		}
	}

	void Land()
	{
		bAir = false;
		LastAirTime = AirTime;
		Charge = 0;
		const Vec N = Slope::Normal(Pos.X, Pos.Y);
		Impact = std::clamp(-Vel.Dot(N) / 25.0, 0.0, 1.0);
		Vel = Vel - N * std::min(0.0, Vel.Dot(N));

		// Small bumps are not tricks and cannot cause a crash.
		if (AirTime > 0.3 && (std::abs(Off(Yaw, 180)) > T.CrashYaw || std::abs(Off(Flip, 360)) > T.CrashFlip))
		{
			++Crashes;
			CrashLeft = T.CrashTime;
			Vel = Vel * 0.35;
			Boost *= 0.5;
			// The last trick stays in memory, so that a crash does not make a repeat worth full points.
			LastPoints = 0;
			if (!bFinished) Score = std::max(0, Score - T.CrashPenalty);
			Yaw = Flip = 0;
			return;
		}

		const int Spin = static_cast<int>(std::lround(std::abs(Yaw) / 180.0)) * 180;
		const int Flips = static_cast<int>(std::lround(std::abs(Flip) / 360.0));
		const bool bGrabbed = GrabTime > 0.25;
		Yaw = Off(Yaw, 180);
		Flip = Off(Flip, 360);
		int Points = Spin / 180 * 100 + Flips * 400 + (bGrabbed ? static_cast<int>(GrabTime * 300) : 0);
		if (Spin > 0 && Flips > 0) Points = Points * 3 / 2; // Combined rotations are worth more.
		if (Points == 0 || bFinished) return;
		bLastRepeat = Spin == LastSpin && Flips == LastFlips && bGrabbed == bLastGrab;
		if (bLastRepeat) Points /= 2;
		LastSpin = Spin;
		LastFlips = Flips;
		bLastGrab = bGrabbed;
		LastPoints = Points;
		Score += Points;
		Boost = std::min(1.0, Boost + Points / 2500.0);
	}
};
}
