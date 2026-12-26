#include "CourseProps.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CourseMesh.h"
#include "CourseNature.h"
#include "CourseVenue.h"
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

	/** Calls Use(prop, ground point) for each scenery object near the course. */
	template <typename FunctionType>
	void EachProp(FunctionType Use)
	{
		const int32 LastX = FMath::CeilToInt32(Course::Active().Length() / Course::PropCell);
		const int32 LastY = FMath::CeilToInt32((Course::HalfWidth + 60.0) / Course::PropCell);
		for (int32 X = 0; X <= LastX; ++X)
		{
			for (int32 Y = -LastY; Y <= LastY; ++Y)
			{
				const Course::Prop P = Course::GetProp(X, Y);
				if (P.bExists && FMath::Abs(P.Y - Course::Center(P.X)) <= Course::HalfWidth + 6.0)
				{
					Use(P, FVector(P.X, P.Y, Course::Height(P.X, P.Y)));
				}
			}
		}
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

UInstancedStaticMeshComponent* ACourseProps::NewModel(const TCHAR* Name, bool bMany, bool bScan)
{
	const FString Path = bScan ? FString::Printf(TEXT("/Game/Scans/%s.%s"), Name, Name)
		: FString::Printf(TEXT("/Game/Generated/SM_%s.SM_%s"), Name, Name);
	UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Model)
	{
		return nullptr;
	}
	// The hierarchical type selects the detail level for each group of objects.
	UInstancedStaticMeshComponent* Set = bMany
		? static_cast<UInstancedStaticMeshComponent*>(NewObject<UHierarchicalInstancedStaticMeshComponent>(this))
		: NewObject<UInstancedStaticMeshComponent>(this);
	Set->SetupAttachment(GetRootComponent());
	Set->SetStaticMesh(Model); // The model has its own materials.
	Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Set->SetCanEverAffectNavigation(false);
	Set->RegisterComponent();
	return Set;
}

void ACourseProps::Build()
{
	// The venue has better versions. These simple ones stay for a project without the imported models.
	if (!ACourseVenue::HasModel(TEXT("finish_arch")))
	{
		BuildPoles();
		BuildGates();
	}
	if (!ACourseVenue::HasModel(TEXT("rail_metal")))
	{
		BuildRails();
	}
	BuildScenery();
	BuildMountains();
}

void ACourseProps::BuildPoles()
{
	const Course::Course& C = Course::Active();
	UInstancedStaticMeshComponent* EdgeModel = NewModel(TEXT("marker_edge"));
	UInstancedStaticMeshComponent* LipModel = NewModel(TEXT("marker_ramp"));
	UInstancedStaticMeshComponent* Edge = EdgeModel ? EdgeModel : NewSet(TEXT("Cube"), FLinearColor(0.02f, 0.1f, 0.5f));
	UInstancedStaticMeshComponent* Lip = LipModel ? LipModel : NewSet(TEXT("Cube"), FLinearColor(0.8f, 0.1f, 0.02f));
	// Inward: 1 = the course is on the right side of the pole. The flag points to it.
	const auto Pole = [](UInstancedStaticMeshComponent* Set, bool bModel, double X, double Y, double Inward)
	{
		const FVector Foot(X, Y, Course::Height(X, Y));
		if (bModel)
		{
			Place(Set, Foot, FVector::OneVector, FRotator(0.0, Inward > 0.0 ? 0.0 : 180.0, 0.0));
		}
		else
		{
			Place(Set, Foot + FVector(0.0, 0.0, 1.5), FVector(0.2, 0.2, 3.0));
		}
	};

	const double Side = FMath::Max(C.Edge, 33.0);
	for (double X = 0.0; X < C.Finish; X += 60.0)
	{
		if (!Course::NearTunnel(X, -Side, 1.0)) Pole(Edge, EdgeModel != nullptr, X, Course::Center(X) - Side, 1.0);
		if (!Course::NearTunnel(X, Side, 1.0)) Pole(Edge, EdgeModel != nullptr, X, Course::Center(X) + Side, -1.0);
	}
	for (const Course::Ramp& Ramp : C.Ramps)
	{
		// The flags point away from the ramp, so that they are not in the way.
		Pole(Lip, LipModel != nullptr, Ramp.Lip() - 1.0, Course::RampY(Ramp) - Ramp.HalfWidth, -1.0);
		Pole(Lip, LipModel != nullptr, Ramp.Lip() - 1.0, Course::RampY(Ramp) + Ramp.HalfWidth, 1.0);
	}
}

void ACourseProps::BuildGates()
{
	const Course::Course& C = Course::Active();
	constexpr double StartX = 14.0;
	if (UInstancedStaticMeshComponent* Gate = NewModel(TEXT("start_gate")))
	{
		Place(Gate, FVector(StartX, Course::Center(StartX), Course::Height(StartX, Course::Center(StartX))), FVector(1.35));
	}

	const double GateY = Course::Center(C.Finish);
	const FVector Middle(C.Finish, GateY, Course::Height(C.Finish, GateY));
	if (UInstancedStaticMeshComponent* Arch = NewModel(TEXT("finish_arch")))
	{
		Place(Arch, Middle, FVector::OneVector);
		return;
	}
	UInstancedStaticMeshComponent* Goal = NewSet(TEXT("Cube"), FLinearColor(0.02f, 0.5f, 0.05f));
	for (const double Y : {GateY - 32.0, GateY + 32.0})
	{
		Place(Goal, FVector(C.Finish, Y, Course::Height(C.Finish, Y) + 8.0), FVector(0.2, 0.2, 16.0));
	}
	Place(Goal, Middle + FVector(0.0, 0.0, 14.0), FVector(0.6, 64.0, 3.0));
}

void ACourseProps::BuildRails()
{
	// The bar model is 1 m long and has the size of the simple bar in the other directions.
	UInstancedStaticMeshComponent* BarModel = NewModel(TEXT("rail_bar"));
	UInstancedStaticMeshComponent* PostModel = NewModel(TEXT("rail_post"));
	UInstancedStaticMeshComponent* Bars = BarModel ? BarModel : NewSet(TEXT("Cube"), FLinearColor(0.9f, 0.45f, 0.02f));
	UInstancedStaticMeshComponent* Posts = PostModel ? PostModel : NewSet(TEXT("Cube"), FLinearColor(0.08f, 0.08f, 0.10f));
	for (const Course::Rail& Rail : Course::Active().Rails)
	{
		const Course::RailLine Line = Course::GetRail(Rail);
		const FVector A(Line.A.X, Line.A.Y, Line.A.Z - 0.1);
		const FVector B(Line.B.X, Line.B.Y, Line.B.Z - 0.1);
		Place(Bars, (A + B) * 0.5, BarModel ? FVector((B - A).Size(), 1.0, 1.0) : FVector((B - A).Size(), 0.22, 0.16), (B - A).Rotation());
		for (double Along = 0.0; Along <= 1.0; Along += 0.125)
		{
			const FVector Top = FMath::Lerp(A, B, Along);
			const double Bottom = Course::Height(Top.X, Top.Y) - 0.5;
			if (PostModel)
			{
				// The top is at 0 and the feet are at -1 m.
				Place(Posts, Top, FVector(1.0, 1.0, Top.Z - Bottom), FRotator(0.0, (B - A).Rotation().Yaw, 0.0));
				continue;
			}
			Place(Posts, FVector(Top.X, Top.Y, (Top.Z + Bottom) * 0.5), FVector(0.12, 0.12, Top.Z - Bottom));
		}
	}
}

void ACourseProps::BuildScenery()
{
	const Course::Course& C = Course::Active();
	if (C.Props == Course::Scenery::Rocks && ACourseNature::HasCourseRocks())
	{
		return; // ACourseNature puts scanned rocks in the same places.
	}
	if (C.Props == Course::Scenery::None || BuildSceneryModels())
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

	EachProp([=](const Course::Prop& P, const FVector& Ground)
	{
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
	});
}

bool ACourseProps::BuildSceneryModels()
{
	const Course::Scenery Kind = Course::Active().Props;
	const TCHAR* const Trees[] = {TEXT("tree_a"), TEXT("tree_b"), TEXT("tree_c"), TEXT("tree_d")};
	const TCHAR* const Spires[] = {TEXT("ice_a"), TEXT("ice_b"), TEXT("ice_c")};
	const TCHAR* const Rocks[] = {TEXT("rock_a"), TEXT("rock_b"), TEXT("rock_c")};
	const TArrayView<const TCHAR* const> Names = Kind == Course::Scenery::Trees ? MakeArrayView(Trees)
		: Kind == Course::Scenery::IceSpires ? MakeArrayView(Spires) : MakeArrayView(Rocks);
	TArray<UInstancedStaticMeshComponent*> Sets;
	TArray<double> Scales;
	if (Kind == Course::Scenery::Trees)
	{
		// The scanned firs look best near the course. The scales make them about 10 m high at size 1, as our own trees.
		UInstancedStaticMeshComponent* Tall = NewModel(TEXT("fir_tall"), true, true);
		UInstancedStaticMeshComponent* Mid = NewModel(TEXT("fir_mid"), true, true);
		if (Tall)
		{
			Sets.Add(Tall);
			Scales.Add(0.80);
		}
		if (Mid)
		{
			Sets.Add(Mid);
			Scales.Add(1.10);
		}
	}
	const bool bScans = !Sets.IsEmpty();
	for (const TCHAR* Name : Names)
	{
		if (bScans)
		{
			break;
		}
		if (UInstancedStaticMeshComponent* Set = NewModel(Name, true))
		{
			Sets.Add(Set);
			Scales.Add(1.0);
		}
	}
	if (Sets.IsEmpty())
	{
		return false;
	}
	// The models have their hit radius of 0.9 m at size 1, so the scale is the size.
	// The ice stands a little deeper, so that its snow does not stick out on a steep slope.
	const double Deeper = Kind == Course::Scenery::IceSpires ? 0.25 : 0.0;
	EachProp([&Sets, &Scales, Deeper](const Course::Prop& P, const FVector& Ground)
	{
		const int32 Pick = FMath::FloorToInt32(P.Turn * 10.0) % Sets.Num();
		Place(Sets[Pick], Ground - FVector(0.0, 0.0, Deeper * P.Size), FVector(P.Size * Scales[Pick]), FRotator(0.0, P.Turn, 0.0));
	});
	return true;
}

void ACourseProps::BuildMountains()
{
	// SnowField shows the mountains. Only the trees on the slopes outside the course are here.
	const std::vector<CourseMesh::FarTree> Forest = CourseMesh::FarTrees();
	if (Forest.empty()) return;
	// Crossed pictures of a complete tree: 6 or 8 triangles each, less than a cone.
	// First the pictures of the firs that are near the course, so that the forest has one look. The scales are for 10 m.
	TArray<UInstancedStaticMeshComponent*> FarModels;
	TArray<double> FarScales;
	const TPair<const TCHAR*, double> FarFirs[] = {{TEXT("fir_tall_far"), 0.80}, {TEXT("fir_mid_far"), 1.10}};
	for (const TPair<const TCHAR*, double>& Fir : FarFirs)
	{
		if (UInstancedStaticMeshComponent* Set = NewModel(Fir.Key, true, true))
		{
			Set->SetCastShadow(false);
			FarModels.Add(Set);
			FarScales.Add(Fir.Value);
		}
	}
	const bool bFirs = !FarModels.IsEmpty();
	for (const TCHAR* Name : {TEXT("tree_a_lod2"), TEXT("tree_b_lod2"), TEXT("tree_c_lod2")})
	{
		if (bFirs)
		{
			break;
		}
		if (UInstancedStaticMeshComponent* Set = NewModel(Name, true))
		{
			Set->SetCastShadow(false);
			FarModels.Add(Set);
			FarScales.Add(1.0);
		}
	}
	if (!FarModels.IsEmpty())
	{
		int32 Count = 0;
		for (const CourseMesh::FarTree& Tree : Forest)
		{
			// Neighbours get different directions.
			const double Turn = FMath::Fmod(Count * 137.5, 360.0);
			Place(FarModels[Count % FarModels.Num()], FVector(Tree.Foot.X, Tree.Foot.Y, Tree.Foot.Z) - FVector(0.0, 0.0, 0.2),
				FVector(Tree.Size * FarScales[Count % FarScales.Num()]), FRotator(0.0, Turn, 0.0));
			++Count;
		}
		return;
	}
	UInstancedStaticMeshComponent* Trees = NewSet(TEXT("Cone"), FLinearColor(0.03f, 0.09f, 0.06f));
	Trees->SetCastShadow(false);
	for (const CourseMesh::FarTree& Tree : Forest)
	{
		const FVector Foot(Tree.Foot.X, Tree.Foot.Y, Tree.Foot.Z);
		Place(Trees, Foot + FVector(0.0, 0.0, 5.0 * Tree.Size), FVector(4.8, 4.8, 10.0) * Tree.Size);
	}
}
