#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseFeaturesActor.generated.h"

/**
 * Mine railways, giant trunks, wrecks and very old trees. FeatureLayout.h chooses the models and their places,
 * and CourseFeatures.h has the lines and the solid parts for the rider.
 * Art/make_features.py makes the models and Scripts/import_features.py imports them.
 */
UCLASS()
class ACourseFeatures : public AActor
{
	GENERATED_BODY()

public:
	ACourseFeatures();

	/** Builds the features of the active course. A model that is not in /Game/Features becomes a simple box, because riders can touch it. */
	void Build();
};
