#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseNature.generated.h"

/**
 * Scanned nature beside the course: cliffs, rocks, dead wood and young firs. NatureLayout.h chooses the places.
 * Scripts/import_scans.py imports the models. They have no collision, because they stand where no rider can go.
 */
UCLASS()
class ACourseNature : public AActor
{
	GENERATED_BODY()

public:
	ACourseNature();

	/**
	 * Builds the scenery of the active course. A model that is not in /Game/Scans is left out.
	 * bCourseRocks: also puts a scan in the place of each rock that a rider can hit. ACourseProps must then leave out its own rocks.
	 */
	void Build(bool bCourseRocks = false);

	/** True if all models for bCourseRocks exist. */
	static bool HasCourseRocks();

	/** True if the model exists, for example "rock_dome". */
	static bool HasModel(const TCHAR* Name);
};
