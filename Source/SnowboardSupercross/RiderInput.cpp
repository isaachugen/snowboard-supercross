#include "RiderInput.h"

#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
	constexpr float DeadZone = 0.2f;

	FVector2D ReadStick(const APlayerController& Controller, const FKey& X, const FKey& Y)
	{
		const FVector2D Raw(Controller.GetInputAnalogKeyState(X), Controller.GetInputAnalogKeyState(Y));
		const double Size = Raw.Size();
		if (Size <= DeadZone)
		{
			return FVector2D::ZeroVector;
		}
		// Rescale so that movement starts at zero at the edge of the dead zone.
		return Raw / Size * FMath::Min((Size - DeadZone) / (1.0 - DeadZone), 1.0);
	}
}

FRiderInput FRiderInput::Read(const APlayerController& Controller)
{
	const auto Down = [&Controller](const FKey& Key) { return Controller.IsInputKeyDown(Key); };
	const auto Axis = [&Down](const FKey& Positive, const FKey& Negative)
	{
		return (Down(Positive) ? 1.0 : 0.0) - (Down(Negative) ? 1.0 : 0.0);
	};

	FRiderInput In;
	In.Steer = ReadStick(Controller, EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY);
	In.BoardPress = ReadStick(Controller, EKeys::Gamepad_RightX, EKeys::Gamepad_RightY);

	const FVector2D DPad(
		Axis(EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Left),
		Axis(EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down));
	if (!DPad.IsZero())
	{
		In.Steer = DPad;
	}

	In.bCrouch = Down(EKeys::Gamepad_FaceButton_Bottom);
	In.bBoost = Down(EKeys::Gamepad_FaceButton_Left);
	In.bL1 = Down(EKeys::Gamepad_LeftShoulder);
	In.bR1 = Down(EKeys::Gamepad_RightShoulder);
	In.bL2 = Down(EKeys::Gamepad_LeftTrigger);
	In.bR2 = Down(EKeys::Gamepad_RightTrigger);

	In.bFromGamepad = !In.Steer.IsZero() || !In.BoardPress.IsZero() || In.bCrouch || In.bBoost
		|| In.bL1 || In.bR1 || In.bL2 || In.bR2;

	// Keyboard fallback, so that player 1 can test without a gamepad.
	const FVector2D Keys(Axis(EKeys::D, EKeys::A), Axis(EKeys::W, EKeys::S));
	if (!Keys.IsZero())
	{
		In.Steer = Keys;
	}
	In.bCrouch |= Down(EKeys::SpaceBar);
	In.bBoost |= Down(EKeys::LeftShift);
	return In;
}
