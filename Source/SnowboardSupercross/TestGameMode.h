#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TestGameMode.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** Milestone 0 only: makes a flat test area in code and starts local split screen. */
UCLASS(Config = Game)
class ATestGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATestGameMode();
	virtual void BeginPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;

private:
	void SpawnBlock(const FVector& Location, const FVector& Scale, const FLinearColor& Color);

	/** Number of split screen players, 1 to 4. Set this in Config/DefaultGame.ini. */
	UPROPERTY(Config)
	int32 LocalPlayers = 2;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BlockMaterial;

	int32 RidersSpawned = 0;
};
