#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SlopeHUD.generated.h"

/** Milestone 1: plain text for speed, time, score and boost. */
UCLASS()
class ASlopeHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
