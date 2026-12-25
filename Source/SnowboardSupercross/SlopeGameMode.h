#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SlopeGameMode.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** Milestone 1: builds the grey test course in code and starts the riders. */
UCLASS(Config = Game)
class ASlopeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASlopeGameMode();
	virtual void BeginPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;

private:
	void BuildSnow();
	void SpawnPole(double X, double Y, const FLinearColor& Color);

	UPROPERTY(Config)
	int32 LocalPlayers = 1;

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BlockMaterial;

	int32 RidersSpawned = 0;
};
