#include "SlopeGameMode.h"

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
#include "ProceduralMeshComponent.h"
#include "RiderSim.h"
#include "SlopeHUD.h"
#include "SnowRiderPawn.h"
#include "UObject/ConstructorHelpers.h"

namespace Slope = RiderSim::Slope;

ASlopeGameMode::ASlopeGameMode()
{
	DefaultPawnClass = ASnowRiderPawn::StaticClass();
	HUDClass = ASlopeHUD::StaticClass();

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	CubeMesh = Cube.Object;
	BlockMaterial = Material.Object;
}

void ASlopeGameMode::BeginPlay()
{
	Super::BeginPlay();
	BuildSnow();

	for (double X = 0.0; X < Slope::Finish; X += 60.0)
	{
		SpawnPole(X, -45.0, FLinearColor(0.02f, 0.1f, 0.5f));
		SpawnPole(X, 45.0, FLinearColor(0.02f, 0.1f, 0.5f));
	}
	for (int32 Index = 0; Index < Slope::RampCount; ++Index)
	{
		const Slope::Ramp Ramp = Slope::GetRamp(Index);
		SpawnPole(Ramp.X + Slope::RampLength - 1.0, Ramp.Y - Slope::RampHalfWidth, FLinearColor(0.8f, 0.1f, 0.02f));
		SpawnPole(Ramp.X + Slope::RampLength - 1.0, Ramp.Y + Slope::RampHalfWidth, FLinearColor(0.8f, 0.1f, 0.02f));
	}
	for (double Y = -40.0; Y <= 40.0; Y += 10.0)
	{
		SpawnPole(Slope::Finish, Y, FLinearColor(0.02f, 0.5f, 0.05f));
	}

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

void ASlopeGameMode::BuildSnow()
{
	AActor* Actor = GetWorld()->SpawnActor<AActor>();
	if (!Actor)
	{
		return;
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Actor, TEXT("Snow"));
	Actor->SetRootComponent(Mesh);
	Mesh->RegisterComponent();

	// Bands of two greys show the speed. Each band is one mesh section.
	constexpr double Cell = 1.0;
	constexpr int32 BandCells = 20;
	const int32 Across = FMath::RoundToInt32(2.0 * (Slope::HalfWidth + 10.0) / Cell);
	const int32 Bands = FMath::CeilToInt32(Slope::Length / (BandCells * Cell));

	UMaterialInstanceDynamic* Greys[2] = {
		UMaterialInstanceDynamic::Create(BlockMaterial, this), UMaterialInstanceDynamic::Create(BlockMaterial, this)};
	Greys[0]->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.62f, 0.66f, 0.72f));
	Greys[1]->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.50f, 0.54f, 0.60f));

	for (int32 Band = 0; Band < Bands; ++Band)
	{
		TArray<FVector> Vertices;
		TArray<FVector> Normals;
		TArray<int32> Triangles;
		for (int32 I = 0; I <= BandCells; ++I)
		{
			for (int32 J = 0; J <= Across; ++J)
			{
				const double X = (Band * BandCells + I) * Cell - 20.0;
				const double Y = (J - Across / 2) * Cell;
				const RiderSim::Vec N = Slope::Normal(X, Y);
				Vertices.Add(FVector(X, Y, Slope::Height(X, Y)) * 100.0);
				Normals.Add(FVector(N.X, N.Y, N.Z));
				if (I < BandCells && J < Across)
				{
					const int32 A = I * (Across + 1) + J;
					const int32 Down = A + Across + 1;
					Triangles.Append({A, A + 1, Down, A + 1, Down + 1, Down});
				}
			}
		}
		Mesh->CreateMeshSection_LinearColor(Band, Vertices, Triangles, Normals, TArray<FVector2D>(),
			TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(Band, Greys[Band % 2]);
	}
}

void ASlopeGameMode::SpawnPole(double X, double Y, const FLinearColor& Color)
{
	const FVector Location = FVector(X, Y, Slope::Height(X, Y) + 1.5) * 100.0;
	AStaticMeshActor* Pole = GetWorld()->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
	if (!Pole)
	{
		return;
	}
	UStaticMeshComponent* Mesh = Pole->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(CubeMesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pole->SetActorScale3D(FVector(0.2, 0.2, 3.0));
	if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(0, BlockMaterial))
	{
		Material->SetVectorParameterValue(TEXT("Color"), Color);
	}
}
