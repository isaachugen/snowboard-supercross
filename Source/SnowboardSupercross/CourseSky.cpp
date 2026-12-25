#include "CourseSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Course.h"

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
	};

	const FSkyLook SkyLooks[] = {
		{35.0, 60.0, 4.1f, FLinearColor(0.84f, 0.90f, 1.0f), 1.3f, 0.0060f, FLinearColor(0.17f, 0.26f, 0.38f)},  // Test Slope: clear day.
		{24.0, 55.0, 4.8f, FLinearColor(0.82f, 0.88f, 1.0f), 1.3f, 0.0110f, FLinearColor(0.19f, 0.26f, 0.35f)},  // Larch Run: morning haze.
		{38.0, -40.0, 3.9f, FLinearColor(0.80f, 0.89f, 1.0f), 1.3f, 0.0100f, FLinearColor(0.13f, 0.24f, 0.38f)}, // Blue Hollow: cold air.
		{17.0, 70.0, 6.4f, FLinearColor(0.85f, 0.88f, 1.0f), 1.2f, 0.0060f, FLinearColor(0.23f, 0.25f, 0.32f)},  // Hammer Ridge: late sun.
		{14.0, 60.0, 7.0f, FLinearColor(0.78f, 0.76f, 1.0f), 1.3f, 0.0070f, FLinearColor(0.19f, 0.20f, 0.33f)},  // Lantern Cirque: dusk.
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
	// Only FogColor sets the colour of the fog. The sky does not add a second colour.
	Fog->SkyAtmosphereAmbientContributionColorScale = FLinearColor::Black;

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
	Look.AutoExposureBias = 1.0f;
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
	SkyGlow->SetLightColor(FLinearColor(1.0f, 0.86f, 0.70f)); // Blue-grey shadows. Without this, they are too blue.

	// The fog is thicker in the valley. It gives the far trees less contrast and hides the far edge of the terrain.
	const RiderSim::Slope::Course& C = RiderSim::Slope::Active();
	Fog->SetWorldLocation(FVector(0.0, 0.0, 100.0 * RiderSim::Slope::BaseHeight(C.Finish, RiderSim::Slope::Center(C.Finish))));
	Fog->SetFogDensity(Look.FogDensity);
	Fog->SetFogHeightFalloff(0.015f);
	Fog->SetFogInscatteringColor(Look.FogColor);
	Fog->SetStartDistance(6000.0f);
	Fog->SetFogMaxOpacity(0.96f);
	Fog->SetDirectionalInscatteringColor(Look.SunColor * 0.25f);
	Fog->SetDirectionalInscatteringExponent(8.0f);
	Fog->SetDirectionalInscatteringStartDistance(30000.0f);
}
