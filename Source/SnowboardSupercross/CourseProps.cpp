#include "CourseProps.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "CourseMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "RiderSim.h"

namespace CoursePropsLayout
{
	namespace Course = RiderSim::Slope;

	/** Units: metres. The engine shapes are 1 m and have their centre in the middle. */
	void Place(UInstancedStaticMeshComponent* Set, const FVector& Metres, const FVector& Scale, const FRotator& Turn = FRotator::ZeroRotator)
	{
		Set->AddInstance(FTransform(Turn, Metres * 100.0, Scale), false);
	}
}

using namespace CoursePropsLayout;

ACourseProps::ACourseProps()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UInstancedStaticMeshComponent* ACourseProps::NewSet(const TCHAR* Shape, const FLinearColor& Color, UMaterialInterface* Material)
{
	UInstancedStaticMeshComponent* Set = NewObject<UInstancedStaticMeshComponent>(this);
	Set->SetupAttachment(GetRootComponent());
	Set->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)));
	Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Set->SetCanEverAffectNavigation(false);
	if (!Material)
	{
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/M_Block.M_Block"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Parent)
		{
			Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		}
		UMaterialInstanceDynamic* Tinted = UMaterialInstanceDynamic::Create(Parent, this);
		Tinted->SetVectorParameterValue(TEXT("Color"), Color);
		Material = Tinted;
	}
	Set->SetMaterial(0, Material);
	Set->RegisterComponent();
	return Set;
}

void ACourseProps::Build()
{
	BuildPoles();
	BuildRails();
	BuildScenery();
	BuildMountains();
}

void ACourseProps::BuildPoles()
{
	const Course::Course& C = Course::Active();
	UInstancedStaticMeshComponent* Edge = NewSet(TEXT("Cube"), FLinearColor(0.02f, 0.1f, 0.5f));
	UInstancedStaticMeshComponent* Lip = NewSet(TEXT("Cube"), FLinearColor(0.8f, 0.1f, 0.02f));
	UInstancedStaticMeshComponent* Goal = NewSet(TEXT("Cube"), FLinearColor(0.02f, 0.5f, 0.05f));
	const auto Pole = [](UInstancedStaticMeshComponent* Set, double X, double Y, double Tall)
	{
		Place(Set, FVector(X, Y, Course::Height(X, Y) + Tall * 0.5), FVector(0.2, 0.2, Tall));
	};

	const double Side = FMath::Max(C.Edge, 33.0);
	for (double X = 0.0; X < C.Finish; X += 60.0)
	{
		Pole(Edge, X, Course::Center(X) - Side, 3.0);
		Pole(Edge, X, Course::Center(X) + Side, 3.0);
	}
	for (const Course::Ramp& Ramp : C.Ramps)
	{
		Pole(Lip, Ramp.Lip() - 1.0, Course::RampY(Ramp) - Ramp.HalfWidth, 3.0);
		Pole(Lip, Ramp.Lip() - 1.0, Course::RampY(Ramp) + Ramp.HalfWidth, 3.0);
	}

	// The finish gate.
	const double GateY = Course::Center(C.Finish);
	const double Ground = Course::Height(C.Finish, GateY);
	Pole(Goal, C.Finish, GateY - 32.0, 16.0);
	Pole(Goal, C.Finish, GateY + 32.0, 16.0);
	Place(Goal, FVector(C.Finish, GateY, Ground + 14.0), FVector(0.6, 64.0, 3.0));
}

void ACourseProps::BuildRails()
{
	UInstancedStaticMeshComponent* Bars = NewSet(TEXT("Cube"), FLinearColor(0.9f, 0.45f, 0.02f));
	UInstancedStaticMeshComponent* Posts = NewSet(TEXT("Cube"), FLinearColor(0.08f, 0.08f, 0.10f));
	for (const Course::Rail& Rail : Course::Active().Rails)
	{
		const Course::RailLine Line = Course::GetRail(Rail);
		const FVector A(Line.A.X, Line.A.Y, Line.A.Z - 0.1);
		const FVector B(Line.B.X, Line.B.Y, Line.B.Z - 0.1);
		Place(Bars, (A + B) * 0.5, FVector((B - A).Size(), 0.22, 0.16), (B - A).Rotation());
		for (double Along = 0.0; Along <= 1.0; Along += 0.125)
		{
			const FVector Top = FMath::Lerp(A, B, Along);
			const double Bottom = Course::Height(Top.X, Top.Y) - 0.5;
			Place(Posts, FVector(Top.X, Top.Y, (Top.Z + Bottom) * 0.5), FVector(0.12, 0.12, Top.Z - Bottom));
		}
	}
}

void ACourseProps::BuildScenery()
{
	const Course::Course& C = Course::Active();
	if (C.Props == Course::Scenery::None)
	{
		return;
	}
	const bool bTrees = C.Props == Course::Scenery::Trees;
	const bool bIce = C.Props == Course::Scenery::IceSpires;
	UInstancedStaticMeshComponent* Trunks = nullptr;
	UInstancedStaticMeshComponent* Main = nullptr;
	UInstancedStaticMeshComponent* Snowy = NewSet(bTrees || bIce ? TEXT("Cone") : TEXT("Sphere"), FLinearColor(0.80f, 0.84f, 0.90f));
	if (bTrees)
	{
		Trunks = NewSet(TEXT("Cylinder"), FLinearColor(0.10f, 0.05f, 0.03f));
		Main = NewSet(TEXT("Cone"), FLinearColor(0.02f, 0.09f, 0.05f));
	}
	else if (bIce)
	{
		Main = NewSet(TEXT("Cone"), FLinearColor(0.16f, 0.45f, 0.70f),
			LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Generated/M_Ice.M_Ice"), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	else
	{
		Main = NewSet(TEXT("Sphere"), FLinearColor(0.13f, 0.12f, 0.12f));
	}

	const int32 LastX = FMath::CeilToInt32(C.Length() / Course::PropCell);
	const int32 LastY = FMath::CeilToInt32((Course::HalfWidth + 60.0) / Course::PropCell);
	for (int32 X = 0; X <= LastX; ++X)
	{
		for (int32 Y = -LastY; Y <= LastY; ++Y)
		{
			const Course::Prop P = Course::GetProp(X, Y);
			if (!P.bExists || FMath::Abs(P.Y - Course::Center(P.X)) > Course::HalfWidth + 6.0)
			{
				continue;
			}
			const FVector Ground(P.X, P.Y, Course::Height(P.X, P.Y));
			const FRotator Turn(0.0, P.Turn, 0.0);
			const double S = P.Size;
			if (bTrees)
			{
				Place(Trunks, Ground + FVector(0.0, 0.0, 1.0 * S), FVector(0.4, 0.4, 3.0) * S);
				Place(Main, Ground + FVector(0.0, 0.0, 4.5 * S), FVector(4.2, 4.2, 6.0) * S, Turn);
				Place(Main, Ground + FVector(0.0, 0.0, 7.5 * S), FVector(3.0, 3.0, 5.0) * S, Turn);
				Place(Snowy, Ground + FVector(0.0, 0.0, 9.4 * S), FVector(1.5, 1.5, 2.0) * S, Turn);
			}
			else if (bIce)
			{
				const FRotator Lean(FMath::Sin(P.Turn) * 8.0, P.Turn, 0.0);
				Place(Main, Ground + FVector(0.0, 0.0, 4.0 * S), FVector(2.2, 1.8, 10.0) * S, Lean);
				Place(Snowy, Ground + FVector(0.0, 0.0, 0.3 * S), FVector(4.0, 4.0, 1.6) * S, Turn);
			}
			else
			{
				Place(Main, Ground + FVector(0.0, 0.0, 0.8 * S), FVector(3.4, 2.6, 3.2) * S, Turn);
				Place(Snowy, Ground + FVector(0.0, 0.0, 1.5 * S), FVector(2.8, 2.1, 2.2) * S, Turn);
			}
		}
	}
}

void ACourseProps::BuildMountains()
{
	const Course::Course& C = Course::Active();
	if (C.Land)
	{
		// SnowField shows the mountains. Only the trees on the slopes outside the course are here.
		const std::vector<CourseMesh::FarTree> Forest = CourseMesh::FarTrees();
		if (!Forest.empty())
		{
			UInstancedStaticMeshComponent* Trees = NewSet(TEXT("Cone"), FLinearColor(0.03f, 0.09f, 0.06f));
			Trees->SetCastShadow(false);
			for (const CourseMesh::FarTree& Tree : Forest)
			{
				const FVector Foot(Tree.Foot.X, Tree.Foot.Y, Tree.Foot.Z);
				Place(Trees, Foot + FVector(0.0, 0.0, 5.0 * Tree.Size), FVector(4.8, 4.8, 10.0) * Tree.Size);
			}
		}
		return;
	}
	UInstancedStaticMeshComponent* Rock = NewSet(TEXT("Cone"), FLinearColor(0.22f, 0.26f, 0.34f));
	UInstancedStaticMeshComponent* Snow = NewSet(TEXT("Cone"), FLinearColor(0.75f, 0.81f, 0.90f));
	Rock->SetCastShadow(false);
	Snow->SetCastShadow(false);
	FRandomStream Random(17 + Course::Selected());
	for (double X = -600.0; X < C.Length() + 3500.0; X += 330.0)
	{
		for (const double Side : {-1.0, 1.0})
		{
			const double Tall = Random.FRandRange(700.0f, 1300.0f);
			const double Wide = Tall * Random.FRandRange(1.3f, 1.8f);
			// The foot of a cone never reaches the course.
			const double Y = Side * (Wide * 0.5 + Random.FRandRange(260.0f, 900.0f));
			const double Foot = -C.Grade * FMath::Min(X, C.Length()) - 250.0;
			const FRotator Turn(0.0, Random.FRandRange(0.0f, 360.0f), 0.0);
			Place(Rock, FVector(X, Y, Foot + Tall * 0.5), FVector(Wide, Wide * 0.9, Tall), Turn);
			// The same shape at the top, a little wider.
			constexpr double Part = 0.45;
			Place(Snow, FVector(X, Y, Foot + Tall * (1.0 - Part * 0.5) + 6.0), FVector(Wide * 1.04, Wide * 0.94, Tall) * Part, Turn);
		}
	}
}
