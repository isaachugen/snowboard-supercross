#include "CourseTunnels.h"

#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "SnowRiderPawn.h"
#include "TunnelMesh.h"

namespace CourseTunnelParts
{
	constexpr int32 MaxRiderLights = 4;

	UMaterialInterface* FindTunnelMaterial(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Generated/%s.%s"), Name, Name);
		return LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	void AddTunnelSection(UProceduralMeshComponent* Mesh, int32 Section, const CourseMesh::Mesh& From, UMaterialInterface* Material)
	{
		if (From.Triangles.empty() || !Material)
		{
			return;
		}
		const int32 Count = static_cast<int32>(From.Points.size());
		TArray<FVector> Points, Normals;
		TArray<FLinearColor> Colors;
		TArray<FVector2D> Places;
		Points.Reserve(Count);
		Normals.Reserve(Count);
		Colors.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const RiderSim::Vec& P = From.Points[Index];
			const RiderSim::Vec& N = From.Normals[Index];
			const CourseMesh::Color& C = From.Colors[Index];
			Points.Add(FVector(P.X, P.Y, P.Z) * 100.0);
			Normals.Add(FVector(N.X, N.Y, N.Z));
			Colors.Add(FLinearColor(C.R, C.G, C.B, C.A));
		}
		Places.Init(FVector2D(0.5, 0.5), Count); // The middle of M_FxStreak. The other materials do not use it.
		const TArray<int32> Triangles(From.Triangles.data(), static_cast<int32>(From.Triangles.size()));
		Mesh->CreateMeshSection_LinearColor(Section, Points, Triangles, Normals, Places, Colors, TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(Section, Material);
	}
}

ACourseTunnels::ACourseTunnels()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // After the riders.
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ACourseTunnels::Build()
{
	const double BuildStart = FPlatformTime::Seconds();
	UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const auto Find = [this, Plain](const TCHAR* Name, const FLinearColor& Color) -> UMaterialInterface*
	{
		if (UMaterialInterface* Made = CourseTunnelParts::FindTunnelMaterial(Name))
		{
			return Made;
		}
		UMaterialInstanceDynamic* Fallback = UMaterialInstanceDynamic::Create(Plain, this);
		if (Fallback)
		{
			Fallback->SetVectorParameterValue(TEXT("Color"), Color);
		}
		return Fallback;
	};
	UMaterialInterface* Ice = Find(TEXT("M_Ice"), FLinearColor(0.16f, 0.45f, 0.70f));
	UMaterialInterface* Snow = Find(TEXT("M_Snow"), FLinearColor(0.78f, 0.82f, 0.88f));
	UMaterialInterface* Cave = CourseTunnelParts::FindTunnelMaterial(TEXT("M_IceCave"));
	if (!Cave)
	{
		UE_LOG(LogTemp, Warning, TEXT("TUNNELS: M_IceCave is missing, so the caves have no light of their own. Run Scripts/mac.sh materials."));
		Cave = Ice;
	}
	UMaterialInterface* Beam = CourseTunnelParts::FindTunnelMaterial(TEXT("M_FxStreak")); // Without it there are no beams.

	const int32 Count = static_cast<int32>(RiderSim::Slope::Active().Tunnels.size());
	const auto NewPart = [this](bool bShadow)
	{
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(bShadow);
		Mesh->RegisterComponent();
		return Mesh;
	};
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const TunnelMesh::Parts Made = TunnelMesh::Make(Index);
		UProceduralMeshComponent* Inside = NewPart(false); // Its light is already in its colours.
		CourseTunnelParts::AddTunnelSection(Inside, 0, Made.Cave, Cave);
		CourseTunnelParts::AddTunnelSection(Inside, 1, Made.Beams, Beam);
		UProceduralMeshComponent* Outside = NewPart(true);
		CourseTunnelParts::AddTunnelSection(Outside, 0, Made.Ice, Ice);
		CourseTunnelParts::AddTunnelSection(Outside, 1, Made.Snow, Snow);
	}
	SetActorTickEnabled(Count > 0);
	if (Count > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("TUNNELS %d, built in %.2f s"), Count, FPlatformTime::Seconds() - BuildStart);
	}
}

void ACourseTunnels::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	int32 Used = 0;
	for (TActorIterator<ASnowRiderPawn> It(GetWorld()); It && Used < CourseTunnelParts::MaxRiderLights; ++It, ++Used)
	{
		if (!RiderLights.IsValidIndex(Used))
		{
			UPointLightComponent* Made = NewObject<UPointLightComponent>(this);
			Made->SetupAttachment(GetRootComponent());
			Made->SetMobility(EComponentMobility::Movable);
			Made->SetCastShadows(false);
			Made->SetIntensityUnits(ELightUnits::Candelas);
			Made->SetIntensity(0.0f);
			Made->SetAttenuationRadius(420.0f); // Not up to the snow above the roof.
			Made->SetSourceRadius(40.0f);
			Made->RegisterComponent();
			RiderLights.Add(Made);
		}
		UPointLightComponent* Light = RiderLights[Used];
		const RiderSim::Rider& Rider = It->GetRider();
		const int Tunnel = Rider.Tunnel;
		const bool bInside = Tunnel >= 0 && Tunnel < static_cast<int>(RiderSim::Slope::Active().Tunnels.size()) && Rider.Pos.X > RiderSim::Slope::ActiveTunnel(Tunnel).Mouth;
		Light->SetVisibility(bInside);
		if (!bInside)
		{
			continue;
		}
		// The light that the cave has at this place, from above and a little behind, so that the camera sees it on the rider.
		const RiderSim::Vec Place = Rider.Pos + RiderSim::Vec{0, 0, 1.0};
		const TunnelMesh::Tone Here = TunnelMesh::Arrives(TunnelMesh::PlanOf(Tunnel), Place, RiderSim::Vec{0, 0, 1});
		const double Most = FMath::Max3(Here.R, Here.G, FMath::Max(Here.B, 0.05));
		const RiderSim::Vec Back = Rider.Vel.Unit() * -1.2;
		Light->SetWorldLocation(FVector(Rider.Pos.X + Back.X, Rider.Pos.Y + Back.Y, Rider.Pos.Z + 2.6) * 100.0);
		Light->SetLightColor(FLinearColor(static_cast<float>(Here.R / Most), static_cast<float>(Here.G / Most), static_cast<float>(Here.B / Most)));
		// White snow in the sun has a light of about 3 lux here, and this lamp is about 2.2 m away.
		Light->SetIntensity(static_cast<float>(16.0 * FMath::Min(Most + 0.08, 1.2)));
	}
	for (int32 Index = Used; Index < RiderLights.Num(); ++Index)
	{
		RiderLights[Index]->SetVisibility(false);
	}
}
