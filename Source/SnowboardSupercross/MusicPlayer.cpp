#include "MusicPlayer.h"

#include "Async/Async.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/CriticalSection.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "MusicMixer.h"
#include "SnowRiderPawn.h"
#include "Sound/SoundWaveProcedural.h"

#include <atomic>

/** The files of one track, while a different thread reads them. */
struct AMusicPlayer::FLoad
{
	TUniquePtr<MusicMix::Bank> Sounds = MakeUnique<MusicMix::Bank>();
	FString Problem;              // Empty if all files are good.
	std::atomic<bool> bDone{false};
};

/** The game thread gives orders and the audio thread takes sound. The delegate also owns it, so it lives long enough. */
struct AMusicPlayer::FOutput
{
	FCriticalSection Lock;
	TUniquePtr<MusicMix::Bank> Sounds;
	TUniquePtr<MusicMix::Mixer> Maker;
	std::vector<std::int16_t> Buffer; // Only for the audio thread.
};

namespace MusicPlayerData
{
	bool LoadClip(const FString& Folder, const char* Name, MusicMix::Clip& Out, FString& Problem)
	{
		const FString Path = Folder / (FString(ANSI_TO_TCHAR(Name)) + TEXT(".wav"));
		TArray<uint8> Bytes;
		if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			Problem = Path + TEXT(" is missing");
			return false;
		}
		if (!MusicMix::ReadWav(Bytes.GetData(), static_cast<size_t>(Bytes.Num()), Out))
		{
			Problem = Path + TEXT(" is not a 16 bit WAV file at 48 kHz");
			return false;
		}
		return true;
	}

	void LoadBank(const FString& Folder, MusicMix::Bank& Out, FString& Problem)
	{
		for (int32 Index = 0; Index < MusicMix::StemCount; ++Index)
		{
			if (!LoadClip(Folder, MusicMix::StemName(Index), Out.Stems[static_cast<size_t>(Index)], Problem))
			{
				return;
			}
		}
		for (int32 Index = 0; Index < MusicMix::ShotCount; ++Index)
		{
			const MusicMix::Shot What = static_cast<MusicMix::Shot>(Index);
			if (!LoadClip(Folder, MusicMix::Info(What).Name, Out.Shots[static_cast<size_t>(Index)], Problem))
			{
				return;
			}
		}
		if (!Out.IsGood())
		{
			Problem = Folder + TEXT(": the stems do not have the same length");
		}
	}
}

AMusicPlayer::AMusicPlayer()
{
	PrimaryActorTick.bCanEverTick = true;
	Speaker = CreateDefaultSubobject<UAudioComponent>(TEXT("Speaker"));
	SetRootComponent(Speaker);
	Speaker->bAutoActivate = false;
	Speaker->bAllowSpatialization = false;
	Speaker->bIsUISound = true; // It also plays while the game waits.
}

void AMusicPlayer::SetCourse(int32 Index)
{
	const int32 Wanted = MusicMix::TrackOfCourse(Index);
	if (Wanted == TrackIndex)
	{
		return; // The music goes on.
	}
	TrackIndex = Wanted;
	const MusicMix::Track& Song = MusicMix::Tracks[static_cast<size_t>(Wanted)];
	TSharedPtr<FLoad, ESPMode::ThreadSafe> Job = MakeShared<FLoad, ESPMode::ThreadSafe>();
	Job->Sounds->Bpm = Song.Bpm;
	Loading = Job;
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Music") / ANSI_TO_TCHAR(Song.Name));
	Async(EAsyncExecution::ThreadPool, [Job, Folder]
	{
		MusicPlayerData::LoadBank(Folder, *Job->Sounds, Job->Problem);
		Job->bDone = true;
	});
	if (Output)
	{
		FScopeLock Guard(&Output->Lock);
		if (Output->Maker)
		{
			Output->Maker->SetLevels({0.0, 0.0, 0.0, 0.0}, 20000.0); // The old track goes out while the new one loads.
		}
	}
}

void AMusicPlayer::StartTrack()
{
	const TSharedPtr<FLoad, ESPMode::ThreadSafe> Job = MoveTemp(Loading);
	Loading.Reset();
	if (!Job->Problem.IsEmpty())
	{
		if (!bWarned)
		{
			UE_LOG(LogTemp, Warning, TEXT("MUSIC: %s. The game has no music for this course. Run Scripts/mac.sh materials."), *Job->Problem);
			bWarned = true;
		}
		if (Output)
		{
			FScopeLock Guard(&Output->Lock);
			Output->Maker.Reset();
			Output->Sounds.Reset();
		}
		return;
	}
	if (!Output)
	{
		Output = MakeShared<FOutput, ESPMode::ThreadSafe>();
	}
	{
		FScopeLock Guard(&Output->Lock);
		Output->Maker = MakeUnique<MusicMix::Mixer>(*Job->Sounds);
		Output->Sounds = MoveTemp(Job->Sounds);
	}
	Director = MusicMix::Director(static_cast<std::uint32_t>(FPlatformTime::Cycles()) | 1u); // Each session is different.
	if (Stream)
	{
		return;
	}
	Stream = NewObject<USoundWaveProcedural>(this);
	Stream->SetSampleRate(MusicMix::Rate);
	Stream->NumChannels = 2;
	Stream->Duration = INDEFINITELY_LOOPING_DURATION;
	Stream->SoundGroup = SOUNDGROUP_Music;
	Stream->bLooping = false;
	Stream->VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
	const TSharedPtr<FOutput, ESPMode::ThreadSafe> Shared = Output;
	Stream->OnSoundWaveProceduralUnderflow = FOnSoundWaveProceduralUnderflow::CreateLambda([Shared](USoundWaveProcedural* Target, int32 Samples)
	{
		// The audio thread needs more sound.
		const int32 Frames = (FMath::Max(Samples, 2) + 1) / 2;
		Shared->Buffer.assign(static_cast<size_t>(Frames) * 2, 0);
		{
			FScopeLock Guard(&Shared->Lock);
			if (Shared->Maker)
			{
				Shared->Maker->Render(Shared->Buffer.data(), Frames);
			}
		}
		Target->QueueAudio(reinterpret_cast<const uint8*>(Shared->Buffer.data()), Frames * 2 * static_cast<int32>(sizeof(std::int16_t)));
	});
	Speaker->SetSound(Stream);
	Speaker->Play();
}

void AMusicPlayer::ReadRiders()
{
	Riders.clear();
	for (TActorIterator<ASnowRiderPawn> It(GetWorld()); It; ++It)
	{
		if (It->IsLocallyControlled())
		{
			Riders.push_back(MusicMix::Read(It->GetRider()));
		}
	}
}

void AMusicPlayer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Loading)
	{
		if (!Loading->bDone)
		{
			return;
		}
		StartTrack();
	}
	if (!Output || !Speaker || !Stream)
	{
		return;
	}
	if (!Speaker->IsPlaying())
	{
		Speaker->Play(); // For example after a change of the audio device.
	}
	ReadRiders();
	Orders.clear();
	FScopeLock Guard(&Output->Lock);
	MusicMix::Mixer* Maker = Output->Maker.Get();
	if (!Maker)
	{
		return;
	}
	Director.Update(Maker->Beat(), Output->Sounds->Bpm, Riders, Orders);
	for (const MusicMix::Command& Order : Orders)
	{
		Maker->Do(Order);
	}
	Maker->SetLevels(Director.Now(), Director.Cutoff());
	Maker->Volume = bMusicOn ? FMath::Square(static_cast<double>(MusicVolume)) : 0.0; // The ear hears the square as even steps.
}

void AMusicPlayer::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Speaker)
	{
		Speaker->Stop();
	}
	Super::EndPlay(Reason);
}

void AMusicPlayer::Toggle()
{
	bMusicOn = !bMusicOn;
	SaveConfig();
}

void AMusicPlayer::ChangeVolume(int32 Direction)
{
	MusicVolume = FMath::Clamp(MusicVolume + 0.1f * static_cast<float>(Direction), 0.0f, 1.0f);
	SaveConfig();
}
