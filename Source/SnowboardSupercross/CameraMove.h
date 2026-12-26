#pragma once

// Soft camera movement, as if a person holds the camera. Plain C++ with no Unreal types.
// The player can turn it off. Metres and degrees.

#include <algorithm>
#include <cmath>

namespace RiderSim
{
struct CameraMove
{
	double Side = 0, Up = 0;             // Offset of the camera.
	double Pitch = 0, Yaw = 0, Roll = 0; // Added to the view.

	void Reset() { *this = CameraMove(); }

	/** SideForce: sideways acceleration, m/s2, positive to the right. Impact: landing strength, 0 to 1. */
	void Step(double Speed, double SideForce, double Impact, bool bAir, double Dt)
	{
		// Small steps keep the spring stable at a low frame rate.
		Dt = std::clamp(Dt, 0.0, 0.1);
		const int Steps = std::max(1, static_cast<int>(std::ceil(Dt / 0.01)));
		const double H = Dt / Steps;
		for (int I = 0; I < Steps; ++I)
		{
			Clock += H * (0.7 + 0.6 * std::min(1.0, Speed / 60.0));
			// The camera leans into a turn and moves to the outside a little.
			const double WantLean = std::clamp(SideForce / 25.0, -1.0, 1.0);
			Lean += (WantLean - Lean) * (1.0 - std::exp(-3.0 * H));
			// A landing pushes the camera down. It comes back with one soft overshoot.
			DipSpeed += (-60.0 * Dip - 9.0 * DipSpeed - 22.0 * std::clamp(Impact, 0.0, 1.0)) * H;
			Dip += DipSpeed * H;
			Float += ((bAir ? 1.0 : 0.0) - Float) * (1.0 - std::exp(-2.0 * H));
		}
		// Slow waves with no common period, so that the movement does not repeat visibly.
		const auto Wave = [this](double A, double B, double Start) { return 0.6 * std::sin(A * Clock + Start) + 0.4 * std::sin(B * Clock + 2.0 * Start); };
		const double Drift = 1.0 + 0.5 * Float;
		Side = 0.14 * Drift * Wave(0.9, 1.7, 0.4) - 0.35 * Lean;
		Up = 0.09 * Drift * Wave(1.1, 2.3, 1.9) + Dip + 0.25 * Float;
		Pitch = 0.45 * Drift * Wave(0.8, 1.9, 2.7);
		Yaw = 0.55 * Drift * Wave(0.7, 1.5, 4.1);
		Roll = 0.5 * Drift * Wave(0.6, 1.3, 5.3) + 3.0 * Lean;
	}

private:
	double Clock = 0, Lean = 0, Dip = 0, DipSpeed = 0, Float = 0;
};
}
