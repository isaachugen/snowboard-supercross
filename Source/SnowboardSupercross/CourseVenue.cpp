#include "CourseVenue.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/PlatformTime.h"

namespace CourseVenueParts
{
	struct FModelRule
	{
		const char* Name;
		float Cull;    // Metres. The model disappears at this distance. 0 = never.
		bool bShadow;
	};

	// Small things disappear early. At 40 m/s, 250 m is 6 s of riding.
	const FModelRule ModelRules[] = {
		{"start_house", 900.0f, true}, {"finish_arch", 0.0f, true}, {"inflatable_arch", 600.0f, true}, {"banner_fence", 380.0f, true},
		{"flag_a", 350.0f, true}, {"flag_b", 350.0f, true}, {"flag_c", 350.0f, true}, {"marker_pole", 280.0f, false}, {"marker_disc", 220.0f, false},
		{"net_10m", 320.0f, true}, {"crash_pad", 320.0f, true}, {"jump_frame_wood", 260.0f, false}, {"jump_frame_steel", 260.0f, false},
		{"rail_metal", 420.0f, true}, {"box_wood", 420.0f, true}, {"log_rail", 420.0f, true},
		{"lift_tower", 1400.0f, true}, {"lift_station", 1000.0f, true}, {"lift_chair", 500.0f, true}, {"lift_cable", 700.0f, false},
		{"groomer", 700.0f, true}, {"chalet_a", 1600.0f, true}, {"chalet_b", 1600.0f, true}, {"grandstand", 900.0f, true},
		{"person_a", 240.0f, true}, {"person_b", 240.0f, true}, {"person_c", 240.0f, true}, {"person_d", 240.0f, true},
		{"person_e", 240.0f, true}, {"person_f", 240.0f, true}, {"person_g", 240.0f, true}, {"person_h", 240.0f, true},
		{"helicopter_rotor", 800.0f, true}, {"helicopter_tail", 300.0f, false},
		{"light_tower", 1200.0f, true}, {"scoreboard", 1400.0f, true}, {"trail_sign", 350.0f, true}, {"helicopter", 800.0f, true},
	};

	constexpr double ChairSpeed = 2.5; // Metres in one second.
	constexpr double RotorSpeed = 260; // Degrees in one second. The engine warms up.

	UStaticMesh* FindVenueMesh(const FString& Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/Venue/SM_%s.SM_%s"), *Name, *Name);
		return LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

ACourseVenue::ACourseVenue()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

bool ACourseVenue::HasModel(const TCHAR* Name)
{
	return CourseVenueParts::FindVenueMesh(Name) != nullptr;
}

void ACourseVenue::Build()
{
	const double BuildStart = FPlatformTime::Seconds();
	const std::vector<VenueLayout::Item> Items = VenueLayout::Make(&Chairs);
	TMap<FString, TArray<FTransform>> Places;
	for (const VenueLayout::Item& Item : Items)
	{
		Places.FindOrAdd(FString(ANSI_TO_TCHAR(Item.Model))).Emplace(FRotator(Item.Pitch, Item.Yaw, Item.Roll),
			FVector(Item.X, Item.Y, Item.Z) * 100.0, FVector(Item.ScaleX, Item.ScaleY, Item.ScaleZ));
	}

	FString Missing;
	for (const TPair<FString, TArray<FTransform>>& Place : Places)
	{
		UStaticMesh* Mesh = CourseVenueParts::FindVenueMesh(Place.Key);
		if (!Mesh)
		{
			Missing += TEXT(" ") + Place.Key;
			continue;
		}
		if (Place.Key.StartsWith(TEXT("helicopter_")))
		{
			for (const FTransform& Where : Place.Value)
			{
				UStaticMeshComponent* Rotor = NewObject<UStaticMeshComponent>(this);
				Rotor->SetupAttachment(GetRootComponent());
				Rotor->SetStaticMesh(Mesh);
				Rotor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Rotor->SetCanEverAffectNavigation(false);
				Rotor->SetCullDistance(80000.0f);
				Rotor->SetRelativeTransform(Where);
				Rotor->RegisterComponent();
				Rotors.Add(Rotor);
				RotorRest.Add(Where.GetRotation());
			}
			continue;
		}
		// The hierarchical type selects the detail level and the visibility for each group of objects.
		// The chairs move, and for moving objects the simple type is cheaper: it has no tree to build again.
		const bool bChairs = Place.Key == TEXT("lift_chair");
		UInstancedStaticMeshComponent* Set = bChairs ? NewObject<UInstancedStaticMeshComponent>(this) : NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		Set->SetupAttachment(GetRootComponent());
		Set->SetStaticMesh(Mesh); // The model has its own materials.
		Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Set->SetCanEverAffectNavigation(false);
		for (const CourseVenueParts::FModelRule& Rule : CourseVenueParts::ModelRules)
		{
			if (Place.Key == ANSI_TO_TCHAR(Rule.Name))
			{
				Set->SetCastShadow(Rule.bShadow);
				const int32 End = FMath::RoundToInt32(Rule.Cull * 100.0f);
				Set->SetCullDistances(End, End);
				break;
			}
		}
		Set->SetNumCustomDataFloats(1); // The materials read this delay, so that flags and people do not move together.
		Set->RegisterComponent();
		Set->AddInstances(Place.Value, false);
		for (int32 Index = 0; Index < Place.Value.Num(); ++Index)
		{
			Set->SetCustomDataValue(Index, 0, static_cast<float>(FMath::Frac(Index * 0.6180339887)), Index == Place.Value.Num() - 1);
		}
		if (bChairs)
		{
			ChairSet = Set;
			ChairPlaces = Place.Value;
		}
	}
	SetActorTickEnabled(ChairSet || Rotors.Num() > 0);
	UE_LOG(LogTemp, Display, TEXT("VENUE %d objects, %d kinds, built in %.2f s"), static_cast<int32>(Items.size()), Places.Num(),
		FPlatformTime::Seconds() - BuildStart);
	if (!Missing.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("VENUE models not found in /Game/Venue:%s. Run Scripts/import_venue.py."), *Missing);
	}
}

void ACourseVenue::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ChairSet)
	{
		// A chair goes round the full loop, so it never jumps and the motion blur stays correct.
		LiftMetres = FMath::Fmod(LiftMetres + DeltaSeconds * CourseVenueParts::ChairSpeed, FMath::Max(Chairs.Length(), 1.0));
		MoveChairs();
	}
	RotorTurn = FMath::Fmod(RotorTurn + DeltaSeconds * CourseVenueParts::RotorSpeed, 360.0);
	for (int32 Index = 0; Index < Rotors.Num(); ++Index)
	{
		Rotors[Index]->SetRelativeRotation(RotorRest[Index] * FQuat(FVector::UpVector, FMath::DegreesToRadians(RotorTurn)));
	}
}

void ACourseVenue::MoveChairs()
{
	// All chairs have the same distance, so one number moves the full lift.
	const int32 Number = ChairPlaces.Num();
	const double Space = Chairs.Length() / FMath::Max(Number, 1);
	size_t Hint = 0;
	for (int32 Index = 0; Index < Number; ++Index)
	{
		const VenueLayout::Item Seat = Chairs.Chair(Space * Index + LiftMetres, Hint);
		ChairPlaces[Index] = FTransform(FRotator(0.0, Seat.Yaw, 0.0), FVector(Seat.X, Seat.Y, Seat.Z) * 100.0);
	}
	ChairSet->BatchUpdateInstancesTransforms(0, ChairPlaces, false, true, false);
}
