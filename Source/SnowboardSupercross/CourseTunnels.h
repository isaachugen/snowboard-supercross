#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseTunnels.generated.h"

class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;

/**
 * The ice tunnels of a course: the caves below the snow, their mouths and exits, and the walls of ice towers in front of
 * the tunnels of the main line. TunnelMesh.h makes all points and the light of the caves. Tunnels.h has the movement.
 */
UCLASS()
class ACourseTunnels : public AActor
{
	GENERATED_BODY()

public:
	ACourseTunnels();
	virtual void Tick(float DeltaSeconds) override;

	/** Builds all tunnels of the active course. A missing material gets a simple one. */
	void Build();

private:
	/** One small light for each rider. It is only on in a cave, where the sun does not reach the rider. */
	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> RiderLights;
};
