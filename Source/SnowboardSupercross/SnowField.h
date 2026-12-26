#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseMesh.h"
#include "SnowTrack.h"
#include "SnowField.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;

/**
 * The snow surface of a course. Bands of 1 m cells cover the rideable slope. Where a rider touches the
 * snow, a fine tile replaces that part of the band and is pressed down. One coarse mesh shows the
 * mountains around the bands. CourseMesh.h makes all points.
 */
UCLASS()
class ASnowField : public AActor
{
	GENERATED_BODY()

public:
	ASnowField();
	void Build();

	/** Presses a groove between two points. Units: metres. */
	void Press(const FVector2D& From, const FVector2D& To, double HalfWidth, double Depth);

private:
	struct FTile
	{
		SnowTrack::Tile Data;
		// The snow without tracks, for each point. A rider changes a tile in each frame, and this does not change.
		TArray<double> Heights;
		TArray<FVector2D> Slopes;
		TArray<FLinearColor> Tints;
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
	};

	UProceduralMeshComponent* NewMesh();
	void BuildBand(int32 Band);
	void UpdateHoles(int32 Band);
	void BuildFar();
	bool IsOpen(int32 CellX, int32 CellY) const;
	void BuildIce();
	void UpdateTile(FTile& Tile, bool bCreate);
	void AddTile(int32 Key);
	void RemoveOldestTile();

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Bands;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SnowMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> IceMaterial;

	TMap<int32, FTile> Tiles;
	TArray<int32> TileOrder; // Oldest first.
};
