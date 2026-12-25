#pragma once

#include "CoreMinimal.h"

class APlayerController;

/** Each player selects a layout. */
enum class ERiderLayout : uint8
{
	Modern,  // Right stick spins and flips. R2 boosts.
	Classic, // Left stick or D-pad spins and flips in the air. Square boosts.
};

/**
 * One frame of input for one rider.
 * All game code reads this struct. If Unreal cannot read a gamepad on macOS,
 * an SDL3 plugin can fill the same struct and game code does not change.
 */
struct FRiderInput
{
	FVector2D Steer = FVector2D::ZeroVector;      // Left stick or D-pad. X = right, Y = forward.
	FVector2D RightStick = FVector2D::ZeroVector;
	FVector2D Spin = FVector2D::ZeroVector;       // Used in the air. X = spin right, Y = front flip.
	bool bCrouch = false;                         // Cross. Release to jump.
	bool bBoost = false;                          // Modern: R2. Classic: Square. In the air: tweak.
	bool bL1 = false;
	bool bR1 = false;
	bool bL2 = false;
	bool bR2 = false;
	bool bRestart = false;                        // Triangle.
	bool bFromGamepad = false;

	static FRiderInput Read(const APlayerController& Controller, ERiderLayout Layout);
};
