#pragma once

// Rider movement. Plain C++ with no Unreal types, so that
// Tests/run.sh can test it without the engine. Units: metres, seconds, degrees.
// Axes: X = downhill, Y = right, Z = up.

#include "Course.h"
#include "Tricks.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace RiderSim
{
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
	double PushSpeed = 6.0;        // Below this speed, m/s, the rider pushes with one foot.
	double PushAccel = 22.0;       // Strong enough to climb each ramp.
	double FinishFriction = 0.35;  // Deep snow after the finish.
	double Grip = 6.0;             // How fast sideways slip stops.
	double TurnSlow = 110.0;       // Degrees per second at low speed.
	double TurnFast = 55.0;        // Degrees per second at cruise speed.
	double JumpMin = 4.0;
	double JumpMax = 9.0;
	double JumpChargeTime = 0.6;
	double LaunchFlat = 2.0;       // Forward speed added by a full jump on the open slope, m/s.
	double LaunchLip = 4.0;        // The same at a ramp lip.
	double SpinRate = 540.0;      // Also sets the flip speed.
	double SpinResponse = 9.0;     // How fast a spin starts and stops.
	double WindTime = 0.5;         // Seconds of pre-hold on the snow for a full spin charge.
	double WindRelease = 3.0;      // How fast the charge fades when the player lets go.
	double WindBoost = 1.7;        // Spin speed at take-off with a full charge. 1 = normal speed.
	double WindFade = 1.6;         // How fast the extra speed fades in the air while the player holds the spin.
	double GrabPoints = 300;       // Points per second for a simple grab.
	double GrabLimit = 1.5;        // Seconds of one grab that give points.
	double GrabSwitch = 0.15;      // In this time after a grab starts, a second button changes it.
	double TweakAfter = 0.4;       // A grab held longer than this becomes stronger and gives more points.
	double SignatureTime = 0.5;    // Hold time for a signature trick, seconds.
	double GrabWind = 0.25;        // Grab time given at take-off for a full grab charge.
	double LandAssist = 7.0;       // Finishes a rotation when there is no spin input. Never turns back.
	double AssistSpeed = 420.0;    // Highest assist speed, degrees per second.
	double HoldYaw = 40.0;         // This far past a safe angle, the assist stops. It does not add a half turn.
	double HoldFlip = 45.0;
	double CrashPenalty = 1000;
	double RushTime = 10.0;        // Seconds of unlimited boost after the meter is full.
	double ComboTime = 3.5;        // Seconds on the snow before a combo is counted.
	double RailHelp = 1.8;         // Distance from which a rail catches the rider, metres.
	double RailCrash = 9.0;        // Sideways speed into a rail that causes a crash, m/s. Slower = a bump.
	double RailPoints = 250;       // Points per second on a rail.
	double AirTurn = 14.0;         // Steering in the air, degrees per second. Does not change speed or height.
	double CrashYaw = 60.0;
	double CrashFlip = 75.0;
	double SpinningLanding = 0.4;  // Part of the crash angles that stays when the rider lands in a fast spin.
	double CrashTime = 1.2;
	double BoostUse = 0.25;        // Part of the meter used per second.
};

struct Controls
{
	double Steer = 0;     // -1 left, 1 right
	double SpinYaw = 0;   // -1 left, 1 right
	double SpinFlip = 0;  // 1 front flip, -1 back flip
	bool bCrouch = false; // Release to jump.
	bool bTuck = false;   // Less drag, slower turns. Does not jump.
	bool bBoost = false;
	double Lean = 0;         // Stick forward 1, back -1. Selects the grab and the rail trick.
	bool bGrabFront = false; // L1 or Q.
	bool bGrabRear = false;  // R1 or E.
	bool bGrabBoth = false;  // L2.
};

struct Rider
{
	Tuning T;
	Vec Pos{5, 0, Slope::Height(5, 0)};
	Vec Vel{8, 0, -8 * Slope::Active().Grade};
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
	bool bRush = false;       // Meter was full: unlimited boost for a short time.
	double RushLeft = 0;
	int Combo = 0;            // Number of linked tricks.
	int ComboPoints = 0;
	double ComboLeft = 0;
	int Rail = -1;            // Index of the rail below the board, or -1. After the rails of the course come its long lines (CourseFeatures.h).
	double RailSide = 0;      // On a railway: -1 = the left rail, 1 = the right rail.
	double RailTime = 0;
	int Tunnel = -1;          // Index of the ice tunnel around the rider, or -1. See Tunnels.h.
	int LastTunnel = -1;      // Also after the exit, because the camera is still inside.
	bool bNoCrash = false;    // Debug.
	int LastPoints = 0;
	int TrickCount = 0;       // Goes up by one for each scored trick.
	std::string LastTrick;    // Example: "Backside 720 Indy".
	bool bLastRepeat = false;
	Grab GrabNow = Grab::None;
	double Tweak = 0;         // 0 to 1. Grows while the player holds the grab.
	bool bSwitch = false;     // The right foot is in front.
	bool bFromRail = false;   // This jump started on a rail.
	RailMove RailNow = RailMove::FiftyFifty;
	double SlideYaw = 0;      // Board angle across a rail, degrees. For the pose.
	double PressPitch = 0;    // Board angle in a press, degrees. Nose down is positive.
	double Time = 0;
	bool bFinished = false;

	/** The surface below the rider: the snow, or the floor of a tunnel. */
	double Ground(double X, double Y) const { return Slope::GroundHeight(Tunnel, X, Y); }
	Vec GroundUp() const { return Slope::GroundNormal(Tunnel, Pos.X, Pos.Y); }

	double SpeedKmh() const { return Vel.Size() * 3.6; }

	void Step(const Controls& In, double Dt)
	{
		if (!bFinished) Time += Dt;
		Controls C = CrashLeft > 0 ? Controls{} : In;
		if (bFinished) C.bTuck = C.bBoost = false; // The run is over. The deep snow of the finish area stops the rider.
		CrashLeft = std::max(0.0, CrashLeft - Dt);
		Kick *= std::exp(-2.5 * Dt);
		Impact *= std::exp(-5.0 * Dt);
		if (Rail >= 0) StepRail(C, Dt); else if (bAir) StepAir(C, Dt); else StepGround(C, Dt);
		const double Center = Slope::Center(Pos.X);
		Pos.Y = std::clamp(Pos.Y, Center - Slope::SideLimit(Pos.X, -1), Center + Slope::SideLimit(Pos.X, 1));
		Pos.Z = std::max(Pos.Z, Ground(Pos.X, Pos.Y));
		HelpBack(Dt);
		HitScenery();
		HitSolids();
		EaseRail(Dt);
		StepScore(Dt);
		if (!bFinished && Pos.X >= Slope::Active().Finish)
		{
			BankCombo();
			bFinished = true;
		}
	}

	/** Each linked trick adds one half, up to 4 times the points. */
	double ComboFactor() const { return std::min(4.0, 1.0 + 0.5 * std::max(0, Combo - 1)); }

	/** Name of the trick that the rider does now. Can be empty. */
	std::string CurrentTrick() const
	{
		if (Rail >= 0) return Info(RailNow).Name;
		if (!bAir || AirTime < 0.3) return "";
		const std::string Name = AirName(false);
		if (GrabNow == Grab::None) return Name;
		return Name + (Name.empty() ? "" : " ") + Info(GrabNow).Name;
	}

	/** The long line below the board, or null. */
	const Slope::GrindLine* Line() const
	{
		const int Index = Rail - static_cast<int>(Slope::Active().Rails.size());
		return Rail >= 0 && Index >= 0 ? &Slope::Features().Lines[static_cast<size_t>(Index)] : nullptr;
	}

	/** The direction away from the surface below the board. A long line can be far above the snow, so it has its own. */
	Vec Up() const
	{
		const Slope::GrindLine* L = Line();
		if (!L) return GroundUp();
		const Vec W = L->Direction(Pos.X);
		const double Flat = std::hypot(W.X, W.Y);
		return {-W.X * W.Z / Flat, -W.Y * W.Z / Flat, Flat};
	}

	/** Board direction along the snow surface. */
	Vec Forward() const
	{
		const Vec N = Up();
		const Vec D{std::cos(Heading * Rad), std::sin(Heading * Rad), 0};
		return (D - N * D.Dot(N)).Unit();
	}

private:
	/** Extra friction after the finish. It grows slowly, so that the stop is soft. */
	double FinishSnow() const
	{
		const Slope::Course& C = Slope::Active();
		return bFinished && C.Land ? T.FinishFriction * Slope::Smooth((Pos.X - C.Finish - 40) / 200) : 0.0;
	}

	std::array<double, GrabCount> GrabTimes{}, TweakTimes{}; // Seconds in this jump.
	std::array<double, RailMoveCount> RailTimes{};
	std::array<std::string, 3> Recent;                       // Names of the last air tricks.
	double GrabHeld = 0, GrabBank = 0;

	int HalfTurns() const { return static_cast<int>(std::lround(Yaw / 180.0)); }

	/** The rotation, with the best grab if asked. */
	std::string AirName(bool bGrabs) const
	{
		std::string Name = RotationName(HalfTurns() * 180, static_cast<int>(std::lround(Flip / 360.0)), bSwitch);
		if (!bGrabs) return Name;
		// At most two grabs, the best first.
		double First = 0, Second = 0;
		int A = 0, B = 0;
		for (int I = 1; I < GrabCount; ++I)
		{
			const double P = GrabValue(I);
			if (P > First) { Second = First; B = A; First = P; A = I; }
			else if (P > Second) { Second = P; B = I; }
		}
		const auto Add = [&Name](const char* Text) { Name += (Name.empty() ? "" : " ") + std::string(Text); };
		if (A > 0) Add(Info(static_cast<Grab>(A)).Name);
		if (B > 0) { Add("+"); Add(Info(static_cast<Grab>(B)).Name); }
		return Name;
	}

	/** Points of one kind of grab in this jump. Too short = 0. */
	double GrabValue(int Kind) const
	{
		const size_t I = static_cast<size_t>(Kind);
		const GrabInfo& G = Info(static_cast<Grab>(Kind));
		if (GrabTimes[I] < (G.bSignature ? T.SignatureTime : 0.25)) return 0;
		// More than this time gives no more points, so that one long jump does not decide the score.
		return (std::min(GrabTimes[I], T.GrabLimit) + 0.5 * std::min(TweakTimes[I], T.GrabLimit)) * T.GrabPoints * G.Value;
	}

	void StepGrab(const Controls& C, double Dt)
	{
		const Grab Wanted = PickGrab(C.bGrabFront, C.bGrabRear, C.bGrabBoth, C.Lean, C.Steer, bRush);
		if (Wanted == Grab::None)
		{
			GrabNow = Grab::None;
			GrabHeld = 0;
			Tweak *= std::exp(-8.0 * Dt);
			return;
		}
		if (GrabNow == Grab::None)
		{
			GrabNow = Wanted;
			GrabHeld = Tweak = 0;
			if (AirTime < 0.1) GrabTimes[static_cast<size_t>(Wanted)] += GrabBank;
			GrabBank = 0;
		}
		else if (Wanted != GrabNow && GrabHeld < T.GrabSwitch)
		{
			// Two buttons are never pressed at exactly the same time.
			std::swap(GrabTimes[static_cast<size_t>(Wanted)], GrabTimes[static_cast<size_t>(GrabNow)]);
			GrabNow = Wanted;
		}
		const size_t I = static_cast<size_t>(GrabNow);
		GrabHeld += Dt;
		GrabTime += Dt;
		GrabTimes[I] += Dt;
		if (GrabHeld > T.TweakAfter)
		{
			Tweak = std::min(1.0, Tweak + Dt / 0.4);
			TweakTimes[I] += Dt;
		}
	}

	/** The board turns across the rail, or presses on one end. Settles when there is no rail. */
	void EaseRail(double Dt)
	{
		const bool bSlide = Rail >= 0 && RailNow == RailMove::Boardslide;
		const double Press = Rail < 0 ? 0 : RailNow == RailMove::NosePress ? 16 : RailNow == RailMove::TailPress ? -16 : 0;
		const double Blend = 1.0 - std::exp(-12.0 * Dt);
		SlideYaw += ((bSlide ? SlideSide * 90.0 : 0.0) - SlideYaw) * Blend;
		PressPitch += (Press - PressPitch) * Blend;
	}
	double SlideSide = 1;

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

		const Vec N = GroundUp();
		const Vec G{0, 0, -T.GroundGravity};
		Vec A = G - N * G.Dot(N);
		A = A - Vel.Unit() * ((T.Friction + FinishSnow()) * T.GroundGravity * N.Z + (C.bTuck ? T.TuckDrag : C.bCrouch ? T.CrouchDrag : T.Drag) * Speed * Speed);

		const Vec F = Forward();
		if (C.bTuck) A = A + F * T.TuckAccel;
		// A very slow rider pushes with one foot. Without this, a rider who stops on a ramp stays there.
		const double Along = Vel.Dot(F);
		if (CrashLeft <= 0 && !bFinished && Along < T.PushSpeed) A = A + F * (T.PushAccel * std::min(1.0, 1.0 - Along / T.PushSpeed));
		bBoosting = C.bBoost && (bRush || Boost > 0);
		bBoostEmpty = C.bBoost && !bBoosting;
		if (bBoosting)
		{
			A = A + F * T.BoostAccel;
			if (!bRush) Boost = std::max(0.0, Boost - T.BoostUse * Dt);
		}
		Vel = Vel + A * Dt;

		// The board edge stops sideways slip.
		const Vec Slip = Vel - F * Vel.Dot(F);
		Vel = Vel - Slip * (1.0 - std::exp(-T.Grip * Dt));
		if (Vel.Size() > T.MaxSpeed) Vel = Vel.Unit() * T.MaxSpeed;

		WindYaw = Wind(WindYaw, C.SpinYaw, Dt);
		WindFlip = Wind(WindFlip, C.SpinFlip, Dt);
		WindGrab = Wind(WindGrab, C.bGrabFront || C.bGrabRear || C.bGrabBoth ? 1.0 : 0.0, Dt);
		Tweak *= std::exp(-8.0 * Dt);

		if (C.bCrouch)
		{
			Charge = std::min(1.0, Charge + Dt / T.JumpChargeTime);
		}
		else if (Charge > 0)
		{
			// A lip is where the snow is much less steep than the course.
			const double Rise = -(N.X * F.X + N.Y * F.Y) / N.Z / std::max(0.2, std::hypot(F.X, F.Y));
			const double Lip = std::clamp((Rise + Slope::Active().Grade) / 0.6, 0.0, 1.0);
			const double Flat = std::max(1e-6, std::hypot(Vel.X, Vel.Y));
			const double Launch = (T.LaunchFlat + (T.LaunchLip - T.LaunchFlat) * Lip) * Charge;
			Vel = Vel + Vec{Vel.X / Flat, Vel.Y / Flat, 0} * Launch;
			Vel.Z += T.JumpMin + (T.JumpMax - T.JumpMin) * Charge;
			Kick = Charge * (0.4 + 0.6 * Lip);
			TakeOff();
		}

		const Vec Before = Pos;
		Pos = Pos + Vel * Dt;
		StepTunnel(Before, Dt);
		const double Snow = Ground(Pos.X, Pos.Y);
		if (bAir) return;
		if (CrashLeft <= 0 && CatchRail(Before, true)) return;
		if (HitRail(Before)) return;
		if (Pos.Z > Snow + 0.05)
		{
			TakeOff();
			return;
		}
		Pos.Z = Snow;
		const Vec N2 = GroundUp();
		const double Into = Vel.Dot(N2);
		if (Into < 0) Vel = Vel - N2 * Into;
	}

	/** Goes into and out of the ice tunnels. Their walls lead the rider and never cause a crash. */
	void StepTunnel(const Vec& Before, double Dt)
	{
		if (Slope::Active().Tunnels.empty()) return;
		const bool bSnow = !bAir;
		Tunnel = Slope::NextTunnel(Tunnel, Before, Pos);
		if (Tunnel >= 0) LastTunnel = Tunnel;
		const Slope::TunnelTouch Touch = Tunnel >= 0 ? Slope::HoldInTunnel(Tunnel, Pos, Vel, Dt) : Slope::HoldAtBarrier(Tunnel, Before, Pos, Vel);
		if (Tunnel >= 0 && bSnow) Heading = Slope::TurnAtWall(Tunnel, Pos, Heading, Dt);
		if (!Touch.bWall) return;
		// The board turns along the wall. Without this, a player who steers into the wall loses all speed.
		Heading += (Touch.Way - Heading) * (1.0 - std::exp((Tunnel >= 0 ? -10.0 : -30.0) * Dt));
		if (Touch.Into > 3) Impact = std::max(Impact, std::min(0.6, Touch.Into / 30.0));
		if (bSnow) Pos.Z = Ground(Pos.X, Pos.Y);
	}

	void TakeOff()
	{
		bAir = true;
		bFromRail = false;
		bBoosting = bBoostEmpty = false;
		Yaw = Flip = AirTime = Charge = 0;
		// The charge works for a jump and for riding off an edge.
		YawRate = WindYaw * T.SpinRate * T.WindBoost;
		FlipRate = WindFlip * T.SpinRate * T.WindBoost;
		YawDir = YawRate > 0 ? 1 : YawRate < 0 ? -1 : 0;
		FlipDir = FlipRate > 0 ? 1 : FlipRate < 0 ? -1 : 0;
		GrabTime = GrabBank = WindGrab * T.GrabWind;
		GrabNow = Grab::None;
		GrabHeld = Tweak = 0;
		GrabTimes.fill(0);
		TweakTimes.fill(0);
	}

	void StepAir(const Controls& C, double Dt)
	{
		const double Turn = std::clamp(Heading + C.Steer * T.AirTurn * Dt, -85.0, 85.0) - Heading;
		const double Cos = std::cos(Turn * Rad), Sin = std::sin(Turn * Rad);
		Heading += Turn;
		Vel = Vec{Vel.X * Cos - Vel.Y * Sin, Vel.X * Sin + Vel.Y * Cos, Vel.Z};
		AirTime += Dt;
		Vel.Z -= (Vel.Z > 0 ? T.GravityUp : T.GravityDown) * Dt;
		if (Vel.Size() > T.MaxSpeed) Vel = Vel.Unit() * T.MaxSpeed;
		const Vec Before = Pos;
		Pos = Pos + Vel * Dt;
		StepTunnel(Before, Dt);

		// Keep the charge through small bumps, so that it is still there at the ramp.
		if (AirTime > 0.3) WindYaw = WindFlip = WindGrab = 0;
		Rotate(Yaw, YawRate, YawDir, C.SpinYaw, 180, T.HoldYaw, Dt);
		Rotate(Flip, FlipRate, FlipDir, C.SpinFlip, 360, T.HoldFlip, Dt);
		StepGrab(C, Dt);
		if (AirTime > 0.15 && CatchRail(Before, false)) return;
		if (HitRail(Before)) return;

		const double Snow = Ground(Pos.X, Pos.Y);
		if (Pos.Z <= Snow)
		{
			Pos.Z = Snow;
			Land();
		}
	}

	/** Joins a rail if the rider is near it. Returns true on success. */
	bool CatchRail(const Vec& Before, bool bFromSnow)
	{
		if (Tunnel >= 0) return false;
		const auto& Rails = Slope::Active().Rails;
		for (size_t I = 0; I < Rails.size(); ++I)
		{
			if (Pos.X < Rails[I].X0 || Pos.X > Rails[I].X1 - 3) continue;
			if (bFromSnow && Pos.X > Rails[I].X0 + 4) continue; // From the snow, only the start of a rail works.
			const Slope::RailLine L = Slope::GetRail(Rails[I]);
			const Vec P = L.A + (L.B - L.A) * ((Pos.X - L.A.X) / (L.B.X - L.A.X));
			const double Side = std::abs(Pos.Y - P.Y);
			if (Side > (bFromSnow ? 1.2 : T.RailHelp)) continue;
			if (!bFromSnow && (Vel.Z > 3 || Pos.Z > P.Z + 0.4 || Before.Z < P.Z - 1.0)) continue;
			Join(static_cast<int>(I), P, (L.B - L.A).Unit(), bFromSnow);
			return true;
		}
		// The long lines have the same rules.
		const std::vector<Slope::GrindLine>& Lines = Slope::Features().Lines;
		for (size_t I = 0; I < Lines.size(); ++I)
		{
			const Slope::GrindLine& L = Lines[I];
			if (Pos.X < L.X0() || Pos.X > (bFromSnow ? L.X0() + 4 : L.X1() - 3)) continue;
			const double Hand = Pos.Y >= L.At(Pos.X).Y ? 1 : -1;
			const Vec P = L.At(Pos.X, Hand);
			// Between the two rails is no gap: each place there is near enough.
			if (std::abs(Pos.Y - P.Y) > (bFromSnow ? 1.2 : T.RailHelp)) continue;
			if (!bFromSnow && (Vel.Z > 3 || Pos.Z > P.Z + 0.4 || Before.Z < P.Z - 1.0)) continue;
			RailSide = Hand;
			Join(static_cast<int>(Rails.size() + I), P, L.Direction(Pos.X), bFromSnow);
			return true;
		}
		return false;
	}

	/** Puts the board on a rail. A bad landing is a crash. */
	void Join(int Index, const Vec& P, const Vec& Along, bool bFromSnow)
	{
		if (!bFromSnow)
		{
			Land(true);
			if (CrashLeft > 0) return;
		}
		Vel = Along * std::max(8.0, Vel.Size() * 0.98);
		Pos = P;
		bAir = false;
		Rail = Index;
		RailTime = 0;
		RailTimes.fill(0);
		RailNow = RailMove::FiftyFifty;
	}

	/** The side of a rail is solid. Slow contact pushes the rider away, fast contact is a crash. Returns true on a crash. */
	bool HitRail(const Vec& Before)
	{
		if (Tunnel >= 0) return false;
		constexpr double Gap = 0.35; // Half of the board width plus the rail.
		for (const Slope::Rail& R : Slope::Active().Rails)
		{
			if (Pos.X < R.X0 || Pos.X > R.X1) continue;
			const Slope::RailLine L = Slope::GetRail(R);
			const double Lean = (L.B.Y - L.A.Y) / (L.B.X - L.A.X);
			const double RailY = L.A.Y + Lean * (Pos.X - L.A.X);
			const double RailZ = L.A.Z + (L.B.Z - L.A.Z) * (Pos.X - L.A.X) / (L.B.X - L.A.X);
			// Over the bar, or below a high bar: no contact.
			if (Pos.Z > RailZ - 0.1 || Pos.Z < RailZ - 2.0) continue;
			const double Old = Before.Y - (L.A.Y + Lean * (Before.X - L.A.X));
			const double Now = Pos.Y - RailY;
			const double Side = Old >= 0 ? 1.0 : -1.0;
			if (Now * Side >= Gap) continue;
			const double Into = -(Vel.Y - Lean * Vel.X) * Side; // Sideways speed toward the rail.
			Pos.Y = RailY + Side * Gap;
			if (!bAir) Pos.Z = Slope::Height(Pos.X, Pos.Y);
			if (Into <= 0) continue;
			if (Into > T.RailCrash && !bNoCrash && CrashLeft <= 0)
			{
				Vel.Y += Side * Into * 1.2;
				Heading = std::atan2(Vel.Y, Vel.X) / Rad;
				Crash();
				bAir = false;
				Pos.Z = Slope::Height(Pos.X, Pos.Y);
				return true;
			}
			Vel.Y += Side * Into * 1.3; // Slides along the rail and moves a little away from it.
			Vel = Vel * (1.0 - 0.02 * Into);
			Heading = std::atan2(Vel.Y, Vel.X) / Rad;
			Impact = std::max(Impact, Into / 15.0);
		}
		return false;
	}

	void StepRail(const Controls& C, double Dt)
	{
		const Slope::GrindLine* Long = Line();
		const Slope::RailLine L = Long ? Slope::RailLine{Long->P.front(), Long->P.back()} : Slope::GetRail(Slope::Active().Rails[static_cast<size_t>(Rail)]);
		const Vec Along = Long ? Long->Direction(Pos.X) : (L.B - L.A).Unit();
		RailTime += Dt;
		Heading = std::atan2(Along.Y, Along.X) / Rad;
		Yaw *= std::exp(-12.0 * Dt);
		Flip *= std::exp(-12.0 * Dt);
		WindYaw = Wind(WindYaw, C.SpinYaw, Dt);
		WindFlip = Wind(WindFlip, C.SpinFlip, Dt);
		WindGrab = Wind(WindGrab, C.bGrabFront || C.bGrabRear || C.bGrabBoth ? 1.0 : 0.0, Dt);
		RailNow = RailTime > 0.12 ? PickRailMove(C.Lean, C.Steer) : RailMove::FiftyFifty;
		if (RailNow == RailMove::Boardslide) SlideSide = C.Steer > 0 ? 1 : -1;
		RailTimes[static_cast<size_t>(RailNow)] += Dt;
		bTucked = C.bTuck;
		bBoosting = C.bBoost && (bRush || Boost > 0);
		bBoostEmpty = C.bBoost && !bBoosting;
		if (bBoosting && !bRush) Boost = std::max(0.0, Boost - T.BoostUse * Dt);

		double Speed = Vel.Size();
		Speed += (-Along.Z * T.GroundGravity + (bBoosting ? T.BoostAccel : 0) - T.Drag * Speed * Speed) * Dt;
		Speed = std::clamp(Speed, 6.0, T.MaxSpeed);
		Vel = Along * Speed;
		Pos = Pos + Vel * Dt;
		if (Long)
		{
			// The next piece begins where this one ends, so there is nothing to do between two pieces.
			if (Pos.X < L.B.X) Pos = Long->At(Pos.X, RailSide);
		}
		else Pos.Z = L.A.Z + (L.B.Z - L.A.Z) * (Pos.X - L.A.X) / (L.B.X - L.A.X);

		if (C.bCrouch) Charge = std::min(1.0, Charge + Dt / T.JumpChargeTime);
		const bool bJump = !C.bCrouch && Charge > 0;
		if (!bJump && Pos.X < L.B.X) return;

		if (RailTime > 0.2)
		{
			// The name has each move that was held for some time, and each more move gives extra points.
			double Points = 0;
			int Moves = 0;
			std::string Name;
			for (int I = RailMoveCount - 1; I >= 0; --I)
			{
				const double Seconds = RailTimes[static_cast<size_t>(I)];
				Points += Seconds * T.RailPoints * Info(static_cast<RailMove>(I)).Value;
				if (Seconds < 0.25 || (I == 0 && Moves > 0)) continue;
				Name += (Moves++ > 0 ? " + " : "") + std::string(Info(static_cast<RailMove>(I)).Name);
			}
			AddTrick(static_cast<int>(Points) + 100 * std::max(0, Moves - 1), Name.empty() ? "50-50" : Name);
		}
		if (bJump)
		{
			Vel.Z += T.JumpMin + (T.JumpMax - T.JumpMin) * Charge;
			Kick = Charge * 0.5;
		}
		Rail = -1;
		TakeOff();
		bFromRail = true;
	}

	void Crash()
	{
		++Crashes;
		bLost = true;
		CrashLeft = T.CrashTime;
		Vel = Vel * 0.35;
		Boost *= 0.5;
		bRush = false;
		Combo = ComboPoints = LastPoints = 0;
		LastTrick.clear();
		GrabNow = Grab::None;
		bSwitch = false;
		if (!bFinished) Score = std::max(0, Score - static_cast<int>(T.CrashPenalty));
		Yaw = Flip = 0;
	}

	bool bLost = false; // After a crash, until the rider is in a lane again. Trees then only push.

	/** A slow rider on a side wall would need a minute to come down. The snow moves the rider back to the nearest lane. */
	void HelpBack(double Dt)
	{
		const Slope::Course& C = Slope::Active();
		if (!C.Lanes || Tunnel >= 0 || bAir || Rail >= 0 || CrashLeft > 0 || bFinished || Vel.Size() > 7) return;
		const double Off = Pos.Y - Slope::Center(Pos.X);
		if (Slope::LaneGap(*C.Lanes, Pos.X, Off) < -1.5) return;
		bLost = true;
		const double Side = Slope::NearStrand(*C.Lanes, Pos.X, Off) > Off ? 1.0 : -1.0;
		const double Pull = std::min(1.0, 4 * Dt);
		Vel.X += (6 - Vel.X) * Pull;
		Vel.Y += (Side * 6 - Vel.Y) * Pull;
	}

	void HitScenery()
	{
		if (bLost && CrashLeft <= 0 && Vel.Size() > 5)
		{
			const Slope::Course& C = Slope::Active();
			if (!C.Lanes || Slope::LaneGap(*C.Lanes, Pos.X, Pos.Y - Slope::Center(Pos.X)) < 0) bLost = false;
		}
		if (Tunnel >= 0 || Slope::Active().Props == Slope::Scenery::None || CrashLeft > 0 || bNoCrash) return;
		if (Pos.Z > Slope::Height(Pos.X, Pos.Y) + 5) return;
		const int CX = static_cast<int>(std::floor(Pos.X / Slope::PropCell));
		const int CY = static_cast<int>(std::floor((Pos.Y - Slope::Center(Pos.X)) / Slope::PropCell));
		for (int I = CX - 1; I <= CX + 1; ++I)
		{
			for (int J = CY - 1; J <= CY + 1; ++J)
			{
				const Slope::Prop P = Slope::GetProp(I, J);
				const double Reach = 0.9 * P.Size, DX = Pos.X - P.X, DY = Pos.Y - P.Y, Away = std::hypot(DX, DY);
				if (!P.bExists || Away > Reach) continue;
				// How far the line of the rider passes from the middle of the object. A touch at the side is only a bump.
				const double Flat = std::max(0.1, std::hypot(Vel.X, Vel.Y));
				const double Pass = (Vel.X * DY - Vel.Y * DX) / Flat;
				if (std::abs(Pass) > 0.45 * Reach || bLost || Vel.Size() < 5)
				{
					const double Side = Pass >= 0 ? 1.0 : -1.0;
					Pos.Y += Side * (Reach - std::abs(Pass));
					Pos.Z = bAir ? std::max(Pos.Z, Slope::Height(Pos.X, Pos.Y)) : Slope::Height(Pos.X, Pos.Y);
					if (!bLost) Vel = Vel * 0.94;
					Impact = std::max(Impact, 0.3);
					continue;
				}
				Rail = -1;
				Crash();
				// Move toward the lane, so that the rider does not hit the same object again.
				const double Middle = Slope::Center(Pos.X) + (Slope::Active().Lanes ? Slope::NearStrand(*Slope::Active().Lanes, Pos.X, Pos.Y - Slope::Center(Pos.X)) : 0.0);
				Pos.Y += (Middle > Pos.Y ? 1.0 : -1.0) * 2.5;
				Pos.Z = Slope::Height(Pos.X, Pos.Y);
				bAir = false;
				return;
			}
		}
	}

	/** The large things of CourseFeatures.h: trees, wrecks, trestles and the sides of the long lines. */
	void HitSolids()
	{
		if (Tunnel >= 0) return; // They stand on the snow above.
		if (Rail >= 0 || CrashLeft > 0) return;
		const Slope::Solid* Hit = nullptr;
		Vec Near;
		Slope::TouchSolids(Pos, [&Hit, &Near](const Slope::Solid& S, const Vec& P) { if (!Hit || (Hit->bSoft && !S.bSoft)) { Hit = &S; Near = P; } });
		if (!Hit || (bNoCrash && !Hit->bSoft)) return;
		Vec Away{Pos.X - Near.X, Pos.Y - Near.Y, 0};
		Away = Away.Size() > 1e-3 ? Away.Unit() : Vec{0, Slope::Center(Pos.X) > Pos.Y ? 1.0 : -1.0, 0};
		const double Into = -Vel.Dot(Away);
		// How far the way of the rider passes from the middle of a hard thing. A touch at the side is only a bump, as for a tree.
		const double Pass = (Vel.X * (Pos.Y - Near.Y) - Vel.Y * (Pos.X - Near.X)) / std::max(0.1, std::hypot(Vel.X, Vel.Y));
		const bool bRound = (Hit->B - Hit->A).Size() < Hit->R;
		if (!Hit->bSoft && bRound && (bLost || Vel.Size() < 5 || std::abs(Pass) > 0.45 * Hit->R))
		{
			Pos.Y += (Pass >= 0 ? 1.0 : -1.0) * std::max(0.05, Hit->R - std::abs(Pass));
			Pos.Z = bAir ? std::max(Pos.Z, Slope::Height(Pos.X, Pos.Y)) : Slope::Height(Pos.X, Pos.Y);
			if (!bLost) Vel = Vel * 0.94;
			Impact = std::max(Impact, 0.3);
			return;
		}
		if (Hit->bSoft && (bNoCrash || bLost || Into <= T.RailCrash))
		{
			// The same rule as for the side of a rail: slides along it and moves a little away from it.
			Pos.X = Near.X + Away.X * Hit->R;
			Pos.Y = Near.Y + Away.Y * Hit->R;
			if (!bAir) Pos.Z = Slope::Height(Pos.X, Pos.Y);
			if (Into <= 0) return;
			Vel = (Vel + Away * (Into * 1.3)) * (1.0 - 0.02 * std::min(Into, 20.0));
			Heading = std::clamp(std::atan2(Vel.Y, Vel.X) / Rad, -85.0, 85.0);
			Impact = std::max(Impact, Into / 15.0);
			return;
		}
		if (!bLost && Vel.Size() > 5) Crash(); // A slow touch is not a crash.
		// Beside the object, so that the rider can go on without a second crash.
		const Slope::Course& C = Slope::Active();
		const double Off = Pos.Y - Slope::Center(Pos.X);
		const bool bLane = !C.Lanes || Slope::LaneGap(*C.Lanes, Pos.X, Off) < 0;
		const double To = bLane ? Away.Y : Slope::NearStrand(*C.Lanes, Pos.X, Off) - Off, Side = To >= 0 ? 1.0 : -1.0;
		Vel.X = std::max(Vel.X, 0.0);
		Vel.Y = Side * std::max(1.0, Side * Vel.Y);
		for (int Try = 0; Try < 12; ++Try)
		{
			bool bFree = true;
			Slope::TouchSolids({Pos.X, Pos.Y, Slope::Height(Pos.X, Pos.Y)}, [&bFree](const Slope::Solid&, const Vec&) { bFree = false; });
			if (bFree) break;
			Pos.Y += Side * 0.5;
		}
		Pos.Y += Side * 0.8;
		Heading = std::clamp(std::atan2(Vel.Y, std::max(Vel.X, 0.1)) / Rad, -60.0, 60.0);
		Pos.Z = Slope::Height(Pos.X, Pos.Y);
		bAir = false;
	}

	void AddTrick(int Points, const std::string& Name)
	{
		if (bFinished || Points <= 0) return;
		LastPoints = Points;
		LastTrick = Name;
		++TrickCount;
		++Combo;
		ComboPoints += Points;
		ComboLeft = T.ComboTime;
		if (bRush)
		{
			RushLeft = std::min(T.RushTime, RushLeft + Points / 250.0);
			return;
		}
		Boost = std::min(1.0, Boost + Points / 2500.0);
		if (Boost >= 1.0)
		{
			bRush = true;
			RushLeft = T.RushTime;
		}
	}

	void BankCombo()
	{
		Score += static_cast<int>(ComboPoints * ComboFactor());
		Combo = ComboPoints = 0;
	}

	void StepScore(double Dt)
	{
		// The clocks stop in the air and on rails, so rails keep a combo and a rush alive.
		if (bAir || Rail >= 0) return;
		if (Combo > 0 && (ComboLeft -= Dt) <= 0) BankCombo();
		if (bRush && (RushLeft -= Dt) <= 0)
		{
			bRush = false;
			Boost = 0.35;
		}
	}

	void Land(bool bOnRail = false)
	{
		bAir = false;
		LastAirTime = AirTime;
		Charge = 0;
		const Vec N = GroundUp();
		Impact = std::clamp(-Vel.Dot(N) / 25.0, 0.0, 1.0);
		Vel = Vel - N * std::min(0.0, Vel.Dot(N));

		// Small bumps are not tricks and cannot cause a crash.
		// The angles are stricter when the rider still spins at more than half speed.
		const auto Safe = [this](double Rate) { return std::abs(Rate) > 0.5 * T.SpinRate ? T.SpinningLanding : 1.0; };
		const bool bBad = std::abs(Off(Yaw, 180)) > T.CrashYaw * Safe(YawRate) || std::abs(Off(Flip, 360)) > T.CrashFlip * Safe(FlipRate);
		if (AirTime > 0.3 && bBad && !bNoCrash)
		{
			// The last trick stays in memory, so that a crash does not make a repeat worth full points.
			Crash();
			return;
		}

		const int Halves = AirTime > 0.3 ? HalfTurns() : 0;
		const int Flips = AirTime > 0.3 ? static_cast<int>(std::abs(std::lround(Flip / 360.0))) : 0;
		// A signature trick only counts if the rider lets go before the landing.
		if (Info(GrabNow).bSignature) GrabTimes[static_cast<size_t>(GrabNow)] = 0;
		double Grabs = 0;
		if (AirTime > 0.3) for (int I = 1; I < GrabCount; ++I) Grabs += GrabValue(I);
		std::string Name = AirTime > 0.3 ? AirName(true) : "";
		GrabNow = Grab::None;
		if (Halves % 2 != 0) bSwitch = !bSwitch;
		Yaw = Off(Yaw, 180);
		Flip = Off(Flip, 360);
		int Points = std::abs(Halves) * 100 + Flips * 400 + static_cast<int>(Grabs);
		if (Halves != 0 && Flips > 0) Points = Points * 3 / 2; // Combined rotations are worth more.
		if (Points == 0 || bFinished) return;
		if (bOnRail) { Points += 100; Name += " to Rail"; }
		if (bFromRail) { Points += 100; Name += " off Rail"; }
		bLastRepeat = std::find(Recent.begin(), Recent.end(), Name) != Recent.end();
		if (bLastRepeat) Points /= 2;
		else { Recent[2] = Recent[1]; Recent[1] = Recent[0]; Recent[0] = Name; }
		AddTrick(Points, Name);
	}
};
}
