#include "TestHUD.h"

#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/PlatformMemory.h"
#include "Misc/App.h"
#include "TestRiderPawn.h"

void ATestHUD::DrawHUD()
{
	Super::DrawHUD();

	const APlayerController* PC = GetOwningPlayerController();
	const ATestRiderPawn* Rider = Cast<ATestRiderPawn>(GetOwningPawn());
	if (!PC || !Rider)
	{
		return;
	}

	float Y = 30.0f;
	const auto Line = [this, &Y](const FString& Text, const FLinearColor& Color)
	{
		DrawText(Text, Color, 30.0f, Y, GEngine->GetMediumFont(), 1.5f);
		Y += 26.0f;
	};
	const auto Mark = [](const TCHAR* Name, bool bOn)
	{
		return bOn ? FString::Printf(TEXT("[%s] "), Name) : FString::Printf(TEXT(" %s  "), Name);
	};

	const ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
	const int32 PlayerNumber = LocalPlayer ? LocalPlayer->GetLocalPlayerIndex() + 1 : 0;
	const bool bSeen = Rider->HasSeenGamepad();
	Line(FString::Printf(TEXT("PLAYER %d: %s"), PlayerNumber,
		bSeen ? TEXT("GAMEPAD OK") : TEXT("press a gamepad button")),
		bSeen ? FLinearColor::Green : FLinearColor::Yellow);

	Line(Rider->GetLayout() == ERiderLayout::Modern
		? TEXT("Modern: right stick spins, R2 boosts   (Options: change)")
		: TEXT("Classic: left stick spins, Square boosts   (Options: change)"), FLinearColor::White);

	const FRiderInput& In = Rider->GetRiderInput();
	Line(FString::Printf(TEXT("Steer %+.2f %+.2f   Right stick %+.2f %+.2f"),
		In.Steer.X, In.Steer.Y, In.RightStick.X, In.RightStick.Y), FLinearColor::White);
	Line(Mark(TEXT("CROSS"), In.bCrouch) + Mark(TEXT("BOOST"), In.bBoost) + Mark(TEXT("L1"), In.bL1)
		+ Mark(TEXT("L2"), In.bL2) + Mark(TEXT("R1"), In.bR1) + Mark(TEXT("R2"), In.bR2), FLinearColor::White);

	TArray<FInputDeviceId> Devices;
	IPlatformInputDeviceMapper::Get().GetAllConnectedInputDevices(Devices);
	SmoothedFrameTime = FMath::Lerp(SmoothedFrameTime, FApp::GetDeltaTime(), 0.05);
	const double MemoryGB = FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0 * 1024.0);
	// Unreal can count the keyboard as one device.
	Line(FString::Printf(TEXT("%.0f fps   %.1f GB used by game   %d input devices"),
		1.0 / FMath::Max(SmoothedFrameTime, 0.0001), MemoryGB, Devices.Num()), FLinearColor::White);
}
