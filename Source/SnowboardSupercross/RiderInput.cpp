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

FRiderInput FRiderInput::Read(const APlayerController& Controller, ERiderLayout Layout)
{
	const auto Down = [&Controller](const FKey& Key) { return Controller.IsInputKeyDown(Key); };
	const auto Axis = [&Down](const FKey& Positive, const FKey& Negative)
	{
		return (Down(Positive) ? 1.0 : 0.0) - (Down(Negative) ? 1.0 : 0.0);
	};

	FRiderInput In;
	In.Steer = ReadStick(Controller, EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY);
	In.RightStick = ReadStick(Controller, EKeys::Gamepad_RightX, EKeys::Gamepad_RightY);

	const FVector2D DPad(
		Axis(EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Left),
		Axis(EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down));
	if (!DPad.IsZero())
	{
		In.Steer = DPad;
	}

	In.bCrouch = Down(EKeys::Gamepad_FaceButton_Bottom);
	In.bL1 = Down(EKeys::Gamepad_LeftShoulder);
	In.bR1 = Down(EKeys::Gamepad_RightShoulder);
	In.bL2 = Down(EKeys::Gamepad_LeftTrigger);
	In.bR2 = Down(EKeys::Gamepad_RightTrigger);
	In.bBoost = Layout == ERiderLayout::Modern ? In.bR2 : Down(EKeys::Gamepad_FaceButton_Left);

	In.bRestart = Down(EKeys::Gamepad_FaceButton_Top);
	In.bFromGamepad = !In.Steer.IsZero() || !In.RightStick.IsZero() || In.bCrouch || In.bBoost
		|| In.bRestart || In.bL1 || In.bR1 || In.bL2 || In.bR2;

	// Keyboard fallback, so that player 1 can test without a gamepad.
	const FVector2D Keys(Axis(EKeys::D, EKeys::A), Axis(EKeys::W, EKeys::S));
	if (!Keys.IsZero())
	{
		In.Steer = Keys;
	}
	In.bCrouch |= Down(EKeys::SpaceBar);
	In.bBoost |= Down(EKeys::LeftShift);
	In.bL1 |= Down(EKeys::Q);
	In.bR1 |= Down(EKeys::E);
	In.bL2 |= Down(EKeys::F);
	In.bRestart |= Down(EKeys::R);

	In.Spin = Layout == ERiderLayout::Modern ? In.RightStick : In.Steer;
	const FVector2D SpinKeys(Axis(EKeys::Right, EKeys::Left), Axis(EKeys::Up, EKeys::Down));
	if (!SpinKeys.IsZero())
	{
		In.Spin = SpinKeys;
	}
	return In;
}
