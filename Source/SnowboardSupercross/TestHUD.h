#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "TestHUD.generated.h"

/** Milestone 0 only: shows gamepad state, frame rate and memory for each player. */
UCLASS()
class ATestHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	double SmoothedFrameTime = 1.0 / 60.0;
};
