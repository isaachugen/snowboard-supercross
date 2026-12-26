#include "CourseSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Course.h"
#include "CourseMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/**
	 * Light of one course. A course that is not in the list uses the first row.
	 * Tools/preview/swatch.py prints the colour of the snow for each row, without Unreal.
	 */
	struct FSkyLook
	{
		double SunHeight;    // Degrees above the horizon. A low sun shows the shape of the snow.
		double SunFrom;      // Degrees from the riding direction. 0 = in front, 90 = right.
		float SunPower;
		FLinearColor SunColor; // Before the air. The air takes away much blue from a low sun, so white snow needs a blue value.
		float SkyPower;
		float FogDensity;
		FLinearColor FogColor;
		FLinearColor CloudColor; // Thin clouds far from the sun. They are brighter near the sun.
	};

	// The sea of cloud in the valley: the side to the sun, and the side away from it.
	const FLinearColor CloudSeaLit(0.56f, 0.49f, 0.43f);
	const FLinearColor CloudSeaShade(0.13f, 0.16f, 0.25f);

	const FSkyLook SkyLooks[] = {
		// Test Slope: clear day.
		{22.0, 52.0, 2.7f, FLinearColor(0.80f, 0.87f, 1.0f), 1.25f, 0.0060f, FLinearColor(0.19f, 0.27f, 0.38f), FLinearColor(0.42f, 0.47f, 0.54f)},
		// Larch Run: morning haze.
		{17.0, 46.0, 3.8f, FLinearColor(0.76f, 0.83f, 1.0f), 1.10f, 0.0075f, FLinearColor(0.23f, 0.29f, 0.37f), FLinearColor(0.48f, 0.47f, 0.48f)},
		// Blue Hollow: cold air.
		{25.0, -50.0, 2.4f, FLinearColor(0.76f, 0.84f, 1.0f), 1.20f, 0.0060f, FLinearColor(0.16f, 0.26f, 0.39f), FLinearColor(0.40f, 0.46f, 0.55f)},
		// Hammer Ridge: late sun.
		{14.0, 48.0, 5.1f, FLinearColor(0.67f, 0.79f, 1.0f), 0.92f, 0.0042f, FLinearColor(0.27f, 0.28f, 0.33f), FLinearColor(0.55f, 0.46f, 0.43f)},
		// Lantern Cirque: cold dusk, high in the mountains.
		{12.0, 44.0, 6.1f, FLinearColor(0.58f, 0.72f, 1.0f), 0.85f, 0.0065f, FLinearColor(0.21f, 0.23f, 0.35f), FLinearColor(0.50f, 0.38f, 0.44f)},
	};
}

ACourseSky::ACourseSky()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetAtmosphereSunLight(true);
	Sun->DynamicShadowDistanceMovableLight = 22000.0f; // 220 m is sufficient at this speed, and costs less.
	Sun->DynamicShadowCascades = 3;

	// The courses go far below the start. The planet surface must stay below the lowest valley.
	Sky = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Sky"));
	Sky->SetupAttachment(RootComponent);
	Sky->SetMobility(EComponentMobility::Movable);
	Sky->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtComponentTransform;
	Sky->SetRelativeLocation(FVector(0.0, 0.0, -300000.0));
	// A little more dust in the air, up to the height of the course. It makes a soft glow around the sun and a pale horizon.
	Sky->MieScatteringScale = 0.008f;
	Sky->MieExponentialDistribution = 4.0f;
	Sky->MieAnisotropy = 0.82f;

	// Without this light, all shadows are black.
	SkyGlow = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyGlow"));
	SkyGlow->SetupAttachment(RootComponent);
	SkyGlow->SetMobility(EComponentMobility::Movable);
	SkyGlow->bRealTimeCapture = true;
	SkyGlow->bLowerHemisphereIsBlack = false; // Snow below the rider also gives light.

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Fog->SetMobility(EComponentMobility::Movable);
	// Only FogColor sets the colour of the fog. The sky does not add a second colour.
	Fog->SkyAtmosphereAmbientContributionColorScale = FLinearColor::Black;

	Clouds = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(RootComponent);
	Clouds->SetMobility(EComponentMobility::Movable);
	Clouds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Clouds->SetCastShadow(false);
	Clouds->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	Clouds->SetStaticMesh(Plane.Object);
	Clouds->SetRelativeLocation(FVector(150000.0, 0.0, 320000.0)); // 3200 m above the start.
	Clouds->SetRelativeScale3D(FVector(60000.0, 60000.0, 1.0));    // 60 km. The material hides the far edge.

	CloudSea = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CloudSea"));
	CloudSea->SetupAttachment(RootComponent);
	CloudSea->SetMobility(EComponentMobility::Movable);
	CloudSea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CloudSea->SetCastShadow(false);

	Grade = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Grade"));
	Grade->SetupAttachment(RootComponent);
	Grade->bUnbound = true;
	FPostProcessSettings& Look = Grade->Settings;
	// A fixed exposure. Without this, it depends on the defaults of the engine. One step more = two times the light.
	Look.bOverride_AutoExposureMethod = true;
	Look.AutoExposureMethod = AEM_Manual;
	Look.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Look.AutoExposureApplyPhysicalCameraExposure = false;
	Look.bOverride_AutoExposureBias = true;
	Look.AutoExposureBias = 0.8f;
	Look.bOverride_ColorContrast = true;
	Look.ColorContrast = FVector4(1.08, 1.08, 1.08, 1.0);
	Look.bOverride_ColorSaturation = true;
	Look.ColorSaturation = FVector4(1.05, 1.05, 1.05, 1.0);
	Look.bOverride_BloomIntensity = true;
	Look.BloomIntensity = 0.35f;
	Look.bOverride_VignetteIntensity = true;
	Look.VignetteIntensity = 0.25f;
	Look.bOverride_AmbientOcclusionIntensity = true;
	Look.AmbientOcclusionIntensity = 0.6f;
	Look.bOverride_AmbientOcclusionRadius = true;
	Look.AmbientOcclusionRadius = 120.0f;
}

void ACourseSky::Apply()
{
	const int32 Course = RiderSim::Slope::Selected();
	const FSkyLook& Look = SkyLooks[Course >= 0 && Course < static_cast<int32>(UE_ARRAY_COUNT(SkyLooks)) ? Course : 0];

	// The light points away from the sun.
	Sun->SetWorldRotation(FRotator(-Look.SunHeight, Look.SunFrom + 180.0, 0.0));
	Sun->SetIntensity(Look.SunPower);
	Sun->SetLightColor(Look.SunColor);
	SkyGlow->SetIntensity(Look.SkyPower);
	SkyGlow->SetLightColor(FLinearColor(1.0f, 0.95f, 0.86f)); // Blue-grey shadows. Without this, they are too blue.

	// The fog is thicker in the valley. It gives the far trees less contrast and hides the far edge of the terrain.
	const RiderSim::Slope::Course& C = RiderSim::Slope::Active();
	Fog->SetWorldLocation(FVector(0.0, 0.0, 100.0 * RiderSim::Slope::BaseHeight(C.Finish, RiderSim::Slope::Center(C.Finish))));
	Fog->SetFogDensity(Look.FogDensity);
	Fog->SetFogHeightFalloff(0.015f);
	Fog->SetFogInscatteringColor(Look.FogColor);
	Fog->SetStartDistance(6000.0f);
	Fog->SetFogMaxOpacity(0.96f);
	// A second, low layer: a sea of cloud in the valleys below the finish. It hides the last edge of the land.
	// It is part of the same fog pass, so it has almost no cost.
	Fog->SecondFogData.FogDensity = 0.06f;
	Fog->SecondFogData.FogHeightFalloff = 0.5f;
	Fog->SecondFogData.FogHeightOffset = -6000.0f;
	if (C.CloudSea < 0)
	{
		// With a real sea of cloud, the fog stays under its top.
		const double Finish = RiderSim::Slope::BaseHeight(C.Finish, RiderSim::Slope::Center(C.Finish));
		Fog->SecondFogData.FogHeightOffset = static_cast<float>(100.0 * (C.CloudSea - 40.0 - Finish));
	}
	Fog->SetDirectionalInscatteringColor(FLinearColor(0.32f, 0.25f, 0.18f)); // Warm, like the sun after the air.
	Fog->SetDirectionalInscatteringExponent(8.0f);
	Fog->SetDirectionalInscatteringStartDistance(30000.0f);
	Fog->MarkRenderStateDirty();

	BuildCloudSea(-Sun->GetComponentRotation().Vector());

	// Scripts/make_sky_materials.py makes this material.
	if (UMaterialInterface* Thin = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/M_ThinCloud.M_ThinCloud"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		UMaterialInstanceDynamic* Lit = UMaterialInstanceDynamic::Create(Thin, this);
		const FVector ToSun = -Sun->GetComponentRotation().Vector();
		Lit->SetVectorParameterValue(TEXT("ToSun"), FLinearColor(ToSun));
		Lit->SetVectorParameterValue(TEXT("CloudColor"), Look.CloudColor);
		Clouds->SetMaterial(0, Lit);
		Clouds->SetVisibility(true);
	}
}

void ACourseSky::BuildCloudSea(const FVector& ToSun)
{
	CloudSea->ClearAllMeshSections();
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/M_CloudSea.M_CloudSea"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const CourseMesh::Mesh Top = CourseMesh::MakeCloudSea();
	if (!Material || Top.Triangles.empty())
	{
		return; // Only the fog fills the valley.
	}
	TArray<FVector> Vertices, Normals;
	TArray<FLinearColor> Colors;
	for (size_t Index = 0; Index < Top.Points.size(); ++Index)
	{
		const RiderSim::Vec& P = Top.Points[Index];
		const RiderSim::Vec& N = Top.Normals[Index];
		Vertices.Add(FVector(P.X, P.Y, P.Z) * 100.0);
		Normals.Add(FVector(N.X, N.Y, N.Z));
		// Red is the light of the sun on the cloud, 0 to 1. The material makes the colours from it.
		const float Light = static_cast<float>(CourseMesh::CloudLight(N, {ToSun.X, ToSun.Y, ToSun.Z})) * (0.85f + 0.3f * Top.Colors[Index].R);
		Colors.Add(FLinearColor(FMath::Min(Light, 1.0f), 0.0f, 0.0f, Top.Colors[Index].A));
	}
	const TArray<int32> Triangles(Top.Triangles.data(), static_cast<int32>(Top.Triangles.size()));
	CloudSea->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
	UMaterialInstanceDynamic* Lit = UMaterialInstanceDynamic::Create(Material, this);
	Lit->SetVectorParameterValue(TEXT("LitColor"), CloudSeaLit);
	Lit->SetVectorParameterValue(TEXT("ShadeColor"), CloudSeaShade);
	CloudSea->SetMaterial(0, Lit);
}
