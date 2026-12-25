#pragma once

// Rider poses. Plain C++ with no Unreal types, so that Art/pose_dump.cpp can use the same code for pose pictures.
// Units: metres and degrees. Axes of the board: X = nose, Y = right, Z = up, 0 = bottom of the board in the middle.
// The rider stands sideways with the left foot in front, and the chest points to +Y.
// Each body part has its pivot at a joint. Without rotation it hangs along -Z and its front is +X (Art/make_models.py).

#include "Course.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace RiderPose
{
using RiderSim::Rad;
using RiderSim::Vec;

/** Rotation. FQuat(X, Y, Z, W) gives the same result in Unreal axes. */
struct Quat
{
	double X = 0, Y = 0, Z = 0, W = 1;
	Quat operator*(const Quat& B) const
	{
		return {W * B.X + X * B.W + Y * B.Z - Z * B.Y, W * B.Y - X * B.Z + Y * B.W + Z * B.X,
			W * B.Z + X * B.Y - Y * B.X + Z * B.W, W * B.W - X * B.X - Y * B.Y - Z * B.Z};
	}
	Vec operator*(const Vec& V) const
	{
		const Vec T{2 * (Y * V.Z - Z * V.Y), 2 * (Z * V.X - X * V.Z), 2 * (X * V.Y - Y * V.X)};
		return {V.X + W * T.X + Y * T.Z - Z * T.Y, V.Y + W * T.Y + Z * T.X - X * T.Z, V.Z + W * T.Z + X * T.Y - Y * T.X};
	}
};

inline Vec Cross(const Vec& A, const Vec& B) { return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X}; }

/** Lean moves the top toward -Y, bend moves the top toward +X, turn moves X toward Y. */
inline Quat Lean(double Degrees) { return {std::sin(Degrees * Rad / 2), 0, 0, std::cos(Degrees * Rad / 2)}; }
inline Quat Bend(double Degrees) { return {0, std::sin(Degrees * Rad / 2), 0, std::cos(Degrees * Rad / 2)}; }
inline Quat Turn(double Degrees) { return {0, 0, std::sin(Degrees * Rad / 2), std::cos(Degrees * Rad / 2)}; }

/** Rotation of a limb that points along Down and has its front near Front. */
inline Quat Limb(const Vec& Down, const Vec& Front)
{
	const Vec Z = Down.Unit() * -1.0;
	const Vec X = (Front - Z * Front.Dot(Z)).Unit();
	const Vec Y = Cross(Z, X);
	const double Trace = X.X + Y.Y + Z.Z;
	if (Trace > 0)
	{
		const double S = 2 * std::sqrt(Trace + 1);
		return {(Y.Z - Z.Y) / S, (Z.X - X.Z) / S, (X.Y - Y.X) / S, S / 4};
	}
	if (X.X > Y.Y && X.X > Z.Z)
	{
		const double S = 2 * std::sqrt(std::max(1e-12, 1 + X.X - Y.Y - Z.Z));
		return {S / 4, (Y.X + X.Y) / S, (Z.X + X.Z) / S, (Y.Z - Z.Y) / S};
	}
	if (Y.Y > Z.Z)
	{
		const double S = 2 * std::sqrt(std::max(1e-12, 1 + Y.Y - X.X - Z.Z));
		return {(Y.X + X.Y) / S, S / 4, (Z.Y + Y.Z) / S, (Z.X - X.Z) / S};
	}
	const double S = 2 * std::sqrt(std::max(1e-12, 1 + Z.Z - X.X - Y.Y));
	return {(Z.X + X.Z) / S, (Z.Y + Y.Z) / S, S / 4, (X.Y - Y.X) / S};
}

enum Part { Board, Pelvis, Torso, Head, UpperArmL, UpperArmR, LowerArmL, LowerArmR, HandL, HandR,
	UpperLegL, UpperLegR, LowerLegL, LowerLegR, BootL, BootR, PartCount };

/** The file of each part in Art/models. Left and right limbs use the same model. */
inline const char* PartModel(int Index)
{
	static const char* const Names[PartCount] = {"board", "rider_pelvis", "rider_torso", "rider_head", "rider_upper_arm", "rider_upper_arm",
		"rider_lower_arm", "rider_lower_arm", "rider_hand_l", "rider_hand_r", "rider_upper_leg", "rider_upper_leg",
		"rider_lower_leg", "rider_lower_leg", "rider_boot", "rider_boot"};
	return Names[Index];
}

struct Placed { Vec Pos; Quat Rot; };
using Body = std::array<Placed, PartCount>;

// Sizes of the models.
constexpr double Stance = 0.25, Duck = 15, AnkleY = -0.055, AnkleZ = 0.150;
constexpr double HipSide = 0.10, UpperLeg = 0.40, LowerLeg = 0.40;
constexpr double WaistUp = 0.10, NeckUp = 0.47, ShoulderUp = 0.39, ShoulderSide = 0.19, UpperArm = 0.28, LowerArm = 0.25;

constexpr double Grip = 0.105;  // From the wrist to the middle of the closed glove.

/**
 * One pose. "Open" angles turn from the toe side (0) toward the nose (90).
 * Arms give the way from the shoulder to the wrist, in board axes. Front = the arm near the nose.
 * A hand with Hold 1 stays on its point of the board. The legs and arms bend to fit.
 */
struct Pose
{
	Vec Hips{-0.03, -0.14, 0.80};
	double HipOpen = 18, HipBend = 18;
	double ChestOpen = 40, ChestBend = 30, ChestSide = 0; // Side: toward the nose.
	double LookOpen = 78, LookDown = 6;
	Vec ArmFront{0.43, 0.15, -0.17}, ArmBack{-0.41, -0.02, -0.22};
	Vec HoldFrontAt{0.07, 0.135, 0.012}, HoldBackAt{-0.07, 0.135, 0.012}; // Points on the board.
	double HoldFront = 0, HoldBack = 0;
	Vec BoardAt;
	double BoardPitch = 0, BoardRoll = 0;                 // Pitch: nose up. Roll: toe side up.
	double Twist = 0;                                     // Turns the upper body to the right.
	double Carve = 0;                                     // Leans board and rider toward +Y.
};

/** Calls F(value in A, value in B) for each number. */
template <class Function>
void EachNumber(Pose& A, const Pose& B, Function F)
{
	const auto Three = [&F](Vec& P, const Vec& Q) { F(P.X, Q.X); F(P.Y, Q.Y); F(P.Z, Q.Z); };
	Three(A.Hips, B.Hips); Three(A.ArmFront, B.ArmFront); Three(A.ArmBack, B.ArmBack);
	Three(A.HoldFrontAt, B.HoldFrontAt); Three(A.HoldBackAt, B.HoldBackAt); Three(A.BoardAt, B.BoardAt);
	F(A.HoldFront, B.HoldFront); F(A.HoldBack, B.HoldBack);
	F(A.HipOpen, B.HipOpen); F(A.HipBend, B.HipBend);
	F(A.ChestOpen, B.ChestOpen); F(A.ChestBend, B.ChestBend); F(A.ChestSide, B.ChestSide);
	F(A.LookOpen, B.LookOpen); F(A.LookDown, B.LookDown);
	F(A.BoardPitch, B.BoardPitch); F(A.BoardRoll, B.BoardRoll);
	F(A.Twist, B.Twist); F(A.Carve, B.Carve);
}

inline Pose Mix(Pose A, const Pose& B, double Part01)
{
	EachNumber(A, B, [Part01](double& P, double Q) { P += (Q - P) * Part01; });
	return A;
}

inline Pose Ride() { return Pose(); }

/** Deep, with the chest low, one arm forward and one arm back. */
inline Pose Crouch()
{
	Pose P;
	P.Hips = {-0.06, -0.21, 0.57};
	P.HipOpen = 22; P.HipBend = 42;
	P.ChestOpen = 34; P.ChestBend = 64;
	P.LookDown = 0;
	P.ArmFront = {0.40, 0.20, -0.22}; P.ArmBack = {-0.40, -0.24, 0.10};
	return P;
}

/** Low and long: the chest over the front knee, one hand forward and one hand behind the back. */
inline Pose Tuck()
{
	Pose P;
	P.Hips = {-0.10, -0.20, 0.50};
	P.HipOpen = 40; P.HipBend = 42;
	P.ChestOpen = 62; P.ChestBend = 74;
	P.LookOpen = 84; P.LookDown = 0;
	P.ArmFront = {0.38, 0.12, -0.24}; P.ArmBack = {-0.45, -0.20, 0.02};
	return P;
}

/** Compact: the board comes up to the body, and the arms are wide. */
inline Pose Air()
{
	Pose P;
	P.Hips = {-0.06, -0.20, 0.80};
	P.HipOpen = 16; P.HipBend = 44;
	P.ChestOpen = 32; P.ChestBend = 54;
	P.LookOpen = 74; P.LookDown = 12;
	P.ArmFront = {0.46, 0.14, -0.08}; P.ArmBack = {-0.40, -0.18, 0.26};
	P.BoardAt = {0.03, 0.02, 0.23}; P.BoardPitch = 14; P.BoardRoll = 4;
	return P;
}

/** A ball for flips. */
inline Pose Ball()
{
	Pose P = Air();
	P.Hips = {-0.03, -0.24, 0.80};
	P.HipBend = 58;
	P.ChestBend = 88; P.ChestOpen = 14;
	P.LookDown = 30; P.LookOpen = 40;
	P.ArmFront = {0.22, 0.10, -0.44}; P.ArmBack = {-0.22, 0.10, -0.44};
	P.BoardAt = {0.0, 0.04, 0.36}; P.BoardPitch = 5; P.BoardRoll = 10;
	return P;
}

/** Just before a landing: longer legs and open arms. */
inline Pose Reach()
{
	Pose P;
	P.Hips = {-0.04, -0.14, 0.84};
	P.HipBend = 20;
	P.ChestOpen = 30; P.ChestBend = 30;
	P.LookDown = 22;
	P.ArmFront = {0.46, 0.14, 0.06}; P.ArmBack = {-0.42, -0.06, 0.24};
	P.BoardAt = {0.0, 0.0, 0.05}; P.BoardPitch = 6;
	return P;
}

/** The legs take the landing. */
inline Pose Land()
{
	Pose P;
	P.Hips = {-0.05, -0.23, 0.48};
	P.HipOpen = 12; P.HipBend = 44;
	P.ChestOpen = 22; P.ChestBend = 62;
	P.LookDown = 12;
	P.ArmFront = {0.47, 0.14, -0.06}; P.ArmBack = {-0.47, 0.04, -0.02};
	return P;
}

enum GrabStyle { GrabNone, GrabMute, GrabIndy, GrabMelon, GrabStalefish, GrabNose, GrabTail, GrabMethod, GrabCount };

inline const char* GrabName(int Style)
{
	static const char* const Names[GrabCount] = {"", "Mute", "Indy", "Melon", "Stalefish", "Nose", "Tail", "Method"};
	return Style >= 0 && Style < GrabCount ? Names[Style] : "";
}

/** One hand holds the board. The other arm goes high and wide. Tweak 0 to 1 adds board tilt and makes the free arm straight. */
inline Pose Grab(int Style, double Tweak)
{
	Pose P = Air();
	P.BoardAt = {0.0, 0.02, 0.32};
	switch (Style)
	{
	case GrabIndy: // Back hand, toe edge. The back knee is more bent.
		P.Hips = {0.05, -0.23, 0.82};
		P.HipOpen = 26; P.HipBend = 52;
		P.ChestOpen = 48; P.ChestBend = 74; P.ChestSide = -6;
		P.BoardPitch = -20; P.BoardRoll = 16;
		P.HoldBack = 1; P.HoldBackAt = {-0.07, 0.135, 0.012};
		P.ArmFront = {0.30, -0.20, 0.38};
		break;
	case GrabMelon: // Front hand, heel edge.
		P.Hips = {-0.02, -0.08, 0.82};
		P.HipOpen = 24; P.HipBend = 26;
		P.ChestOpen = 48; P.ChestBend = 34; P.ChestSide = 34;
		P.BoardAt = {0.0, -0.02, 0.36}; P.BoardPitch = 16; P.BoardRoll = -20;
		P.HoldFront = 1; P.HoldFrontAt = {0.06, -0.135, 0.012};
		P.ArmBack = {-0.32, 0.14, 0.38};
		break;
	case GrabStalefish: // Back hand, heel edge. The arm goes behind the back knee.
		P.Hips = {0.04, -0.10, 0.82};
		P.HipOpen = -6; P.HipBend = 30;
		P.ChestOpen = -16; P.ChestBend = 38; P.ChestSide = -30;
		P.LookOpen = 60;
		P.BoardAt = {0.0, -0.02, 0.36}; P.BoardPitch = -16; P.BoardRoll = -16;
		P.HoldBack = 1; P.HoldBackAt = {-0.06, -0.135, 0.012};
		P.ArmFront = {0.36, 0.12, 0.36};
		break;
	case GrabNose: // Front hand on the nose. The front knee is more bent.
		P.Hips = {-0.12, -0.18, 0.82};
		P.HipOpen = 34; P.HipBend = 46;
		P.ChestOpen = 58; P.ChestBend = 66; P.ChestSide = 8;
		P.BoardAt = {-0.10, 0.02, 0.27}; P.BoardPitch = 30; P.BoardRoll = 4;
		P.HoldFront = 1; P.HoldFrontAt = {0.765, 0.03, 0.095};
		P.ArmBack = {-0.38, -0.22, 0.28};
		break;
	case GrabTail: // Back hand on the tail. The back knee is more bent.
		P.Hips = {0.12, -0.18, 0.82};
		P.HipOpen = -14; P.HipBend = 42;
		P.ChestOpen = -34; P.ChestBend = 58; P.ChestSide = -14;
		P.LookOpen = 44;
		P.BoardAt = {0.10, 0.02, 0.27}; P.BoardPitch = -30; P.BoardRoll = 4;
		P.HoldBack = 1; P.HoldBackAt = {-0.765, 0.03, 0.095};
		P.ArmFront = {0.40, 0.06, 0.34};
		break;
	case GrabMethod: // Front hand, heel edge. The back is arched and the board is up behind the rider.
		P.Hips = {0.0, 0.08, 0.80};
		P.HipOpen = 14; P.HipBend = -24;
		P.ChestOpen = 40; P.ChestBend = -14; P.ChestSide = 30;
		P.LookDown = 4;
		P.BoardAt = {-0.02, -0.34, 0.44}; P.BoardPitch = 12; P.BoardRoll = -58;
		P.HoldFront = 1; P.HoldFrontAt = {0.11, -0.135, 0.012};
		P.ArmBack = {-0.30, 0.10, 0.42};
		break;
	default: // Mute: front hand, toe edge.
		P.Hips = {-0.05, -0.23, 0.82};
		P.HipOpen = 4; P.HipBend = 52;
		P.ChestOpen = -4; P.ChestBend = 74; P.ChestSide = 6;
		P.LookOpen = 62;
		P.BoardPitch = 20; P.BoardRoll = 16;
		P.HoldFront = 1; P.HoldFrontAt = {0.07, 0.135, 0.012};
		P.ArmBack = {-0.30, -0.20, 0.38};
		break;
	}
	const double Tilt = 0.65 + 0.55 * Tweak;
	P.BoardPitch *= Tilt;
	P.BoardRoll *= Style == GrabMethod ? 0.85 + 0.25 * Tweak : Tilt;
	Vec& Free = P.HoldFront > 0 ? P.ArmBack : P.ArmFront;
	Free = Free * (0.86 + 0.14 * Tweak);
	return P;
}

/** Chooses a grab when the button goes down, and keeps it until release. */
struct GrabChooser
{
	int Style = GrabNone;
	double Held = 0;
	bool bLeft = false, bRight = false;

	/** Forward: steer stick, -1 back to 1 forward. */
	void Step(bool bL1, bool bR1, bool bL2, bool bExtraIndy, double Forward, double Dt)
	{
		if (!bL1 && !bR1 && !bL2 && !bExtraIndy)
		{
			*this = GrabChooser();
			return;
		}
		bLeft |= bL1;
		bRight |= bR1;
		const bool bStart = Style == GrabNone;
		if (!bStart) Held += Dt;
		if (bStart && bL2) Style = GrabMethod;
		else if (bLeft && bRight && Held <= 0.15) Style = GrabMethod;
		else if (bStart && bL1) Style = Forward > 0.5 ? GrabNose : Forward < -0.5 ? GrabMelon : GrabMute;
		else if (bStart && bR1) Style = Forward > 0.5 ? GrabStalefish : Forward < -0.5 ? GrabTail : GrabIndy;
		else if (bStart) Style = GrabIndy;
	}
};

/** On a rail: low, with wide arms. */
inline Pose Slide()
{
	Pose P;
	P.Hips = {0.00, -0.20, 0.60};
	P.HipOpen = 14; P.HipBend = 36;
	P.ChestOpen = 26; P.ChestBend = 48;
	P.LookDown = 12;
	P.ArmFront = {0.47, 0.12, 0.00}; P.ArmBack = {-0.45, -0.08, 0.10};
	return P;
}

/** The pawn lies on its toe side, so +Y is down. The arms move while the rider slides. */
inline Pose Crash(double Time)
{
	const double Swing = std::sin(Time * 13);
	Pose P;
	P.Hips = {0.06, -0.10, 0.78};
	P.HipOpen = 12; P.HipBend = 2;
	P.ChestOpen = -14 + 8 * Swing; P.ChestBend = -6; P.ChestSide = 14;
	P.LookOpen = 40; P.LookDown = -20;
	P.ArmFront = {0.42, 0.05 - 0.12 * Swing, 0.24}; P.ArmBack = {-0.30, 0.02 + 0.14 * Swing, 0.38};
	P.BoardRoll = 12 * Swing; P.BoardPitch = -10;
	return P;
}

/** What the rider does now. Values come from RiderSim::Rider and the input. */
struct State
{
	bool bAir = false, bCrouch = false, bTuck = false, bRail = false, bCrash = false;
	bool bSwitch = false;  // Rides with the tail in front, after a half turn.
	int Style = GrabNone;
	double Tweak = 0;      // 0 to 1 while the player holds a grab.
	double Near = 0;       // 0 to 1 just before a landing.
	double Steer = 0;      // -1 left, 1 right.
	double WindYaw = 0, WindFlip = 0;   // Trick charge, -1 to 1.
	double YawRate = 0, FlipRate = 0;   // Part of the normal spin speed, about -1.7 to 1.7.
	double Impact = 0;                  // 0 to 1.
	double Fast = 0;                    // Speed, 0 to 1.
	double Time = 0;
};

inline Pose Target(const State& S)
{
	Pose P = S.bCrash ? Crash(S.Time) : S.bAir ? Air() : S.bRail ? Slide() : S.bTuck ? Tuck() : S.bCrouch ? Crouch() : Ride();
	if (S.bCrash) return P;
	const double Side = S.bSwitch ? -1 : 1; // Travel axes to board axes.
	const bool bGrab = S.bAir && S.Style != GrabNone;
	if (bGrab)
	{
		P = Grab(S.Style, S.Tweak);
	}
	else if (S.bAir)
	{
		const double Flip = std::clamp(std::abs(S.FlipRate) * 0.9, 0.0, 1.0);
		P = Mix(Mix(P, Ball(), Flip), Reach(), S.Near * (1 - Flip));
	}
	else
	{
		P = Mix(P, Land(), std::clamp(S.Impact * 1.6, 0.0, 1.0));
	}
	// Small motion, so that the rider is never frozen.
	const double Sway = std::sin(S.Time * 5.3), Bump = std::sin(S.Time * 21.0) * S.Fast;
	P.ArmFront.Z += 0.025 * Sway;
	P.ArmBack.Z -= 0.025 * Sway;
	if (!S.bAir) P.Hips.Z += 0.007 * Bump;

	if (S.bSwitch)
	{
		// The same pose toward the tail.
		std::swap(P.ArmFront, P.ArmBack);
		std::swap(P.HoldFront, P.HoldBack);
		std::swap(P.HoldFrontAt, P.HoldBackAt);
		for (Vec* V : {&P.Hips, &P.ArmFront, &P.ArmBack, &P.HoldFrontAt, &P.HoldBackAt, &P.BoardAt}) V->X = -V->X;
		for (double* V : {&P.HipOpen, &P.ChestOpen, &P.ChestSide, &P.LookOpen, &P.BoardPitch}) *V = -*V;
	}
	if (S.bAir)
	{
		const double Spin = std::clamp(S.YawRate, -1.0, 1.0);
		P.Twist = Spin * (bGrab ? 6 : 26); // The shoulders lead the spin, and the head looks into it.
		P.LookOpen -= Spin * 24;
	}
	else
	{
		// The upper body turns away from the spin while the trick charges, and leans away from the flip.
		P.Twist = -50 * S.WindYaw;
		P.Hips.X -= Side * 0.09 * S.WindFlip;
		P.ArmFront.X -= Side * 0.12 * S.WindFlip;
		P.ArmBack.X -= Side * 0.12 * S.WindFlip;
		P.ChestSide -= Side * 20 * S.WindFlip;
		P.Hips.Z -= 0.05 * std::max(std::abs(S.WindYaw), std::abs(S.WindFlip));
		if (!S.bRail) P.Carve = Side * S.Steer * (S.bTuck ? 12 : 20);
	}
	return P;
}

/** Moves a pose toward a target. It starts and ends softly, and does not depend on the frame rate. */
struct Mover
{
	Pose Middle, Now;
	void Snap(const Pose& Wanted) { Middle = Now = Wanted; }
	/** Seconds: time for 90 percent of the way. */
	void Step(const Pose& Wanted, double Seconds, double Dt)
	{
		const double Part01 = 1 - std::exp(-3.9 * Dt / Seconds);
		Middle = Mix(Middle, Wanted, Part01);
		Now = Mix(Now, Middle, Part01);
	}
};

/** Finds the middle joint. End moves nearer if the limb is too short. */
inline Vec Joint(const Vec& Start, Vec& End, double A, double B, const Vec& Toward, double Longest = 0.998)
{
	const Vec Line = End - Start;
	const double Far = std::clamp(Line.Size(), std::abs(A - B) + 0.02, (A + B) * Longest);
	const Vec Along = Line.Unit();
	End = Start + Along * Far;
	const double Part01 = (A * A - B * B + Far * Far) / (2 * Far);
	const Vec Out = (Toward - Along * Toward.Dot(Along)).Unit();
	return Start + Along * Part01 + Out * std::sqrt(std::max(0.0, A * A - Part01 * Part01));
}

/** Point of the board that a hand holds. Side 0 = left hand, near the nose. */
inline Vec HoldPoint(const Pose& P, int Side)
{
	return P.BoardAt + Bend(-P.BoardPitch) * (Lean(P.BoardRoll) * (Side == 0 ? P.HoldFrontAt : P.HoldBackAt));
}

inline Body Solve(const Pose& P)
{
	Body Out;
	const Quat All = Lean(-P.Carve);
	const Quat BoardRot = Bend(-P.BoardPitch) * Lean(P.BoardRoll);
	const Quat HipRot = Turn(90 - P.HipOpen + 0.35 * P.Twist) * Bend(P.HipBend);
	const Quat ChestRot = Turn(90 - P.ChestOpen + P.Twist) * Bend(P.ChestBend) * Lean(P.ChestSide);
	const double Hold[2] = {P.HoldFront, P.HoldBack};

	// The boots stay in the bindings.
	Vec Ankle[2], Foot[2], Hip[2], Shoulder[2];
	for (int I = 0; I < 2; ++I)
	{
		const double Side = I == 0 ? 1 : -1; // Left foot = nose side.
		Ankle[I] = P.BoardAt + BoardRot * Vec{Side * Stance, AnkleY, AnkleZ};
		const Quat FootRot = BoardRot * Turn(90 - Side * Duck);
		Foot[I] = FootRot * Vec{1, 0, 0};
		Out[BootL + I] = {Ankle[I], FootRot};
		// From the hips to the joints. The left side of a part is -Y.
		Hip[I] = HipRot * Vec{0, -Side * HipSide, 0};
		Shoulder[I] = HipRot * Vec{0, 0, WaistUp} + ChestRot * Vec{0, -Side * ShoulderSide, ShoulderUp};
	}

	// If a leg or a holding arm is too short, the hips move.
	Vec Hips = P.Hips;
	for (int Try = 0; Try < 16; ++Try)
	{
		for (int I = 0; I < 2; ++I)
		{
			const Vec Arm = HoldPoint(P, I) - (Hips + Shoulder[I]);
			const double Short = Arm.Size() - (UpperArm + LowerArm + Grip) * 0.995;
			if (Hold[I] > 0 && Short > 0) Hips = Hips + Arm.Unit() * (Short * Hold[I]);
		}
		for (int I = 0; I < 2; ++I)
		{
			const Vec Leg = Ankle[I] - (Hips + Hip[I]);
			const double Over = Leg.Size() - (UpperLeg + LowerLeg) * 0.995;
			if (Over > 0) Hips = Hips + Leg.Unit() * Over;
			const double Under = 0.40 - Leg.Size(); // A knee cannot bend to less than 60 degrees.
			if (Under > 0) Hips = Hips - Leg.Unit() * Under;
		}
	}
	Out[Board] = {P.BoardAt, BoardRot};
	Out[Pelvis] = {Hips, HipRot};

	for (int I = 0; I < 2; ++I)
	{
		const Vec Start = Hips + Hip[I];
		const Vec Toward = Foot[I] + BoardRot * Vec{I == 0 ? 0.35 : -0.35, 0, 0.35};
		Vec End = Ankle[I];
		const Vec Knee = Joint(Start, End, UpperLeg, LowerLeg, Toward);
		Out[UpperLegL + I] = {Start, Limb(Knee - Start, Toward)};
		Out[LowerLegL + I] = {Knee, Limb(End - Knee, Toward)};
	}

	const Vec Waist = Hips + HipRot * Vec{0, 0, WaistUp};
	Out[Torso] = {Waist, ChestRot};
	// The neck cannot turn more than 80 degrees from the chest.
	const double ChestYaw = 90 - P.ChestOpen + P.Twist;
	const double Look = ChestYaw + std::clamp(90 - P.LookOpen - ChestYaw, -80.0, 80.0);
	Out[Head] = {Waist + ChestRot * Vec{0.01, 0, NeckUp}, Turn(Look) * Bend(P.LookDown)};

	for (int I = 0; I < 2; ++I)
	{
		const double Side = I == 0 ? -1 : 1;
		const Vec Start = Hips + Shoulder[I];
		// A free arm turns with the upper body. A holding arm includes the glove.
		const Vec Free = Start + Turn(P.Twist) * (I == 0 ? P.ArmFront : P.ArmBack);
		Vec End = Free + (HoldPoint(P, I) - Free) * Hold[I];
		const Vec Toward = ChestRot * Vec{-0.55, Side * 0.55, -0.65};
		const double Fore = LowerArm + Grip * Hold[I];
		const Vec Elbow = Joint(Start, End, UpperArm, Fore, Toward, 0.985 + 0.013 * Hold[I]);
		const Quat Low = Limb(End - Elbow, Toward * -1.0);
		Out[UpperArmL + I] = {Start, Limb(Elbow - Start, Toward * -1.0)};
		Out[LowerArmL + I] = {Elbow, Low};
		Out[HandL + I] = {Elbow + (End - Elbow).Unit() * LowerArm, Low};
	}

	for (Placed& One : Out)
	{
		One.Pos = All * One.Pos;
		One.Rot = All * One.Rot;
	}
	return Out;
}
}
