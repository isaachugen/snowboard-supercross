#pragma once

// A rider that does many tricks, for Tests/MusicTest.cpp and Tools/music_demo.cpp. No player is needed.

#include "../Source/SnowboardSupercross/RiderSim.h"

namespace MusicRide
{
using namespace RiderSim;

/** Follows a strand, jumps at the ramps, spins and grabs, and looks at the snow before a landing. Style changes how the rider
 *  does it: how far ahead they look, and how long they turn in the air. */
inline Controls Play(const Rider& R, int Strand, int Style = 0)
{
	const Slope::Course& C = Slope::Active();
	Controls X;
	const double Far = 45 + Style % 7 * 3 - (Style % 2) * 6, Low = 9 + Style / 7 % 5 * 2.5;
	const double Ahead = R.Pos.X + Far;
	double Side = C.Lanes ? Slope::StrandAt(*C.Lanes, Strand, Ahead).Off : 0.0;
	// A rail near the way is better than the snow.
	for (const Slope::Rail& Bar : C.Rails)
	{
		const Slope::RailLine L = Slope::GetRail(Bar);
		if (R.Pos.X > Bar.X0 - 90 && R.Pos.X < Bar.X1 - 5 && std::abs(L.A.Y - R.Pos.Y) < 14)
		{
			const double U = std::clamp((R.Pos.X + 12 - L.A.X) / (L.B.X - L.A.X), 0.0, 1.0);
			Side = L.A.Y + U * (L.B.Y - L.A.Y) - Slope::Center(Ahead);
			break;
		}
	}
	const double Want = std::atan2(Slope::Center(Ahead) + Side - R.Pos.Y, Far) / Rad;
	X.Steer = std::clamp((Want - R.Heading) / 12.0, -1.0, 1.0);
	for (const Slope::Ramp& Ramp : C.Ramps)
	{
		const double U = R.Pos.X - Ramp.X;
		if (!R.bAir && U > -30 && U < Ramp.Length - 1.5) X.bCrouch = true;
	}
	X.bTuck = !R.bAir && !X.bCrouch;
	X.bBoost = !R.bAir && (R.bRush || R.Boost > 0.75) && Style / 35 % 2 == 0;
	const double Up = R.Pos.Z - R.Ground(R.Pos.X, R.Pos.Y);
	const bool bTime = R.Vel.Z > 1 || Up > Low;
	if (X.bCrouch) { X.SpinYaw = R.TrickCount % 2 ? 1 : -1; X.bGrabFront = true; }
	if (R.bAir && bTime)
	{
		X.SpinYaw = R.TrickCount % 2 ? 1 : -1;
		if (R.TrickCount % 3 == 2) X.SpinFlip = R.AirTime < 0.7;
		X.bGrabFront = R.TrickCount % 2 == 0;
		X.bGrabRear = !X.bGrabFront;
	}
	if (R.Rail >= 0) X.Steer = R.RailTime > 0.6 ? 1 : 0;
	return X;
}
}
