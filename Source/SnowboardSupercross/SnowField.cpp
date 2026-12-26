#include "SnowField.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "RiderSim.h"

namespace SnowFieldLayout
{
	namespace Slope = RiderSim::Slope;
	namespace Shape = CourseMesh;

	constexpr int32 MaxTiles = 240;     // Older tracks disappear, to limit memory.

	/** Metres to centimetres. */
	FVector ToSnowPoint(const RiderSim::Vec& V)
	{
		return FVector(V.X, V.Y, V.Z) * 100.0;
	}

	/** Alpha is the amount of rock. The snow material reads it. */
	FLinearColor ToSnowColor(const CourseMesh::Color& C)
	{
		return FLinearColor(C.R, C.G, C.B, C.A);
	}

	/** Copies plain points into the arrays that the engine needs. */
	void ToSnowArrays(const CourseMesh::Mesh& From, TArray<FVector>& OutPoints, TArray<FVector>& OutNormals, TArray<FLinearColor>& OutColors)
	{
		const int32 Count = static_cast<int32>(From.Points.size());
		OutPoints.Reserve(Count);
		OutNormals.Reserve(Count);
		OutColors.Reserve(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			OutPoints.Add(ToSnowPoint(From.Points[Index]));
			OutNormals.Add(FVector(From.Normals[Index].X, From.Normals[Index].Y, From.Normals[Index].Z));
			OutColors.Add(ToSnowColor(From.Colors[Index]));
		}
	}
}

using namespace SnowFieldLayout;

ASnowField::ASnowField()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UProceduralMeshComponent* ASnowField::NewMesh()
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->SetupAttachment(GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->RegisterComponent();
	return Mesh;
}

void ASnowField::Build()
{
	// Scripts/mac.sh makes the two materials. Without them, use a plain colour.
	UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const auto Find = [this, Plain](const TCHAR* Path, const FLinearColor& Color) -> UMaterialInterface*
	{
		if (UMaterialInterface* Made = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Made;
		}
		UMaterialInstanceDynamic* Fallback = UMaterialInstanceDynamic::Create(Plain, this);
		Fallback->SetVectorParameterValue(TEXT("Color"), Color);
		return Fallback;
	};
	SnowMaterial = Find(TEXT("/Game/Generated/M_Snow.M_Snow"), FLinearColor(0.78f, 0.82f, 0.88f));
	IceMaterial = Find(TEXT("/Game/Generated/M_Ice.M_Ice"), FLinearColor(0.16f, 0.45f, 0.70f));

	const int32 Count = Shape::BandCount();
	for (int32 Band = 0; Band < Count; ++Band)
	{
		Bands.Add(NewMesh());
		BuildBand(Band);
	}
	BuildFar();
	BuildIce();
}

/** The mountains around the bands. They use the same points at the border, so there is no gap. */
void ASnowField::BuildFar()
{
	const Shape::Mesh Mountains = Shape::MakeFar();
	if (Mountains.Triangles.empty())
	{
		return;
	}
	TArray<FVector> Vertices, Normals;
	TArray<FLinearColor> Colors;
	ToSnowArrays(Mountains, Vertices, Normals, Colors);
	const TArray<int32> Triangles(Mountains.Triangles.data(), static_cast<int32>(Mountains.Triangles.size()));
	UProceduralMeshComponent* Far = NewMesh();
	Far->SetCastShadow(false);
	Far->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, TArray<FVector2D>(), Colors,
		TArray<FProcMeshTangent>(), false);
	Far->SetMaterial(0, SnowMaterial);
}

bool ASnowField::IsOpen(int32 CellX, int32 CellY) const
{
	return Shape::IsDropCell(CellX, CellY)
		|| Tiles.Contains((CellX / Shape::TileCells) * Shape::TilesAcross + CellY / Shape::TileCells);
}

/** Makes the triangles again after a fine tile is added or removed. The points stay the same. */
void ASnowField::UpdateHoles(int32 Band)
{
	const FProcMeshSection* Old = Bands[Band]->GetProcMeshSection(0);
	if (!Old)
	{
		return;
	}
	FProcMeshSection Section = *Old;
	Section.ProcIndexBuffer.Reset();
	const int32 First = Shape::FirstColumn(Band);
	for (int32 I = 0; I < Shape::BandCells; ++I)
	{
		for (int32 J = 0; J < Shape::Across; ++J)
		{
			if (!IsOpen(Band * Shape::BandCells + I, First + J))
			{
				const uint32 A = static_cast<uint32>(I * (Shape::Across + 1) + J);
				const uint32 Down = A + Shape::Across + 1;
				Section.ProcIndexBuffer.Append({A, A + 1, Down, A + 1, Down + 1, Down});
			}
		}
	}
	Bands[Band]->SetProcMeshSection(0, Section);
}

void ASnowField::BuildBand(int32 Band)
{
	const int32 First = Shape::FirstColumn(Band);
	TArray<FVector> Vertices, Normals;
	TArray<FLinearColor> Colors;
	TArray<int32> Triangles;
	ToSnowArrays(Shape::BandPoints(Band), Vertices, Normals, Colors);
	Triangles.Reserve(Shape::BandCells * Shape::Across * 6);
	for (int32 I = 0; I < Shape::BandCells; ++I)
	{
		for (int32 J = 0; J < Shape::Across; ++J)
		{
			if (!IsOpen(Band * Shape::BandCells + I, First + J))
			{
				const int32 A = I * (Shape::Across + 1) + J;
				const int32 Down = A + Shape::Across + 1;
				Triangles.Append({A, A + 1, Down, A + 1, Down + 1, Down});
			}
		}
	}
	Bands[Band]->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, TArray<FVector2D>(), Colors,
		TArray<FProcMeshTangent>(), false);
	Bands[Band]->SetMaterial(0, SnowMaterial);
}

void ASnowField::UpdateTile(FTile& Tile, bool bCreate)
{
	UProceduralMeshComponent* Mesh = Tile.Mesh.Get();
	if (!Mesh)
	{
		return;
	}
	using namespace SnowTrack;
	TArray<FVector> Vertices, Normals;
	TArray<FLinearColor> Colors;
	TArray<int32> Triangles;
	Vertices.Reserve(Points * Points);
	Normals.Reserve(Points * Points);
	Colors.Reserve(Points * Points);
	if (Tile.Heights.IsEmpty())
	{
		for (int32 I = 0; I < Points; ++I)
		{
			for (int32 J = 0; J < Points; ++J)
			{
				const double X = Tile.Data.X0 + I * CellSize, Y = Tile.Data.Y0 + J * CellSize;
				const RiderSim::Vec Base = Shape::ShadeNormal(X, Y);
				Tile.Heights.Add(Shape::TileHeight(Tile.Data.X0, Tile.Data.Y0, I, J));
				Tile.Slopes.Add(FVector2D(Base.X / Base.Z, Base.Y / Base.Z));
				Tile.Tints.Add(ToSnowColor(Shape::ShownColor(X, Y, Base)));
			}
		}
	}
	for (int32 I = 0; I < Points; ++I)
	{
		for (int32 J = 0; J < Points; ++J)
		{
			const double X = Tile.Data.X0 + I * CellSize;
			const double Y = Tile.Data.Y0 + J * CellSize;
			const double Offset = Tile.Data.Offset(I, J);
			const int32 Index = I * Points + J;
			Vertices.Add(FVector(X, Y, Tile.Heights[Index] + Offset) * 100.0);

			// Add the slope of the groove to the slope of the course.
			const int32 I0 = FMath::Max(I - 1, 0), I1 = FMath::Min(I + 1, Cells);
			const int32 J0 = FMath::Max(J - 1, 0), J1 = FMath::Min(J + 1, Cells);
			const double SlopeX = (Tile.Data.Offset(I1, J) - Tile.Data.Offset(I0, J)) / ((I1 - I0) * CellSize);
			const double SlopeY = (Tile.Data.Offset(I, J1) - Tile.Data.Offset(I, J0)) / ((J1 - J0) * CellSize);
			Normals.Add(FVector(Tile.Slopes[Index].X - SlopeX, Tile.Slopes[Index].Y - SlopeY, 1.0).GetSafeNormal());

			// Pressed snow is a little darker and more blue.
			const float Pressed = FMath::Clamp(static_cast<float>(-Offset / 0.16), 0.0f, 1.0f);
			Colors.Add(FMath::Lerp(Tile.Tints[Index], FLinearColor(0.42f, 0.53f, 0.68f, 0.0f), 0.6f * Pressed));

			if (bCreate && I < Cells && J < Cells && !Slope::IsDrop(X + CellSize * 0.5, Y + CellSize * 0.5))
			{
				const int32 Down = Index + Points;
				Triangles.Append({Index, Index + 1, Down, Index + 1, Down + 1, Down});
			}
		}
	}
	if (bCreate)
	{
		Mesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, TArray<FVector2D>(), Colors,
			TArray<FProcMeshTangent>(), false);
		Mesh->SetMaterial(0, SnowMaterial);
	}
	else
	{
		Mesh->UpdateMeshSection_LinearColor(0, Vertices, Normals, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>());
	}
}

void ASnowField::AddTile(int32 Key)
{
	if (TileOrder.Num() >= MaxTiles)
	{
		RemoveOldestTile();
	}
	const int32 TileX = Key / Shape::TilesAcross;
	FTile& Tile = Tiles.Add(Key);
	Tile.Data.X0 = Shape::StartX + TileX * SnowTrack::TileSize;
	Tile.Data.Y0 = Shape::StartY + (Key % Shape::TilesAcross) * SnowTrack::TileSize;
	Tile.Mesh = NewMesh();
	TileOrder.Add(Key);
	UpdateTile(Tile, true);
	UpdateHoles(TileX * Shape::TileCells / Shape::BandCells); // Opens a hole for the fine tile.
}

void ASnowField::RemoveOldestTile()
{
	const int32 Key = TileOrder[0];
	TileOrder.RemoveAt(0);
	if (UProceduralMeshComponent* Mesh = Tiles[Key].Mesh.Get())
	{
		Mesh->DestroyComponent();
	}
	Tiles.Remove(Key);
	UpdateHoles(Key / Shape::TilesAcross * Shape::TileCells / Shape::BandCells);
}

void ASnowField::Press(const FVector2D& From, const FVector2D& To, double HalfWidth, double Depth)
{
	const double Reach = HalfWidth + 0.6;
	const auto ToTile = [](double Value, double Start) { return FMath::FloorToInt32((Value - Start) / SnowTrack::TileSize); };
	const int32 LastX = Bands.Num() * Shape::BandCells / Shape::TileCells - 1;
	const int32 X0 = FMath::Clamp(ToTile(FMath::Min(From.X, To.X) - Reach, Shape::StartX), 0, LastX);
	const int32 X1 = FMath::Clamp(ToTile(FMath::Max(From.X, To.X) + Reach, Shape::StartX), 0, LastX);
	const int32 Y0 = FMath::Clamp(ToTile(FMath::Min(From.Y, To.Y) - Reach, Shape::StartY), 0, Shape::TilesAcross - 1);
	const int32 Y1 = FMath::Clamp(ToTile(FMath::Max(From.Y, To.Y) + Reach, Shape::StartY), 0, Shape::TilesAcross - 1);
	for (int32 X = X0; X <= X1; ++X)
	{
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			const int32 Key = X * Shape::TilesAcross + Y;
			if (!Tiles.Contains(Key))
			{
				AddTile(Key);
			}
			FTile& Tile = Tiles[Key];
			if (Tile.Data.Stamp(From.X, From.Y, To.X, To.Y, HalfWidth, Depth))
			{
				UpdateTile(Tile, false);
			}
		}
	}
}

void ASnowField::BuildIce()
{
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	constexpr int32 Rows = 10;
	constexpr double Undercut = 3.0; // The wall goes back below the lip.

	const std::vector<Slope::Ramp>& Ramps = Slope::Active().Ramps;
	for (int32 Index = 0; Index < static_cast<int32>(Ramps.size()); ++Index)
	{
		const Slope::Ramp& Ramp = Ramps[Index];
		const double LipX = Ramp.Lip();
		const double RampY = Slope::RampY(Ramp);
		const int32 Half = FMath::RoundToInt32(Ramp.HalfWidth + Slope::RampFade);
		const int32 Columns = Half * 2;

		TArray<FVector> Vertices;
		TArray<int32> Triangles;
		for (int32 Row = 0; Row <= Rows; ++Row)
		{
			for (int32 Column = 0; Column <= Columns; ++Column)
			{
				const double Y = RampY - Half + Column;
				const double Down = static_cast<double>(Row) / Rows;
				const double Top = Slope::BaseHeight(LipX, Y) + Ramp.Height * Slope::RampAcross(Ramp, Y);
				const double Bottom = Slope::BaseHeight(LipX - Undercut, Y);
				const bool bEdge = Row == 0 || Row == Rows || Column == 0 || Column == Columns;
				const double Bulge = bEdge ? 0.0 : 1.2 * FMath::PerlinNoise2D(FVector2D(Y * 0.37 + 90.0, Row * 0.6 + Index * 9.0 + 50.0));
				Vertices.Add(FVector(LipX - Undercut * Down + Bulge, Y, FMath::Lerp(Top, Bottom, Down)) * 100.0);
				if (Row < Rows && Column < Columns)
				{
					const int32 A = Row * (Columns + 1) + Column;
					const int32 Below = A + Columns + 1;
					Triangles.Append({Below, A, Below + 1, Below + 1, A, A + 1});
				}
			}
		}
		TArray<FVector> Normals;
		Normals.Init(FVector::ZeroVector, Vertices.Num());
		for (int32 T = 0; T < Triangles.Num(); T += 3)
		{
			const FVector& A = Vertices[Triangles[T]];
			const FVector Face = FVector::CrossProduct(Vertices[Triangles[T + 2]] - A, Vertices[Triangles[T + 1]] - A);
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Normals[Triangles[T + Corner]] += Face;
			}
		}
		for (FVector& Normal : Normals)
		{
			Normal = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		}
		UProceduralMeshComponent* Wall = NewMesh();
		Wall->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, TArray<FVector2D>(), TArray<FLinearColor>(),
			TArray<FProcMeshTangent>(), false);
		Wall->SetMaterial(0, IceMaterial);

		// Snow on the ground below the overhang.
		TArray<FVector> Floor, FloorNormals;
		TArray<FLinearColor> FloorColors;
		TArray<int32> FloorTriangles;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			for (int32 Column = 0; Column <= Columns; ++Column)
			{
				const double X = Side == 0 ? LipX - Undercut - 0.5 : LipX + Slope::DropLength;
				const double Y = RampY - Half + Column;
				Floor.Add(FVector(X, Y, Slope::BaseHeight(X, Y)) * 100.0);
				FloorNormals.Add(FVector(Slope::Active().Grade, 0.0, 1.0).GetSafeNormal());
				FloorColors.Add(ToSnowColor(Shape::ShownColor(X, Y, Slope::Normal(X, Y))));
				if (Side == 0 && Column < Columns)
				{
					const int32 Next = Column + Columns + 1;
					FloorTriangles.Append({Column, Column + 1, Next, Column + 1, Next + 1, Next});
				}
			}
		}
		Wall->CreateMeshSection_LinearColor(1, Floor, FloorTriangles, FloorNormals, TArray<FVector2D>(), FloorColors,
			TArray<FProcMeshTangent>(), false);
		Wall->SetMaterial(1, SnowMaterial);

		// Icicles along the lip. The engine cone is 1 m high and points up.
		FRandomStream Random(Index + 1);
		for (double Y = RampY - Ramp.HalfWidth - 3.0; Y < RampY + Ramp.HalfWidth + 3.0; Y += Random.FRandRange(0.5f, 1.4f))
		{
			const double Length = Random.FRandRange(0.6f, 3.0f);
			const double Width = 0.10 + Length * 0.07;
			const double Top = Slope::BaseHeight(LipX, Y) + Ramp.Height * Slope::RampAcross(Ramp, Y);
			UStaticMeshComponent* Icicle = NewObject<UStaticMeshComponent>(this);
			Icicle->SetupAttachment(GetRootComponent());
			Icicle->SetStaticMesh(Cone);
			Icicle->SetMaterial(0, IceMaterial);
			Icicle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Icicle->SetRelativeLocationAndRotation(FVector(LipX - 0.15, Y, Top - Length * 0.5 - 0.05) * 100.0, FRotator(180.0, 0.0, 0.0));
			Icicle->SetRelativeScale3D(FVector(Width, Width, Length));
			Icicle->RegisterComponent();
		}
	}
}
