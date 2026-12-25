#pragma once

#include "CoreMinimal.h"
#include "DebugMenu.h"
#include "GameFramework/HUD.h"
#include "SlopeHUD.generated.h"

/** Plain text for speed, time, score and boost, and the debug menu. */
UCLASS()
class ASlopeHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawMenu(const FDebugMenu& Menu);
};
