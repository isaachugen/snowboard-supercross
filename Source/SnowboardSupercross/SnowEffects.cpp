#include "SnowEffects.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "SnowRiderPawn.h"

namespace SnowEffectsData
{
	struct FLayerLook
	{
		const TCHAR* Material;
		float Gain; // Brightness. 0 = the value in the material.
	};

	/** The order of SnowFx::Layer. */
	const FLayerLook LayerLooks[] = {
		{TEXT("/Game/Generated/M_FxSnow.M_FxSnow"), 0.0f},
		{TEXT("/Game/Generated/M_FxStreak.M_FxStreak"), 2.0f},
		{TEXT("/Game/Generated/M_FxGlow.M_FxGlow"), 0.0f},
		{TEXT("/Game/Generated/M_FxShadow.M_FxShadow"), 0.0f},
		{TEXT("/Game/Generated/M_FxSnow.M_FxSnow"), 0.0f},
		{TEXT("/Game/Generated/M_FxStreak.M_FxStreak"), 0.0f},
		{TEXT("/Game/Generated/M_FxShadow.M_FxShadow"), 0.0f},
	};
	static_assert(UE_ARRAY_COUNT(LayerLooks) == SnowFx::LayerCount, "Each layer needs a material");

	RiderSim::Vec ToFxMetres(const FVector& V)
	{
		return {V.X / 100.0, V.Y / 100.0, V.Z / 100.0};
	}

	RiderSim::Vec ToFxDirection(const FVector& V)
	{
		return {V.X, V.Y, V.Z};
	}
}

ASnowEffects::ASnowEffects()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // After the rider and the camera.

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	const auto MakeMesh = [this](const TCHAR* Name)
	{
		UProceduralMeshComponent* Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		return Mesh;
	};
	SharedMesh = MakeMesh(TEXT("SharedMesh"));
	OwnMesh = MakeMesh(TEXT("OwnMesh"));
	OwnMesh->SetOnlyOwnerSee(true); // The owner is the pawn, and the pawn is the view target of its player.
}

ASnowEffects* ASnowEffects::For(ASnowRiderPawn* Pawn)
{
	if (!Pawn || !Pawn->GetWorld())
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.Owner = Pawn;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASnowEffects* Effects = Pawn->GetWorld()->SpawnActor<ASnowEffects>(ASnowEffects::StaticClass(), FTransform::Identity, Params);
	if (Effects)
	{
		Effects->RiderPawn = Pawn;
		Effects->MakeLayers();
	}
	return Effects;
}

UProceduralMeshComponent* ASnowEffects::MeshOf(int32 Index) const
{
	return Index >= SnowFx::Flakes ? OwnMesh.Get() : SharedMesh.Get();
}

int32 ASnowEffects::SectionOf(int32 Index)
{
	return Index >= SnowFx::Flakes ? Index - SnowFx::Flakes : Index;
}

void ASnowEffects::MakeLayers()
{
	for (int32 Index = 0; Index < SnowFx::LayerCount; ++Index)
	{
		const SnowEffectsData::FLayerLook& Look = SnowEffectsData::LayerLooks[Index];
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Look.Material, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Material)
		{
			UE_LOG(LogTemp, Warning, TEXT("EFFECTS: %s is missing. This effect is off. Run Scripts/mac.sh materials."), Look.Material);
			continue;
		}
		if (Look.Gain > 0.0f)
		{
			UMaterialInstanceDynamic* Bright = UMaterialInstanceDynamic::Create(Material, this);
			Bright->SetScalarParameterValue(TEXT("Gain"), Look.Gain);
			Material = Bright;
		}
		if (Index == SnowFx::Snow || Index == SnowFx::Flakes)
		{
			UMaterialInstanceDynamic* Lit = UMaterialInstanceDynamic::Create(Material, this);
			SnowLooks.Add(Lit);
			Material = Lit;
		}

		// All quads exist from the start. Later only positions and colours change, which is much cheaper.
		FLayer& Layer = Layers[Index];
		const int32 Quads = SnowFx::Capacity[static_cast<size_t>(Index)];
		const FVector Start = RiderPawn->GetActorLocation();
		Layer.Places.Init(Start, Quads * 4);
		Layer.Colors.Init(FLinearColor::Transparent, Quads * 4);
		TArray<FVector> Normals;
		Normals.Init(FVector::UpVector, Quads * 4);
		TArray<FVector2D> Coordinates;
		TArray<int32> Triangles;
		Coordinates.Reserve(Quads * 4);
		Triangles.Reserve(Quads * 6);
		for (int32 Quad = 0; Quad < Quads; ++Quad)
		{
			for (int32 Corner = 0; Corner < 4; ++Corner)
			{
				float U = 0.0f, V = 0.0f;
				SnowFx::System::Corner(Index, Quad, Corner, U, V);
				Coordinates.Add(FVector2D(U, V));
			}
			const int32 A = Quad * 4;
			Triangles.Append({A, A + 1, A + 2, A, A + 2, A + 3});
		}
		UProceduralMeshComponent* Mesh = MeshOf(Index);
		Mesh->CreateMeshSection_LinearColor(SectionOf(Index), Layer.Places, Triangles, Normals, Coordinates, Layer.Colors,
			TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(SectionOf(Index), Material);
		Layer.bReady = true;
	}
}

void ASnowEffects::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ASnowRiderPawn* Pawn = RiderPawn.Get();
	if (!Pawn)
	{
		Destroy();
		return;
	}
	// A rider without a player uses the camera of the first player.
	const APlayerController* Player = Cast<APlayerController>(Pawn->GetController());
	if (!Player)
	{
		Player = GetWorld()->GetFirstPlayerController();
	}
	if (!Player || !Player->PlayerCameraManager)
	{
		return;
	}
	const FRotationMatrix Axes(Player->PlayerCameraManager->GetCameraRotation());
	SnowFx::View Camera;
	Camera.Pos = SnowEffectsData::ToFxMetres(Player->PlayerCameraManager->GetCameraLocation());
	Camera.Forward = SnowEffectsData::ToFxDirection(Axes.GetScaledAxis(EAxis::X));
	Camera.Right = SnowEffectsData::ToFxDirection(Axes.GetScaledAxis(EAxis::Y));
	Camera.Up = SnowEffectsData::ToFxDirection(Axes.GetScaledAxis(EAxis::Z));

	const UGameInstance* Game = GetGameInstance();
	Particles.Density = Game && Game->GetNumLocalPlayers() > 1 ? 0.6 : 1.0;
	Particles.Step(Pawn->GetRider(), Camera, Pawn->GetMenu().IsOpen() ? 0.0 : static_cast<double>(DeltaSeconds));
	// The spray gets the light of the snow below the rider: the same direction, the same sun and the same shadows.
	const RiderSim::Vec Ground = Pawn->GetRider().GroundUp();
	for (UMaterialInstanceDynamic* Lit : SnowLooks)
	{
		Lit->SetVectorParameterValue(TEXT("GroundUp"), FLinearColor(FVector(Ground.X, Ground.Y, Ground.Z)));
		Lit->SetScalarParameterValue(TEXT("Cave"), static_cast<float>(Particles.InTunnel()));
	}
	for (int32 Index = 0; Index < SnowFx::LayerCount; ++Index)
	{
		ShowLayer(Index);
	}
}

void ASnowEffects::ShowLayer(int32 Index)
{
	FLayer& Layer = Layers[Index];
	const int32 Live = Particles.Live(static_cast<SnowFx::Layer>(Index));
	if (!Layer.bReady || (Live == 0 && Layer.Shown == 0))
	{
		return;
	}
	Layer.Shown = Live;
	const std::vector<SnowFx::Vertex>& From = Particles.Get(static_cast<SnowFx::Layer>(Index));
	for (int32 Point = 0; Point < Layer.Places.Num(); ++Point)
	{
		const SnowFx::Vertex& Source = From[static_cast<size_t>(Point)];
		Layer.Places[Point] = FVector(Source.X, Source.Y, Source.Z) * 100.0;
		Layer.Colors[Point] = FLinearColor(Source.R, Source.G, Source.B, Source.A);
	}
	// Empty lists keep the old values.
	MeshOf(Index)->UpdateMeshSection_LinearColor(SectionOf(Index), Layer.Places, TArray<FVector>(), TArray<FVector2D>(), Layer.Colors,
		TArray<FProcMeshTangent>(), false);
}
