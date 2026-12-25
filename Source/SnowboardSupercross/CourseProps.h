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
	/** An instanced set of one imported model, or null if the model is missing. Then the code uses engine shapes. */
	UInstancedStaticMeshComponent* NewModel(const TCHAR* Name, bool bMany = false);
	void BuildPoles();
	void BuildGates();
	void BuildRails();
	void BuildScenery();
	bool BuildSceneryModels();
	void BuildMountains();
};
