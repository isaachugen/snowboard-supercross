#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseSky.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
class UProceduralMeshComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;

/** Sun, sky, light from the sky, thin clouds, fog and colour. Each course has its own time of day. */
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

	/** One flat sheet of thin clouds, high above the course. Hidden without its material. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Clouds;

	/** The top of the cloud in the valley, for a course with Slope::Course::CloudSea. Hidden without its material. */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> CloudSea;

	void BuildCloudSea(const FVector& ToSun);
};
