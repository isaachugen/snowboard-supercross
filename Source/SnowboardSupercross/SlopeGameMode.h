#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SlopeGameMode.generated.h"

class ACourseProps;
class ASnowField;

/** Builds a course from Course.h and starts the riders. */
UCLASS(Config = Game)
class ASlopeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASlopeGameMode();
	virtual void BeginPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	/** Removes the old course, builds a new one and restarts all riders. */
	void SetCourse(int32 Index);

private:
	UPROPERTY(Config)
	int32 LocalPlayers = 1;

	/** 0 = Test Slope, 1 = Larch Run, 2 = Blue Hollow, 3 = Hammer Ridge. */
	UPROPERTY(Config)
	int32 StartCourse = 1;

	UPROPERTY()
	TObjectPtr<ASnowField> Snow;

	UPROPERTY()
	TObjectPtr<ACourseProps> Props;

	int32 RidersSpawned = 0;
};
