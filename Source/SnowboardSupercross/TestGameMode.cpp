#include "TestGameMode.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TestHUD.h"
#include "TestRiderPawn.h"
#include "UObject/ConstructorHelpers.h"

ATestGameMode::ATestGameMode()
{
	DefaultPawnClass = ATestRiderPawn::StaticClass();
	HUDClass = ATestHUD::StaticClass();

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	BlockMaterial = Material.Object;
}

void ATestGameMode::BeginPlay()
{
	Super::BeginPlay();

	// Floor: the top surface is at Z = 0.
	SpawnBlock(FVector(0.0, 0.0, -50.0), FVector(400.0, 400.0, 1.0), FLinearColor(0.55f, 0.6f, 0.65f));

	// Markers make the movement easy to see.
	for (int32 X = -4; X <= 4; ++X)
	{
		for (int32 Y = -4; Y <= 4; ++Y)
		{
			SpawnBlock(FVector(X * 2000.0 + 1000.0, Y * 2000.0 + 1000.0, 100.0), FVector(0.5, 0.5, 2.0),
				FLinearColor(0.8f, 0.2f, 0.05f));
		}
	}

	// The light points along the start direction, so that the camera sees lit faces.
	ADirectionalLight* Sun = GetWorld()->SpawnActorDeferred<ADirectionalLight>(
		ADirectionalLight::StaticClass(), FTransform(FRotator(-45.0, 20.0, 0.0)));
	if (Sun)
	{
		Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		if (UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			Light->SetIntensity(4.0f);
			Light->SetAtmosphereSunLight(true);
		}
		Sun->FinishSpawning(FTransform(FRotator(-45.0, 20.0, 0.0)));
	}
	GetWorld()->SpawnActor<ASkyAtmosphere>();

	const int32 Wanted = FMath::Clamp(LocalPlayers, 1, 4);
	for (int32 Index = UGameplayStatics::GetNumLocalPlayerControllers(this); Index < Wanted; ++Index)
	{
		UGameplayStatics::CreatePlayer(this, -1, true);
	}
}

void ATestGameMode::RestartPlayer(AController* NewPlayer)
{
	// The test map has no PlayerStart actors, so put riders side by side.
	const FVector Start(0.0, 300.0 * RidersSpawned++, 0.0);
	RestartPlayerAtTransform(NewPlayer, FTransform(Start));
}

void ATestGameMode::SpawnBlock(const FVector& Location, const FVector& Scale, const FLinearColor& Color)
{
	AStaticMeshActor* Block = GetWorld()->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
	if (!Block)
	{
		return;
	}
	UStaticMeshComponent* Mesh = Block->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(CubeMesh);
	Block->SetActorScale3D(Scale);
	if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(0, BlockMaterial))
	{
		Material->SetVectorParameterValue(TEXT("Color"), Color);
	}
}
