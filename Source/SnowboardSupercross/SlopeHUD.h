#pragma once

#include "CoreMinimal.h"
#include "DebugMenu.h"
#include "Fonts/CompositeFont.h"
#include "GameFramework/HUD.h"
#include "HudLayout.h"
#include "SlopeHUD.generated.h"

class ASnowEffects;
class ASnowRiderPawn;

/** Race display of one player, and the debug menu. HudLayout.h decides what to draw. This class draws it on the Canvas. */
UCLASS(Config = Game)
class ASlopeHUD : public AHUD
{
	GENERATED_BODY()

public:
	ASlopeHUD();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;

	/** True while the rider must wait for the start. */
	bool IsCountdown() const { return Race.Countdown > 0.0; }

private:
	void DrawRace(const ASnowRiderPawn& Pawn);
	void DrawWords(const HudLayout::Text& Text);
	void DrawStats(const ASnowRiderPawn& Pawn);
	void DrawMenu(const FDebugMenu& Menu);

	/** Seconds for 3, 2, 1 before each run. 0 = off. */
	UPROPERTY(Config)
	float CountdownSeconds = 1.8f;

	UPROPERTY()
	TObjectPtr<ASnowEffects> Effects;

	/** Graffiti letters from Content/Fonts. Empty when the file is missing: the engine font is used. */
	TSharedPtr<const FCompositeFont> MarkerFont;

	HudLayout::State Race;
	HudLayout::DrawList Shapes;
};
