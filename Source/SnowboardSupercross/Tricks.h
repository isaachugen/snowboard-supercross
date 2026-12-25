#pragma once

// Names and values of tricks. Plain C++ with no Unreal types.
// The rider is regular: the left foot is in front.

#include <cmath>
#include <cstdlib>
#include <string>

namespace RiderSim
{
enum class Grab { None, Indy, Mute, Melon, Stalefish, Nose, Tail, Method, CorniceBreaker, Whiteout, PolarTwist, Count };
constexpr int GrabCount = static_cast<int>(Grab::Count);

struct GrabInfo
{
	const char* Name;
	double Value;     // Multiplies the points for grab time.
	bool bSignature;  // Only in a rush. The rider must hold it for some time and let go before the landing.
};

inline const GrabInfo& Info(Grab G)
{
	static const GrabInfo List[GrabCount] = {
		{"", 0, false},
		{"Indy", 1.0, false},        // Rear hand, toe edge.
		{"Mute", 1.0, false},        // Front hand, toe edge.
		{"Melon", 1.1, false},       // Front hand, heel edge.
		{"Stalefish", 1.3, false},   // Rear hand, heel edge.
		{"Nose Grab", 1.2, false},
		{"Tail Grab", 1.2, false},
		{"Method", 1.4, false},
		{"CORNICE BREAKER", 4.0, true},
		{"WHITEOUT", 4.0, true},
		{"POLAR TWIST", 4.0, true},
	};
	return List[static_cast<int>(G)];
}

/** Lean: 1 = stick forward, -1 = back. Signature tricks need a rush. */
inline Grab PickGrab(bool bFront, bool bRear, bool bBoth, double Lean, double Steer, bool bRush)
{
	if (bBoth || (bFront && bRear))
	{
		if (bRush && Lean > 0.5) return Grab::CorniceBreaker;
		if (bRush && Lean < -0.5) return Grab::Whiteout;
		if (bRush && std::abs(Steer) > 0.5) return Grab::PolarTwist;
		return Grab::Method;
	}
	if (bFront) return Lean > 0.5 ? Grab::Nose : Lean < -0.5 ? Grab::Melon : Grab::Mute;
	if (bRear) return Lean > 0.5 ? Grab::Stalefish : Lean < -0.5 ? Grab::Tail : Grab::Indy;
	return Grab::None;
}

enum class RailMove { FiftyFifty, Boardslide, NosePress, TailPress, Count };
constexpr int RailMoveCount = static_cast<int>(RailMove::Count);

struct RailInfo { const char* Name; double Value; };
inline const RailInfo& Info(RailMove M)
{
	static const RailInfo List[RailMoveCount] = {{"50-50", 1.0}, {"Boardslide", 1.5}, {"Nose Press", 1.75}, {"Tail Press", 1.75}};
	return List[static_cast<int>(M)];
}

inline RailMove PickRailMove(double Lean, double Steer)
{
	if (std::abs(Lean) > 0.5 && std::abs(Lean) >= std::abs(Steer)) return Lean > 0 ? RailMove::NosePress : RailMove::TailPress;
	return std::abs(Steer) > 0.5 ? RailMove::Boardslide : RailMove::FiftyFifty;
}

/** Example: "Switch Backside 720 Double Backflip Indy". Spin is positive to the right, Flips positive to the front. */
inline std::string RotationName(int Spin, int Flips, bool bSwitch)
{
	std::string Name;
	if (Spin != 0)
	{
		// A regular rider opens the chest downhill first in a left spin: frontside. Switch is the opposite.
		const bool bFrontside = (Spin < 0) != bSwitch;
		Name = std::string(bSwitch ? "Switch " : "") + (bFrontside ? "Frontside " : "Backside ") + std::to_string(std::abs(Spin));
	}
	if (Flips != 0)
	{
		static const char* const Times[] = {"", "", "Double ", "Triple "};
		const int N = std::abs(Flips);
		if (!Name.empty()) Name += " ";
		Name += (N < 4 ? std::string(Times[N]) : std::to_string(N) + "x ") + (Flips > 0 ? "Frontflip" : "Backflip");
	}
	return Name;
}
}
