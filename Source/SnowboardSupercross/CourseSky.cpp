#include "CourseSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Course.h"

namespace
{
	/** Light of one course. A course that is not in the list uses the first row. */
	struct FSkyLook
	{
		double SunHeight;    // Degrees above the horizon. A low sun shows the shape of the snow.
		double SunFrom;      // Degrees from the riding direction. 0 = in front, 90 = right.
		float SunPower;
		FLinearColor SunColor;
		float SkyPower;
		float FogDensity;
		FLinearColor FogColor;
	};

	const FSkyLook SkyLooks[] = {
		{35.0, 60.0, 3.6f, FLinearColor(1.0f, 0.95f, 0.88f), 0.8f, 0.0030f, FLinearColor(0.42f, 0.56f, 0.75f)},  // Test Slope: clear day.
		{24.0, 55.0, 3.8f, FLinearColor(1.0f, 0.95f, 0.88f), 0.8f, 0.0075f, FLinearColor(0.45f, 0.54f, 0.68f)},  // Larch Run: morning haze.
		{38.0, -40.0, 3.4f, FLinearColor(0.95f, 0.97f, 1.0f), 1.0f, 0.0060f, FLinearColor(0.38f, 0.56f, 0.78f)}, // Blue Hollow: cold air.
		{16.0, 70.0, 4.2f, FLinearColor(1.0f, 0.89f, 0.76f), 0.8f, 0.0030f, FLinearColor(0.55f, 0.50f, 0.56f)},  // Hammer Ridge: late sun.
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

	// Without this light, all shadows are black.
	SkyGlow = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyGlow"));
	SkyGlow->SetupAttachment(RootComponent);
	SkyGlow->SetMobility(EComponentMobility::Movable);
	SkyGlow->bRealTimeCapture = true;
	SkyGlow->bLowerHemisphereIsBlack = false; // Snow below the rider also gives light.

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Fog->SetMobility(EComponentMobility::Movable);

	Grade = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Grade"));
	Grade->SetupAttachment(RootComponent);
	Grade->bUnbound = true;
	FPostProcessSettings& Look = Grade->Settings;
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

	// The fog is thicker in the valley. It hides the far edge of the terrain.
	const RiderSim::Slope::Course& C = RiderSim::Slope::Active();
	Fog->SetWorldLocation(FVector(0.0, 0.0, 100.0 * RiderSim::Slope::BaseHeight(C.Finish, RiderSim::Slope::Center(C.Finish))));
	Fog->SetFogDensity(Look.FogDensity);
	Fog->SetFogHeightFalloff(0.015f);
	Fog->SetFogInscatteringColor(Look.FogColor);
	Fog->SetStartDistance(12000.0f);
	Fog->SetFogMaxOpacity(0.9f);
	Fog->SetDirectionalInscatteringColor(Look.SunColor * 0.25f);
	Fog->SetDirectionalInscatteringExponent(8.0f);
	Fog->SetDirectionalInscatteringStartDistance(30000.0f);
}
