#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MusicMix.h"

#include <vector>

#include "MusicPlayer.generated.h"

class UAudioComponent;
class USoundWaveProcedural;

/** Plays the music of the course: one music for all riders on this screen.
 *  MusicMix.h decides what happens, MusicMixer.h makes the sound in the audio thread, exact to one sample.
 *  Without the files of Scripts/import_music.py, there is no music and one warning in the log. */
UCLASS(Config = Game)
class AMusicPlayer : public AActor
{
	GENERATED_BODY()

public:
	AMusicPlayer();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** Loads the track of a course (index as in Course.h). The files load in a different thread. */
	void SetCourse(int32 Index);

	bool IsOn() const { return bMusicOn; }
	float GetVolume() const { return MusicVolume; }
	/** For the debug menu. The game remembers both values. */
	void Toggle();
	void ChangeVolume(int32 Direction);

private:
	struct FLoad;
	struct FOutput;

	void StartTrack();
	void ReadRiders();

	/** Music on or off. */
	UPROPERTY(Config)
	bool bMusicOn = true;

	/** 0 to 1. */
	UPROPERTY(Config)
	float MusicVolume = 0.8f;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UAudioComponent> Speaker;

	UPROPERTY(Transient)
	TObjectPtr<USoundWaveProcedural> Stream;

	TSharedPtr<FLoad, ESPMode::ThreadSafe> Loading;
	TSharedPtr<FOutput, ESPMode::ThreadSafe> Output;
	MusicMix::Director Director;
	std::vector<MusicMix::Input> Riders;
	std::vector<MusicMix::Command> Orders;
	int32 TrackIndex = INDEX_NONE;
	bool bWarned = false;
};
