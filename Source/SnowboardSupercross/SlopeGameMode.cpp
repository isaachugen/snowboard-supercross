#include "SlopeGameMode.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "CourseProps.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "RiderSim.h"
#include "SlopeHUD.h"
#include "SnowField.h"
#include "SnowRiderPawn.h"

namespace Slope = RiderSim::Slope;

ASlopeGameMode::ASlopeGameMode()
{
	DefaultPawnClass = ASnowRiderPawn::StaticClass();
	HUDClass = ASlopeHUD::StaticClass();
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

void ASlopeGameMode::SetCourse(int32 Index)
{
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
}
