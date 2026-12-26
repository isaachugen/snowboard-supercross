#include "CourseFeaturesActor.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "FeatureLayout.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"

ACourseFeatures::ACourseFeatures()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ACourseFeatures::Build()
{
	const double BuildStart = FPlatformTime::Seconds();
	const std::vector<FeatureLayout::Item> Items = FeatureLayout::Make();
	UMaterialInstanceDynamic* SimpleColor = nullptr;
	FString Missing;
	int32 Kinds = 0;
	for (const FeatureLayout::ModelRule& Rule : FeatureLayout::Rules())
	{
		TArray<FTransform> Places;
		for (const FeatureLayout::Item& Item : Items)
		{
			if (FCStringAnsi::Strcmp(Item.Model, Rule.Name) == 0)
			{
				Places.Emplace(FRotator(Item.Pitch, Item.Yaw, Item.Roll), FVector(Item.X, Item.Y, Item.Z) * 100.0, FVector(Item.ScaleX, Item.ScaleY, Item.ScaleZ));
			}
		}
		if (Places.Num() == 0)
		{
			continue;
		}
		++Kinds;
		const FString ModelName(ANSI_TO_TCHAR(Rule.Name));
		const FString Path = FString::Printf(TEXT("/Game/Features/%s.%s"), *ModelName, *ModelName);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		const bool bSimple = Mesh == nullptr;
		if (bSimple)
		{
			Missing += TEXT(" ") + ModelName;
			Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			const FVector Low(Rule.Low.X, Rule.Low.Y, Rule.Low.Z);
			const FVector High(Rule.High.X, Rule.High.Y, Rule.High.Z);
			for (FTransform& Where : Places)
			{
				// The cube is 1 m wide around its middle.
				Where = FTransform(Where.GetRotation(), Where.TransformPosition((Low + High) * 50.0), Where.GetScale3D() * (High - Low));
			}
			if (!SimpleColor)
			{
				UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/M_Block.M_Block"), nullptr, LOAD_NoWarn | LOAD_Quiet);
				if (!Parent)
				{
					Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
				}
				SimpleColor = UMaterialInstanceDynamic::Create(Parent, this);
				SimpleColor->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.10f, 0.06f, 0.04f));
			}
		}
		// The hierarchical type selects the detail level and the visibility for each group of objects.
		UHierarchicalInstancedStaticMeshComponent* Set = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		Set->SetupAttachment(GetRootComponent());
		Set->SetStaticMesh(Mesh);
		if (bSimple)
		{
			Set->SetMaterial(0, SimpleColor);
		}
		Set->SetCollisionEnabled(ECollisionEnabled::NoCollision); // RiderSim.h has its own solid parts.
		Set->SetCanEverAffectNavigation(false);
		const int32 End = FMath::RoundToInt32(Rule.Cull * 100.0);
		Set->SetCullDistances(End * 4 / 5, End); // The dots of Scripts/see_through.py hide the change.
		Set->RegisterComponent();
		Set->AddInstances(Places, false);
	}
	UE_LOG(LogTemp, Display, TEXT("FEATURES %d objects, %d kinds, built in %.2f s"), static_cast<int32>(Items.size()), Kinds,
		FPlatformTime::Seconds() - BuildStart);
	if (!Missing.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("FEATURES models not found in /Game/Features:%s. Run Scripts/import_features.py."), *Missing);
	}
}
