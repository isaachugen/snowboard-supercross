#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseVenue.generated.h"

/**
 * The man-made race venue: start house, finish area, nets, prints, lift, buildings and spectators.
 * VenueLayout.h chooses the places. Art/make_venue.py makes the models and Scripts/import_venue.py imports them.
 */
UCLASS()
class ACourseVenue : public AActor
{
	GENERATED_BODY()

public:
	ACourseVenue();

	/** Builds the venue of the active course. A model that is not in /Game/Venue is left out. */
	void Build();

	/** True if the model exists, for example "finish_arch". Other actors can then leave out their simple version. */
	static bool HasModel(const TCHAR* Name);
};
