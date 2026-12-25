#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseSky.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;

/** Sun, sky, light from the sky, fog and colour. Each course has its own time of day. */
UCLASS()
class ACourseSky : public AActor
{
	GENERATED_BODY()

public:
	ACourseSky();

	/** Sets the light for the active course. */
	void Apply();

private:
	UPROPERTY()
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY()
	TObjectPtr<USkyAtmosphereComponent> Sky;

	UPROPERTY()
	TObjectPtr<USkyLightComponent> SkyGlow;

	UPROPERTY()
	TObjectPtr<UExponentialHeightFogComponent> Fog;

	UPROPERTY()
	TObjectPtr<UPostProcessComponent> Grade;
};
