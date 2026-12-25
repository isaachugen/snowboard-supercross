#pragma once

#include "CoreMinimal.h"

class APlayerController;

/**
 * One frame of input for one rider.
 * All game code reads this struct. If Unreal cannot read a gamepad on macOS,
 * an SDL3 plugin can fill the same struct and game code does not change.
 */
struct FRiderInput
{
	FVector2D Steer = FVector2D::ZeroVector;      // Left stick or D-pad. X = right, Y = forward.
	FVector2D BoardPress = FVector2D::ZeroVector; // Right stick.
	bool bCrouch = false;                         // Cross. Release to jump.
	bool bBoost = false;                          // Square. In the air: tweak.
	bool bL1 = false;
	bool bR1 = false;
	bool bL2 = false;
	bool bR2 = false;
	bool bFromGamepad = false;

	static FRiderInput Read(const APlayerController& Controller);
};
