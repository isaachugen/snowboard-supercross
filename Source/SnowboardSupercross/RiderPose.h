#pragma once

// Rider poses. Plain C++ with no Unreal types, so that Art/pose_dump.cpp can use the same code for pose pictures.
// Units: metres and degrees. Axes of the board: X = nose, Y = right, Z = up, 0 = bottom of the board in the middle.
// The rider stands sideways with the left foot in front, and the chest points to +Y.
// Each body part has its pivot at a joint. Without rotation it hangs along -Z and its front is +X (Art/make_models.py).

#include "Course.h"
#include "Tricks.h"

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

constexpr double SpinAxis = 0.05; // Height of the axis when the board spins on the palm.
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
	double Loose = 0;                                     // 1 = the boots are out of the bindings and go to these points.
	Vec FootFrontAt{Stance, AnkleY, AnkleZ}, FootBackAt{-Stance, AnkleY, AnkleZ};
	double PointFront = 0, PointBack = 0;                 // Toes down.
	double Carve = 0;                                     // Leans board and rider toward +Y.
	double HipTwist = 0;                                  // Turns the hips to the right. They follow the shoulders.
	double StepFront = 0, StepBack = 0;                   // 1 = this boot is out of its binding, at StepAt, to push on the snow.
	Vec StepAt{-0.10, 0.26, 0.17};
};

/** Calls F(value in A, value in B) for each number. */
template <class Function>
void EachNumber(Pose& A, const Pose& B, Function F)
{
	const auto Three = [&F](Vec& P, const Vec& Q) { F(P.X, Q.X); F(P.Y, Q.Y); F(P.Z, Q.Z); };
	Three(A.Hips, B.Hips); Three(A.ArmFront, B.ArmFront); Three(A.ArmBack, B.ArmBack);
	Three(A.HoldFrontAt, B.HoldFrontAt); Three(A.HoldBackAt, B.HoldBackAt); Three(A.BoardAt, B.BoardAt);
	Three(A.FootFrontAt, B.FootFrontAt); Three(A.FootBackAt, B.FootBackAt);
	F(A.Loose, B.Loose); F(A.PointFront, B.PointFront); F(A.PointBack, B.PointBack);
	F(A.HoldFront, B.HoldFront); F(A.HoldBack, B.HoldBack);
	F(A.HipOpen, B.HipOpen); F(A.HipBend, B.HipBend);
	F(A.ChestOpen, B.ChestOpen); F(A.ChestBend, B.ChestBend); F(A.ChestSide, B.ChestSide);
	F(A.LookOpen, B.LookOpen); F(A.LookDown, B.LookDown);
	F(A.BoardPitch, B.BoardPitch); F(A.BoardRoll, B.BoardRoll);
	F(A.Twist, B.Twist); F(A.Carve, B.Carve); F(A.HipTwist, B.HipTwist);
	F(A.StepFront, B.StepFront); F(A.StepBack, B.StepBack); Three(A.StepAt, B.StepAt);
}

inline Pose Mix(Pose A, const Pose& B, double Part01)
{
	EachNumber(A, B, [Part01](double& P, double Q) { P += (Q - P) * Part01; });
	return A;
}

inline Pose Ride() { return Pose(); }

/**
 * The pose in which Art/make_rider.py makes the skinned rider. Both sides are equal and the joints are half bent,
 * because the cloth keeps its shape best near this pose. After a change here, make the model again.
 */
inline Pose BindPose()
{
	Pose P;
	P.Hips = {0, -0.12, 0.86};
	P.HipOpen = 0; P.HipBend = 14;
	P.ChestOpen = 0; P.ChestBend = 24;
	P.LookOpen = 0; P.LookDown = 4;
	P.ArmFront = {0.32, 0.07, -0.36}; P.ArmBack = {-0.32, 0.07, -0.36};
	return P;
}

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

/** The first moment of a jump: long legs, and the arms swing up. */
inline Pose Stretch()
{
	Pose P;
	P.Hips = {0.0, -0.10, 0.90};
	P.HipBend = 8; P.ChestOpen = 34; P.ChestBend = 14;
	P.LookDown = 0;
	P.ArmFront = {0.42, 0.18, 0.20}; P.ArmBack = {-0.38, 0.06, 0.26};
	P.BoardPitch = 9;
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

using RiderSim::Grab;
using RiderSim::RailMove;

/** One hand holds the board. The other arm goes high and wide. Tweak 0 to 1 adds board tilt and makes the free arm straight. */
inline Pose HoldBoard(Grab Style, double Tweak)
{
	Pose P = Air();
	P.BoardAt = {0.0, 0.02, 0.32};
	switch (Style)
	{
	case Grab::Indy: // Back hand, toe edge. The back knee is more bent.
		P.Hips = {0.05, -0.23, 0.82};
		P.HipOpen = 26; P.HipBend = 52;
		P.ChestOpen = 48; P.ChestBend = 74; P.ChestSide = -6;
		P.BoardPitch = -20; P.BoardRoll = 16;
		P.HoldBack = 1; P.HoldBackAt = {-0.07, 0.135, 0.012};
		P.ArmFront = {0.30, -0.20, 0.38};
		break;
	case Grab::Melon: // Front hand, heel edge.
		P.Hips = {-0.02, -0.08, 0.82};
		P.HipOpen = 24; P.HipBend = 26;
		P.ChestOpen = 48; P.ChestBend = 34; P.ChestSide = 34;
		P.BoardAt = {0.0, -0.02, 0.36}; P.BoardPitch = 16; P.BoardRoll = -20;
		P.HoldFront = 1; P.HoldFrontAt = {0.06, -0.135, 0.012};
		P.ArmBack = {-0.32, 0.14, 0.38};
		break;
	case Grab::Stalefish: // Back hand, heel edge. The arm goes behind the back knee.
		P.Hips = {0.04, -0.10, 0.82};
		P.HipOpen = -6; P.HipBend = 30;
		P.ChestOpen = -16; P.ChestBend = 38; P.ChestSide = -30;
		P.LookOpen = 60;
		P.BoardAt = {0.0, -0.02, 0.36}; P.BoardPitch = -16; P.BoardRoll = -16;
		P.HoldBack = 1; P.HoldBackAt = {-0.06, -0.135, 0.012};
		P.ArmFront = {0.36, 0.12, 0.36};
		break;
	case Grab::Nose: // Front hand on the nose. The front knee is more bent.
		P.Hips = {-0.12, -0.18, 0.82};
		P.HipOpen = 34; P.HipBend = 46;
		P.ChestOpen = 58; P.ChestBend = 66; P.ChestSide = 8;
		P.BoardAt = {-0.10, 0.02, 0.27}; P.BoardPitch = 30; P.BoardRoll = 4;
		P.HoldFront = 1; P.HoldFrontAt = {0.765, 0.03, 0.095};
		P.ArmBack = {-0.38, -0.22, 0.28};
		break;
	case Grab::Tail: // Back hand on the tail. The back knee is more bent.
		P.Hips = {0.12, -0.18, 0.82};
		P.HipOpen = -14; P.HipBend = 42;
		P.ChestOpen = -34; P.ChestBend = 58; P.ChestSide = -14;
		P.LookOpen = 44;
		P.BoardAt = {0.10, 0.02, 0.27}; P.BoardPitch = -30; P.BoardRoll = 4;
		P.HoldBack = 1; P.HoldBackAt = {-0.765, 0.03, 0.095};
		P.ArmFront = {0.40, 0.06, 0.34};
		break;
	case Grab::Method: // Front hand, heel edge. The back is arched and the board is up behind the rider.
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
	P.BoardRoll *= Style == Grab::Method ? 0.85 + 0.25 * Tweak : Tilt;
	Vec& Free = P.HoldFront > 0 ? P.ArmBack : P.ArmFront;
	Free = Free * (0.86 + 0.14 * Tweak);
	return P;
}

/**
 * The three signature tricks. The feet leave the bindings (Loose), so the board can be far from the body.
 * Tweak moves the pose while the player holds it.
 */
inline Pose Signature(Grab Style, double Tweak)
{
	Pose P = Air();
	P.Loose = 1;
	if (Style == Grab::CorniceBreaker)
	{
		// Both hands hold the tail. The board goes from high behind the head to the front, like a hammer.
		P.Hips = {-0.10, 0.0, 0.90};
		P.HipOpen = 90; P.HipBend = -12 + 26 * Tweak;
		P.ChestOpen = 90; P.ChestBend = -16 + 40 * Tweak;
		P.LookOpen = 90; P.LookDown = 14;
		P.HoldFront = P.HoldBack = 1;
		P.HoldFrontAt = {-0.60, -0.125, 0.012}; P.HoldBackAt = {-0.60, 0.125, 0.012};
		P.BoardPitch = 118 - 78 * Tweak; P.BoardRoll = 0;
		const double Up = P.BoardPitch * Rad;
		P.BoardAt = Vec{0.02 + 0.30 * Tweak, 0, 1.92} + Vec{std::cos(Up), 0, std::sin(Up)} * 0.60;
		P.FootFrontAt = {0.34, -0.12, 0.40}; P.FootBackAt = {-0.62, 0.12, 0.34};
		P.PointFront = 10; P.PointBack = 70;
	}
	else if (Style == Grab::Whiteout)
	{
		// The rear hand holds the tail. The body is one long line behind the board.
		const double Wave = 0.10 * Tweak;
		P.Hips = {-0.85, 0.02, 0.92 + 0.5 * Wave};
		P.HipOpen = 90; P.HipBend = 84;
		P.ChestOpen = 90; P.ChestBend = 80 - 6 * Tweak;
		P.LookOpen = 90; P.LookDown = 12;
		P.HoldFront = 0; P.HoldBack = 1; P.HoldBackAt = {-0.765, 0.03, 0.095};
		P.ArmFront = {-0.10, -0.50, 0.10 + 0.8 * Wave};
		P.BoardAt = {1.02, 0.14, 0.98}; P.BoardPitch = 8 + 10 * Tweak; P.BoardRoll = -24 * Tweak;
		P.FootFrontAt = {-1.61, -0.14 - Wave, 0.98 + 1.6 * Wave}; P.FootBackAt = {-1.62, 0.14 + Wave, 0.90 + Wave};
		P.PointFront = 92; P.PointBack = 92;
	}
	else
	{
		// The board stands on its tail on the rear palm. Mover::Spin turns it.
		P.Hips = {0.06, -0.05, 0.86};
		P.HipOpen = 30; P.HipBend = 8;
		P.ChestOpen = 26; P.ChestBend = 0; P.ChestSide = 12;
		P.LookOpen = -10; P.LookDown = -38;
		P.HoldFront = 0; P.HoldBack = 1; P.HoldBackAt = {-0.87, 0, SpinAxis};
		P.ArmFront = {0.46, 0.06, 0.12 + 0.12 * Tweak};
		P.BoardPitch = 90; P.BoardRoll = 0;
		P.BoardAt = {-0.16, 0.06, 2.82};
		P.FootFrontAt = {0.26, 0.10, 0.50}; P.FootBackAt = {-0.14, -0.22 - 0.10 * Tweak, 0.10};
		P.PointFront = 24; P.PointBack = 48;
	}
	return P;
}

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
	Grab Style = Grab::None;
	double Tweak = 0;      // 0 to 1 while the player holds a grab.
	double SlideYaw = 0;   // The board turns across the rail, degrees. SnowRiderPawn turns the whole rider, this turns the shoulders back.
	double PressPitch = 0; // Press on a rail, degrees. The front end down is positive.
	double Near = 0;       // 0 to 1 just before a landing.
	double Steer = 0;      // -1 left, 1 right.
	double WindYaw = 0, WindFlip = 0;   // Trick charge, -1 to 1.
	double YawRate = 0, FlipRate = 0;   // Part of the normal spin speed, about -1.7 to 1.7.
	double Impact = 0;                  // 0 to 1.
	double Fast = 0;                    // Speed, 0 to 1.
	double Time = 0;
	double Speed = 20;     // Metres per second. Below 6 the rider pushes with one foot.
	double Rise = 0;       // Speed up or down, metres per second. The legs take fast changes of it.
	double Charge = 0;     // 0 to 1 while the player holds the jump.
	double AirTime = 9;    // Seconds since the take-off.
	bool bRest = false;    // After the finish: no push.
};

inline Pose Target(const State& S)
{
	Pose P = S.bCrash ? Crash(S.Time) : S.bAir ? Air() : S.bRail ? Slide() : S.bTuck ? Tuck() : S.bCrouch ? Crouch() : Ride();
	if (S.bCrash) return P;
	const double Side = S.bSwitch ? -1 : 1; // Travel axes to board axes.
	const bool bGrab = S.bAir && S.Style != Grab::None;
	if (bGrab)
	{
		P = RiderSim::Info(S.Style).bSignature ? Signature(S.Style, S.Tweak) : HoldBoard(S.Style, S.Tweak);
	}
	else if (S.bAir)
	{
		const double Flip = std::clamp(std::abs(S.FlipRate) * 0.9, 0.0, 1.0);
		P = Mix(Mix(P, Ball(), Flip), Reach(), S.Near * (1 - Flip));
		P = Mix(P, Stretch(), 0.85 * (1 - 0.6 * Flip) * std::exp(-std::pow(S.AirTime / 0.17, 2)));
	}
	else
	{
		P = Mix(P, Land(), std::clamp(S.Impact * 1.9 - 0.25, 0.0, 1.0));
		if (S.bCrouch && !S.bRail)
		{
			// Before the jump the body goes lower and the arms go back, ready to swing.
			const double Load = std::clamp(S.Charge, 0.0, 1.0);
			P.Hips.Z -= 0.055 * Load;
			P.ChestBend += 6 * Load;
			P.ArmFront = P.ArmFront + Vec{-0.16, -0.10, -0.06} * Load;
			P.ArmBack = P.ArmBack + Vec{-0.03, -0.10, 0.06} * Load;
		}
	}
	if (S.bRail && !S.bAir)
	{
		// In a press the body moves over one foot, the other leg gets long, and the far arm goes up.
		const double Press = std::clamp(S.PressPitch / 16, -1.0, 1.0), Size = std::abs(Press);
		P.Hips = P.Hips + Vec{0.25 * Press, 0.02 * Size, 0.05 * Size};
		P.ChestSide += 16 * Press;
		P.BoardPitch -= S.PressPitch;
		P.BoardAt.Z += 0.30 * std::sin(std::abs(S.PressPitch) * Rad); // It stays on the rail under one foot.
		(Press > 0 ? P.ArmBack : P.ArmFront).Z += 0.24 * Size;
	}
	// Small motion, so that the rider is never frozen.
	const double Calm = 1 - std::clamp(S.Fast * 2.2, 0.0, 1.0);
	const double Sway = std::sin(S.Time * 2.9) + 0.6 * std::sin(S.Time * 4.7 + 1);
	const double Bump = (std::sin(S.Time * 21.0) + 0.7 * std::sin(S.Time * 34.0 + 2) + 0.8 * std::sin(S.Time * 13.0 + 4)) * S.Fast;
	P.ArmFront.Z += 0.018 * Sway;
	P.ArmBack.Z -= 0.020 * std::sin(S.Time * 2.5 + 0.8) + 0.012 * Sway;
	P.ArmBack.X += 0.014 * std::sin(S.Time * 1.9);
	// Breathing, and small moves to keep the balance.
	P.ChestBend += (0.6 + 1.2 * Calm) * std::sin(S.Time * 1.75);
	P.Hips.X += 0.012 * Calm * std::sin(S.Time * 1.3);
	P.ChestSide += 1.5 * Calm * std::sin(S.Time * 1.3 + 2.4);
	P.LookDown += 1.5 * std::sin(S.Time * 0.9);
	if (!S.bAir)
	{
		P.Hips.Z += 0.005 * Bump;
		P.ArmFront.Z += 0.004 * Bump;
		P.LookDown -= 0.4 * Bump;
		// Slow: one foot pushes, as on a skateboard. The foot goes back on the snow, then up and forward.
		const double Push = S.bRail || S.bCrouch || S.bTuck || S.bRest || S.Impact > 0.1 ? 0 : std::clamp((6 - S.Speed) / 1.5, 0.0, 1.0);
		if (Push > 0)
		{
			const double Turn = std::fmod(S.Time, 1.15) / 1.15;
			const double Down = std::clamp(Turn / 0.55, 0.0, 1.0), Up = std::clamp((Turn - 0.55) / 0.45, 0.0, 1.0);
			const double Smooth = Up * Up * (3 - 2 * Up);
			P.StepBack = Push;
			P.StepAt = {Turn < 0.55 ? 0.14 - 0.62 * Down : -0.48 + 0.62 * Smooth, 0.25, 0.17 + 0.13 * std::sin(3.14159265 * Up)};
			const double Drive = std::sin(3.14159265 * Down) * Push;
			P.Hips = P.Hips + Vec{0.10, 0.05, 0.02 - 0.05 * Drive} * Push;
			P.HipOpen += 40 * Push; P.ChestOpen += 28 * Push; P.ChestBend += 10 * Drive;
			P.ArmFront = P.ArmFront + Vec{-0.12 * Drive, 0.02, -0.04} * Push;
			P.ArmBack = P.ArmBack + Vec{0.20 * Drive, 0.06, 0.0} * Push;
		}
	}

	if (S.bSwitch)
	{
		// The same pose toward the tail.
		std::swap(P.ArmFront, P.ArmBack);
		std::swap(P.HoldFront, P.HoldBack);
		std::swap(P.HoldFrontAt, P.HoldBackAt);
		std::swap(P.FootFrontAt, P.FootBackAt);
		std::swap(P.PointFront, P.PointBack);
		std::swap(P.StepFront, P.StepBack);
		for (Vec* V : {&P.Hips, &P.ArmFront, &P.ArmBack, &P.HoldFrontAt, &P.HoldBackAt, &P.FootFrontAt, &P.FootBackAt, &P.BoardAt, &P.StepAt}) V->X = -V->X;
		for (double* V : {&P.HipOpen, &P.ChestOpen, &P.ChestSide, &P.LookOpen, &P.BoardPitch}) *V = -*V;
	}
	if (S.bAir)
	{
		const double Spin = std::clamp(S.YawRate, -1.0, 1.0);
		P.Twist = Spin * (bGrab ? 6 : 26); // The shoulders lead the spin, and the head looks into it.
		P.HipTwist = 0.2 * P.Twist;
		P.LookOpen -= Spin * 24;
	}
	else
	{
		// The upper body turns away from the spin while the trick charges, and leans away from the flip.
		P.Twist = -50 * S.WindYaw;
		P.HipTwist = 0.35 * P.Twist;
		P.Hips.X -= Side * 0.09 * S.WindFlip;
		P.ArmFront.X -= Side * 0.12 * S.WindFlip;
		P.ArmBack.X -= Side * 0.12 * S.WindFlip;
		P.ChestSide -= Side * 20 * S.WindFlip;
		P.Hips.Z -= 0.05 * std::max(std::abs(S.WindYaw), std::abs(S.WindFlip));
		if (S.bRail)
		{
			// The shoulders and the eyes turn toward the travel direction.
			const auto Near180 = [](double Angle) { return std::remainder(Angle, 360.0); };
			const double Travel = (S.bSwitch ? 180 : 0) - S.SlideYaw, Across = std::min(1.0, std::abs(S.SlideYaw) / 90);
			P.Twist += Across * std::clamp(Near180(Travel - (90 - P.ChestOpen)), -58.0, 58.0);
			P.LookOpen -= Across * Near180(Travel - (90 - P.LookOpen));
			P.HipTwist = 0.35 * P.Twist;
		}
		if (!S.bRail)
		{
			// Toe side: the knees and hips go over the toes and the chest stays up. Heel side: the rider sits, with the arms in front.
			const double Turn = Side * S.Steer, Toe = std::max(0.0, Turn), Heel = std::max(0.0, -Turn), Low = S.bTuck ? 0.4 : 1;
			P.Carve = Turn * (S.bTuck ? 13 : 24);
			P.Hips = P.Hips + Vec{0.02 * Toe, 0.05 * Toe - 0.07 * Heel, -0.05 * Toe - 0.08 * Heel} * Low;
			P.ChestBend += (-14 * Toe + 9 * Heel) * Low;
			P.ChestOpen += Side * (8 * Heel - 10 * Toe) * Low;
			P.ArmFront = P.ArmFront + Vec{0, -0.04 * Toe + 0.12 * Heel, 0.10 * Toe + 0.09 * Heel} * Low;
			P.ArmBack = P.ArmBack + Vec{0, -0.10 * Toe + 0.20 * Heel, 0.16 * Toe + 0.10 * Heel} * Low;
			P.LookDown -= 3 * std::abs(Turn);
		}
	}
	return P;
}

/**
 * Moves the pose with one spring for each number. Each body part has its own speed: the eyes and hips are first, the chest
 * follows, and the arms are last and swing a little too far. So no two parts start or stop together.
 */
struct Mover
{
	Pose Now;        // With the bumps. Use this for Solve.
	double Spin = 0; // The board turns on the palm, degrees.

	void Snap(const State& S)
	{
		Base = Now = Target(S);
		Speed = Pose();
		EachNumber(Speed, Speed, [](double& V, double) { V = 0; });
		Spin = Knee = KneeSpeed = 0;
		Rise = S.Rise;
		bAir = S.bAir;
	}

	void Step(const State& S, double Seconds)
	{
		const double Frame = std::clamp(Seconds, 0.0, 0.1);
		if (Frame <= 0) return;
		const Pose Wanted = Target(S);
		if (bAir && !S.bAir)
		{
			// The feet stop first. Hips, chest and arms still go down.
			const double Hit = std::clamp(S.Impact, 0.0, 1.0);
			Speed.Hips.Z -= 2.6 * Hit;
			Speed.ChestBend += 190 * Hit;
			Speed.ArmFront.Z -= 2.4 * Hit;
			Speed.ArmBack.Z -= 2.8 * Hit;
			Speed.LookDown += 60 * Hit;
		}
		else if (!S.bAir)
		{
			KneeSpeed -= std::clamp(0.5 * (S.Rise - Rise), -0.9, 0.9); // The snow goes up and the hips stay.
		}
		bAir = S.bAir;
		Rise = S.Rise;

		static const Pose Fast = Rates(), Damp = Damps();
		const double Hurry = S.bCrash ? 1.6 : S.Impact > 0.2 ? 1.25 : 1.0;
		const int Steps = std::max(1, static_cast<int>(std::ceil(Frame * 240)));
		const double Dt = Frame / Steps;
		for (int I = 0; I < Steps; ++I)
		{
			// Four poses side by side: speed, distance, rate and damping of each number.
			Pose Pull = Wanted;
			EachNumber(Pull, Base, [](double& P, double B) { P -= B; });
			Pose Rate = Fast;
			EachNumber(Rate, Pull, [Hurry](double& R, double D) { R = R * R * Hurry * Hurry * D; });
			Pose Brake = Fast;
			EachNumber(Brake, Damp, [Hurry](double& R, double Z) { R = 2 * R * Hurry * Z; });
			EachNumber(Speed, Rate, [Dt](double& V, double A) { V += A * Dt; });
			EachNumber(Speed, Brake, [Dt](double& V, double K) { V /= 1 + K * Dt; });
			EachNumber(Base, Speed, [Dt](double& P, double V) { P += V * Dt; });
			KneeSpeed += (-190 * Knee - 15 * KneeSpeed) * Dt;
			Knee = std::clamp(Knee + KneeSpeed * Dt, -0.13, 0.09);
		}
		for (double* V : {&Base.HoldFront, &Base.HoldBack, &Base.Loose, &Base.StepFront, &Base.StepBack}) *V = std::clamp(*V, 0.0, 1.0);
		for (double* V : {&Base.HoldFront, &Base.HoldBack}) if (*V > 0.985) *V = 1; // The hand is on the board.
		if (Base.Loose < 0.004 && !(Wanted.Loose > 0)) Base.Loose = 0;

		Now = Base;
		Now.Hips.Z += Knee;
		Now.ChestBend -= 70 * Knee;
		Now.ArmFront.Z -= 0.5 * Knee;
		Now.ArmBack.Z -= 0.7 * Knee;

		// The board spins while the trick is held, and then goes on to the next full turn.
		if (S.bAir && S.Style == Grab::PolarTwist) Spin += 900 * Frame * Now.Loose;
		else Spin += (360 * std::ceil(Spin / 360 - 0.02) - Spin) * (1 - std::exp(-14 * Frame));
		if (Spin >= 360) Spin -= 360;
	}

private:
	Pose Base, Speed;
	double Knee = 0, KneeSpeed = 0, Rise = 0;
	bool bAir = false;

	/** How fast each number goes to its target, 1/s. After about 3 divided by this time, most of the way is done. */
	static Pose Rates()
	{
		Pose P;
		const auto All = [](double V) { return Vec{V, V, V}; };
		P.Hips = All(14);
		P.HipOpen = P.HipBend = 13;
		P.ChestOpen = P.ChestBend = P.ChestSide = 11;
		P.LookOpen = 16; P.LookDown = 13;
		P.ArmFront = All(10); P.ArmBack = All(9);
		P.HoldFrontAt = P.HoldBackAt = All(30);
		P.HoldFront = P.HoldBack = 17;
		P.BoardAt = All(16); P.BoardPitch = P.BoardRoll = 14;
		P.Loose = 13;
		P.FootFrontAt = P.FootBackAt = All(14); P.PointFront = P.PointBack = 14;
		P.Twist = 14; P.HipTwist = 8;
		P.Carve = 8.5;
		P.StepFront = P.StepBack = 13; P.StepAt = All(26);
		return P;
	}

	/** 1 = no swing past the target, less = more swing. */
	static Pose Damps()
	{
		Pose P;
		const auto All = [](double V) { return Vec{V, V, V}; };
		P.Hips = {0.75, 0.75, 0.42};
		P.HipOpen = P.HipBend = 0.75;
		P.ChestOpen = P.ChestBend = P.ChestSide = 0.62;
		P.LookOpen = 0.9; P.LookDown = 0.8;
		P.ArmFront = All(0.52); P.ArmBack = All(0.48);
		P.HoldFrontAt = P.HoldBackAt = All(1);
		P.HoldFront = P.HoldBack = 1;
		P.BoardAt = All(0.85); P.BoardPitch = P.BoardRoll = 0.72;
		P.Loose = 1;
		P.FootFrontAt = P.FootBackAt = All(0.9); P.PointFront = P.PointBack = 0.9;
		P.Twist = 0.6; P.HipTwist = 0.65;
		P.Carve = 0.72;
		P.StepFront = P.StepBack = 1; P.StepAt = All(0.95);
		return P;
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

/** Middle between two rotations. */
inline Quat Between(const Quat& A, const Quat& B, double Part01)
{
	const double Same = A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W < 0 ? -Part01 : Part01, Old = 1 - Part01;
	const Quat Q{A.X * Old + B.X * Same, A.Y * Old + B.Y * Same, A.Z * Old + B.Z * Same, A.W * Old + B.W * Same};
	const double Size = std::max(1e-9, std::sqrt(Q.X * Q.X + Q.Y * Q.Y + Q.Z * Q.Z + Q.W * Q.W));
	return {Q.X / Size, Q.Y / Size, Q.Z / Size, Q.W / Size};
}

/** Spin: extra turn of the board around its long axis, degrees. */
inline Body Solve(const Pose& Wanted, double Spin = 0)
{
	Body Out;
	Pose P = Wanted;
	// A loose board goes around the front of the body, not through it.
	P.BoardAt.Y += 2.2 * P.Loose * (1 - P.Loose);
	const Quat All = Lean(-P.Carve);
	const Quat BoardRot = Bend(-P.BoardPitch) * Lean(P.BoardRoll);
	const Quat HipRot = Turn(90 - P.HipOpen + P.HipTwist) * Bend(P.HipBend);
	const Quat ChestRot = Turn(90 - P.ChestOpen + P.Twist) * Bend(P.ChestBend) * Lean(P.ChestSide);
	const double Hold[2] = {P.HoldFront, P.HoldBack};

	// The boots stay in the bindings.
	Vec Ankle[2], Foot[2], Hip[2], Shoulder[2];
	for (int I = 0; I < 2; ++I)
	{
		const double Side = I == 0 ? 1 : -1; // Left foot = nose side.
		const Vec Bound = P.BoardAt + BoardRot * Vec{Side * Stance, AnkleY, AnkleZ};
		Ankle[I] = Bound + ((I == 0 ? P.FootFrontAt : P.FootBackAt) - Bound) * P.Loose;
		Quat FootRot = Between(BoardRot * Turn(90 - Side * Duck),
			Turn(90 - P.HipOpen - Side * 8) * Bend(I == 0 ? P.PointFront : P.PointBack), P.Loose);
		const double Out01 = std::clamp(I == 0 ? P.StepFront : P.StepBack, 0.0, 1.0);
		if (Out01 > 0)
		{
			// The free boot goes up out of the binding first, and points more to the travel direction.
			Ankle[I] = Ankle[I] + (P.StepAt - Ankle[I]) * Out01 + Vec{0, 0, 0.45 * Out01 * (1 - Out01)};
			FootRot = Between(FootRot, Turn(I == 0 ? 150 : 30) * Bend(std::clamp((0.05 - Side * -P.StepAt.X) * 40, 0.0, 26.0)), Out01);
		}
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
			// A hand that only starts to reach does not pull the body yet.
			const double Short = Arm.Size() - (UpperArm + LowerArm + Grip) * 0.995 - 0.7 * (1 - Hold[I]);
			if (Hold[I] <= 0 || Short <= 0) continue;
			Hips = Hips + Arm.Unit() * (Short * (1 - P.Loose));
			P.BoardAt = P.BoardAt - Arm.Unit() * (Short * P.Loose); // A loose board comes to the hand.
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
	const Vec Axis{0, 0, SpinAxis};
	Out[Board] = {P.BoardAt + BoardRot * (Axis - Lean(Spin) * Axis), BoardRot * Lean(Spin)};
	Out[Pelvis] = {Hips, HipRot};

	for (int I = 0; I < 2; ++I)
	{
		const Vec Start = Hips + Hip[I];
		const Vec Tied = Foot[I] + BoardRot * Vec{I == 0 ? 0.35 : -0.35, 0, 0.35};
		const Vec Toward = Tied + (HipRot * Vec{1, 0, 0.1} - Tied) * P.Loose;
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
		// On the way to the board the hand goes around the shoulder, not through it.
		Vec End = Free + (HoldPoint(P, I) - Free) * Hold[I] + ChestRot * Vec{0.10, Side * 0.22, 0} * (4 * Hold[I] * (1 - Hold[I]));
		// The elbow points back, out and down. When the arm itself points that way, a direction that turns with the arm
		// takes over, so that the elbow does not jump to the other side.
		const Vec Behind = (ChestRot * Vec{-0.55, Side * 0.55, -0.65}).Unit(), Reach01 = (End - Start).Unit();
		const Vec Across = Behind - Reach01 * Behind.Dot(Reach01);
		const Vec Hang = (ChestRot * Vec{0.25, Side * 0.55, -0.80}).Unit(), Pole = ChestRot * Vec{-1, 0, 0};
		const double Same = Hang.Dot(Reach01);
		const Vec Swing = Pole - (Hang + Reach01) * (Pole.Dot(Reach01) / std::max(0.15, 1 + Same)); // Pole, turned from Hang to the arm.
		const Vec Toward = Across + (Swing - Reach01 * Swing.Dot(Reach01)) * (1.1 * (1 - std::min(1.0, Across.Size() * 1.1)));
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
