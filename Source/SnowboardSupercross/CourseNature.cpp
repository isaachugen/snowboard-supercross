#include "CourseNature.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/PlatformTime.h"
#include "NatureLayout.h"

namespace CourseNatureParts
{
	struct FClassRule
	{
		float Cull;    // Metres. The model disappears at this distance.
		bool bShadow;
	};

	// In the order of NatureLayout::Class. Tests/NatureLayoutTest.cpp counts the triangles with the same distances.
	// Shadows end at the distance of the sun in CourseSky. Small rocks have none: nobody sees them at riding speed.
	const FClassRule ClassRules[] = {
		{1800.0f, true},  // Cliff
		{900.0f, true},   // Large
		{500.0f, true},   // Middle
		{220.0f, false},  // Small
		{260.0f, true},   // Wood
		{200.0f, true},   // Tree: no far version
		{1200.0f, true},  // Forest
	};

	UStaticMesh* FindScanMesh(const FString& Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Scans/%s.%s"), *Name, *Name);
		return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

ACourseNature::ACourseNature()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

bool ACourseNature::HasModel(const TCHAR* Name)
{
	return CourseNatureParts::FindScanMesh(Name) != nullptr;
}

bool ACourseNature::HasCourseRocks()
{
	return HasModel(TEXT("rock_dome")) && HasModel(TEXT("rock_block")) && HasModel(TEXT("rock_mossy_b"));
}

void ACourseNature::Build(bool bCourseRocks)
{
	const double BuildStart = FPlatformTime::Seconds();
	std::vector<NatureLayout::Item> Items = NatureLayout::Make();
	if (bCourseRocks)
	{
		const std::vector<NatureLayout::Item> Rocks = NatureLayout::CourseRocks();
		Items.insert(Items.end(), Rocks.begin(), Rocks.end());
	}

	// One set for each model and class: small copies of a rock disappear earlier than large ones.
	TMap<TPair<FString, int32>, TArray<FTransform>> Sets;
	for (const NatureLayout::Item& Item : Items)
	{
		Sets.FindOrAdd(MakeTuple(FString(ANSI_TO_TCHAR(Item.Model->Model)), static_cast<int32>(Item.Kind)))
			.Emplace(FRotator(Item.Pitch, Item.Yaw, Item.Roll), FVector(Item.X, Item.Y, Item.Z) * 100.0, FVector(Item.Scale));
	}

	FString Missing;
	for (const TPair<TPair<FString, int32>, TArray<FTransform>>& Set : Sets)
	{
		const FString& Name = Set.Key.Key;
		const CourseNatureParts::FClassRule& Rule = CourseNatureParts::ClassRules[Set.Key.Value];
		UStaticMesh* Mesh = CourseNatureParts::FindScanMesh(Name);
		if (!Mesh)
		{
			if (!Missing.Contains(Name)) Missing += TEXT(" ") + Name;
			continue;
		}
		UHierarchicalInstancedStaticMeshComponent* Part = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		Part->SetupAttachment(GetRootComponent());
		Part->SetStaticMesh(Mesh); // The model has its own materials.
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(Rule.bShadow);
		const int32 End = FMath::RoundToInt32(Rule.Cull * 100.0f);
		Part->SetCullDistances(End * 4 / 5, End); // The dots of Scripts/see_through.py hide the change.
		Part->RegisterComponent();
		Part->AddInstances(Set.Value, false);
	}
	UE_LOG(LogTemp, Display, TEXT("NATURE %d objects, %d sets, built in %.2f s"), static_cast<int32>(Items.size()), Sets.Num(),
		FPlatformTime::Seconds() - BuildStart);
	if (!Missing.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("NATURE models not found in /Game/Scans:%s. Run Scripts/import_scans.py."), *Missing);
	}
}
