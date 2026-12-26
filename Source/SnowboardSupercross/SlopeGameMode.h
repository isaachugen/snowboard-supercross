#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SlopeGameMode.generated.h"

class ACourseProps;
class ACourseSky;
class ACourseVenue;
class ACourseNature;
class ACourseFeatures;
class ACourseTunnels;
class ASnowField;
class AMusicPlayer;

/** Builds a course from Course.h and starts the riders. */
UCLASS(Config = Game)
class ASlopeGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASlopeGameMode();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void RestartPlayer(AController* NewPlayer) override;

	/** Removes the old course, builds a new one and restarts all riders. */
	void SetCourse(int32 Index);

private:
	/** Writes the frame times of the active course to the log. */
	void LogFrames();

	UPROPERTY(Config)
	int32 LocalPlayers = 1;

	/** 0 = Test Slope, 1 = Larch Run, 2 = Blue Hollow, 3 = Hammer Ridge, 4 = Lantern Cirque. */
	UPROPERTY(Config)
	int32 StartCourse = 1;

	UPROPERTY()
	TObjectPtr<ASnowField> Snow;

	UPROPERTY()
	TObjectPtr<ACourseProps> Props;

	UPROPERTY()
	TObjectPtr<ACourseVenue> Venue;

	UPROPERTY()
	TObjectPtr<ACourseNature> Nature;

	UPROPERTY()
	TObjectPtr<ACourseFeatures> Features;

	UPROPERTY()
	TObjectPtr<ACourseTunnels> Tunnels;

	UPROPERTY()
	TObjectPtr<ACourseSky> Sky;

	UPROPERTY()
	TObjectPtr<AMusicPlayer> Music;

	int32 RidersSpawned = 0;
	int32 Frames = 0;
	int32 SlowFrames = 0;
	double FrameSeconds = 0.0;
	double WorstFrame = 0.0;
	double SettleLeft = 0.0;
};
