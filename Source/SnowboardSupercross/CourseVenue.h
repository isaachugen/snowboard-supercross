#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VenueLayout.h"
#include "CourseVenue.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

/**
 * The man-made race venue: start house, finish area, nets, prints, lift, buildings and spectators.
 * VenueLayout.h chooses the places. The materials move flags, prints and people on the graphics processor.
 * Only the chairs of the lift and the rotors of the helicopter move here, with one Tick for all.
 * Art/make_venue.py makes the models and Scripts/import_venue.py imports them.
 */
UCLASS()
class ACourseVenue : public AActor
{
	GENERATED_BODY()

public:
	ACourseVenue();
	virtual void Tick(float DeltaSeconds) override;

	/** Builds the venue of the active course. A model that is not in /Game/Venue is left out. */
	void Build();

	/** True if the model exists, for example "finish_arch". Other actors can then leave out their simple version. */
	static bool HasModel(const TCHAR* Name);

private:
	void MoveChairs();

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> ChairSet;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Rotors;

	VenueLayout::ChairLoop Chairs;
	TArray<FTransform> ChairPlaces;
	TArray<FQuat> RotorRest;
	double LiftMetres = 0.0;
	double RotorTurn = 0.0;
};
