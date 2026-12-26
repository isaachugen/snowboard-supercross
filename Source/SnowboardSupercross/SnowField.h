#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CourseMesh.h"
#include "SnowRibbon.h"
#include "SnowTrack.h"
#include "SnowField.generated.h"

class UMaterialInterface;
class UProceduralMeshComponent;

/**
 * The snow surface of a course. Bands of 1 m cells cover the rideable slope. Where a rider touches the
 * snow, a fine tile replaces that part of the band and is pressed down. A few meshes show the
 * mountains around the bands. CourseMesh.h makes all points.
 */
UCLASS()
class ASnowField : public AActor
{
	GENERATED_BODY()

public:
	ASnowField();
	void Build();

	/** Moves the board on the snow. bBegin starts a new groove. Units: metres. */
	void Ride(const FVector2D& To, const FVector2D& Direction, const SnowRibbon::Contact& Touch, bool bBegin);

private:
	struct FTile
	{
		SnowTrack::Tile Data;
		// The snow without tracks, for each point. A rider changes a tile in each frame, and this does not change.
		TArray<double> Heights;
		TArray<FVector> Normals;
		TArray<FLinearColor> Tints;
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
	};

	UProceduralMeshComponent* NewMesh();
	void BuildBand(int32 Band);
	void UpdateHoles(int32 Band);
	void BuildFar();
	UMaterialInterface* MakeMountainMaterial();
	bool IsOpen(int32 CellX, int32 CellY) const;
	void BuildIce();
	void UpdateTile(FTile& Tile, bool bCreate);
	void AddTile(int32 Key);
	void RemoveOldestTile();
	void BeginStrip(bool bInTunnel);
	void ShowStrip(int32 From);
	void SendStrip(int32 Index, bool bCreate);
	void LowerSnow(int32 From);

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Bands;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SnowMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> IceMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> MountainMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> CaveMaterial; // The floor of an ice tunnel shows its own light.

	TMap<int32, FTile> Tiles;
	TArray<int32> TileOrder; // Oldest first.

	// The groove. The last strip is the one below the board.
	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Strips;
	SnowRibbon::Path Path;
	SnowRibbon::Grooves Grooves; // The points of all strips, so that a new groove fits the older ones.
	bool bCaveStrip = false;
	int32 LastTunnel = -1;
	std::vector<SnowRibbon::Row> StripRows;
	TArray<FVector> StripVertices, StripNormals;
	TArray<FLinearColor> StripColors;
};
