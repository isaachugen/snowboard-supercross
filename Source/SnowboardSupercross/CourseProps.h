#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseProps.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;

/** Everything on the course that is not snow: poles, rails, scenery and far mountains. */
UCLASS()
class ACourseProps : public AActor
{
	GENERATED_BODY()

public:
	ACourseProps();

	/** Builds the props of the active course. */
	void Build();

private:
	UInstancedStaticMeshComponent* NewSet(const TCHAR* Shape, const FLinearColor& Color, UMaterialInterface* Material = nullptr);
	void BuildPoles();
	void BuildRails();
	void BuildScenery();
	void BuildMountains();
};
