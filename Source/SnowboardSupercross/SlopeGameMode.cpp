#include "SlopeGameMode.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "CourseProps.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "RiderSim.h"
#include "SlopeHUD.h"
#include "SnowField.h"
#include "SnowRiderPawn.h"

namespace Slope = RiderSim::Slope;

ASlopeGameMode::ASlopeGameMode()
{
	DefaultPawnClass = ASnowRiderPawn::StaticClass();
	HUDClass = ASlopeHUD::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
}

void ASlopeGameMode::BeginPlay()
{
	Super::BeginPlay();
	SetCourse(StartCourse);

	// Light from one side makes the ramps easy to see.
	const FTransform SunTransform(FRotator(-40.0, 60.0, 0.0));
	ADirectionalLight* Sun = GetWorld()->SpawnActorDeferred<ADirectionalLight>(ADirectionalLight::StaticClass(), SunTransform);
	if (Sun)
	{
		Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		if (UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			Light->SetIntensity(4.0f);
			Light->SetAtmosphereSunLight(true);
		}
		Sun->FinishSpawning(SunTransform);
	}
	GetWorld()->SpawnActor<ASkyAtmosphere>();

	const int32 Wanted = FMath::Clamp(LocalPlayers, 1, 4);
	for (int32 Index = UGameplayStatics::GetNumLocalPlayerControllers(this); Index < Wanted; ++Index)
	{
		UGameplayStatics::CreatePlayer(this, -1, true);
	}
}

void ASlopeGameMode::RestartPlayer(AController* NewPlayer)
{
	RestartPlayerAtTransform(NewPlayer, FTransform::Identity);
	if (ASnowRiderPawn* Rider = NewPlayer ? Cast<ASnowRiderPawn>(NewPlayer->GetPawn()) : nullptr)
	{
		Rider->SetStartOffset(4.0 * RidersSpawned++);
	}
}

void ASlopeGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Real time, because Unreal limits DeltaSeconds after a long stop.
	const double Seconds = FApp::GetDeltaTime();
	if (SettleLeft > 0.0)
	{
		SettleLeft -= FMath::Min(Seconds, 0.1); // Do not count the course build.
		return;
	}
	++Frames;
	SlowFrames += Seconds > 1.0 / 30.0 ? 1 : 0;
	FrameSeconds += Seconds;
	WorstFrame = FMath::Max(WorstFrame, Seconds);
}

void ASlopeGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
	LogFrames();
	Super::EndPlay(Reason);
}

void ASlopeGameMode::LogFrames()
{
	if (Frames > 0 && FrameSeconds > 0.0)
	{
		UE_LOG(LogTemp, Display, TEXT("FRAMES %s: average %.1f fps, worst %.1f ms, %d of %d frames over 33 ms"),
			ANSI_TO_TCHAR(Slope::Active().Name), Frames / FrameSeconds, WorstFrame * 1000.0, SlowFrames, Frames);
	}
	Frames = SlowFrames = 0;
	FrameSeconds = WorstFrame = 0.0;
	SettleLeft = 2.0;
}

void ASlopeGameMode::SetCourse(int32 Index)
{
	LogFrames();
	const double BuildStart = FPlatformTime::Seconds();
	Slope::Select(Index);
	if (Snow)
	{
		Snow->Destroy();
	}
	if (Props)
	{
		Props->Destroy();
	}
	Snow = GetWorld()->SpawnActor<ASnowField>();
	if (Snow)
	{
		Snow->Build();
	}
	Props = GetWorld()->SpawnActor<ACourseProps>();
	if (Props)
	{
		Props->Build();
	}
	for (TActorIterator<ASnowRiderPawn> It(GetWorld()); It; ++It)
	{
		It->Restart();
	}
	UE_LOG(LogTemp, Display, TEXT("COURSE %s built in %.2f s"), ANSI_TO_TCHAR(Slope::Active().Name), FPlatformTime::Seconds() - BuildStart);
}
