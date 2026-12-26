#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SnowFx.h"
#include "SnowEffects.generated.h"

class ASnowRiderPawn;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;

/**
 * Snow spray, bursts, sparks, glow, falling snow and speed lines of one rider. SnowFx.h moves the particles.
 * This class only copies them to two meshes: one that all players see, and one for the player's own camera.
 * SlopeHUD makes one for its rider. Call For() to add effects to a rider without a HUD.
 */
UCLASS(NotPlaceable)
class ASnowEffects : public AActor
{
	GENERATED_BODY()

public:
	ASnowEffects();

	/** Makes the effects of a rider. */
	static ASnowEffects* For(ASnowRiderPawn* Pawn);

	virtual void Tick(float DeltaSeconds) override;

	const ASnowRiderPawn* GetRiderPawn() const { return RiderPawn.Get(); }

private:
	struct FLayer
	{
		TArray<FVector> Places;
		TArray<FLinearColor> Colors;
		int32 Shown = 0;
		bool bReady = false; // False when the material is missing.
	};

	void MakeLayers();
	void ShowLayer(int32 Index);
	UProceduralMeshComponent* MeshOf(int32 Index) const;
	static int32 SectionOf(int32 Index);

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> SharedMesh;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> OwnMesh;

	/** The snow layers, which get the light of the ground each frame. */
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> SnowLooks;

	TWeakObjectPtr<ASnowRiderPawn> RiderPawn;
	SnowFx::System Particles;
	FLayer Layers[SnowFx::LayerCount];
};
