#include "ArtImport.h"

#include "Engine/StaticMesh.h"

#if WITH_EDITOR
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "UObject/UnrealType.h"

namespace ArtImportDetail
{
	/** The slot of Near with this name and material. Adds a slot if there is none. */
	int32 FindOrAddSlot(UStaticMesh* Near, const FStaticMaterial& Wanted)
	{
		TArray<FStaticMaterial>& Slots = Near->GetStaticMaterials();
		bool bNameUsed = false;
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index].ImportedMaterialSlotName == Wanted.ImportedMaterialSlotName)
			{
				if (Slots[Index].MaterialInterface == Wanted.MaterialInterface)
				{
					return Index;
				}
				bNameUsed = true;
			}
		}
		FStaticMaterial Added = Wanted;
		if (bNameUsed)
		{
			// The build finds a slot by its name, so each name must be there only once.
			const FName Unique(*FString::Printf(TEXT("%s_Far%d"), *Wanted.ImportedMaterialSlotName.ToString(), Slots.Num()));
			Added.MaterialSlotName = Unique;
			Added.ImportedMaterialSlotName = Unique;
		}
		return Slots.Add(Added);
	}

	/** Returns the problem, or null if all is good. */
	const TCHAR* AddLevel(UStaticMesh* Near, UStaticMesh* Far, float ScreenSize, int32 Lod)
	{
		if (!Near || !Far || Near == Far)
		{
			return TEXT("two different meshes are necessary");
		}
		if (Lod < 1 || Lod > Near->GetNumSourceModels() || Lod >= 8)
		{
			return TEXT("the level before this one is missing");
		}
		const FMeshDescription* Source = Far->GetMeshDescription(0);
		const FStaticMeshRenderData* FarData = Far->GetRenderData();
		if (!Source || !FarData || FarData->LODResources.Num() < 1)
		{
			return TEXT("the far mesh has no source data");
		}

		// The slot in Near for each slot of Far that its sections use.
		const TArray<FStaticMaterial> FarSlots = Far->GetStaticMaterials();
		TArray<int32> SectionSlots;
		TMap<FName, FName> NewNames;
		Near->Modify();
		for (int32 Section = 0; Section < FarData->LODResources[0].Sections.Num(); ++Section)
		{
			const int32 FarSlot = FarData->LODResources[0].Sections[Section].MaterialIndex;
			if (!FarSlots.IsValidIndex(FarSlot))
			{
				return TEXT("a section of the far mesh has no material slot");
			}
			const int32 Slot = FindOrAddSlot(Near, FarSlots[FarSlot]);
			SectionSlots.Add(Slot);
			NewNames.Add(FarSlots[FarSlot].ImportedMaterialSlotName, Near->GetStaticMaterials()[Slot].ImportedMaterialSlotName);
		}
		if (SectionSlots.IsEmpty())
		{
			return TEXT("the far mesh is empty");
		}

		FMeshDescription Copy = *Source;
		FStaticMeshAttributes Attributes(Copy);
		TPolygonGroupAttributesRef<FName> GroupNames = Attributes.GetPolygonGroupMaterialSlotNames();
		for (const FPolygonGroupID Group : Copy.PolygonGroups().GetElementIDs())
		{
			if (const FName* NewName = NewNames.Find(GroupNames[Group]))
			{
				GroupNames[Group] = *NewName;
			}
		}

		if (Near->GetNumSourceModels() <= Lod)
		{
			Near->SetNumSourceModels(Lod + 1);
		}
		// By name: this setting had other access in some engine versions.
		if (const FBoolProperty* AutoSize = FindFProperty<FBoolProperty>(UStaticMesh::StaticClass(), TEXT("bAutoComputeLODScreenSize")))
		{
			AutoSize->SetPropertyValue_InContainer(Near, false);
		}
		if (Lod == 1)
		{
			Near->GetSourceModel(0).ScreenSize.Default = 1.0f;
		}
		FStaticMeshSourceModel& Level = Near->GetSourceModel(Lod);
		Level.BuildSettings = Far->GetSourceModel(0).BuildSettings;
		Level.ReductionSettings.PercentTriangles = 1.0f;
		Level.ReductionSettings.PercentVertices = 1.0f;
		Level.ReductionSettings.MaxDeviation = 0.0f;
		Level.ReductionSettings.BaseLODModel = Lod; // Its own data, not a simplified level 0.
		Level.ScreenSize.Default = ScreenSize;
		if (!Near->CreateMeshDescription(Lod, MoveTemp(Copy)))
		{
			return TEXT("the source data was not copied");
		}
		Near->CommitMeshDescription(Lod);
		for (int32 Section = 0; Section < SectionSlots.Num(); ++Section)
		{
			Near->GetSectionInfoMap().Set(Lod, Section, FMeshSectionInfo(SectionSlots[Section]));
		}
		Near->Build(true);
		Near->MarkPackageDirty();

		// Examine the result, because the build does not report all problems.
		const FStaticMeshRenderData* Data = Near->GetRenderData();
		if (!Data || !Data->LODResources.IsValidIndex(Lod))
		{
			return TEXT("the build did not make the level");
		}
		const FStaticMeshLODResources& Built = Data->LODResources[Lod];
		const int32 Need = FarData->LODResources[0].GetNumTriangles();
		if (Built.GetNumTriangles() * 2 < Need || Built.GetNumTriangles() > Need * 2 || Built.Sections.Num() != SectionSlots.Num())
		{
			return TEXT("the built level is not the same as the far mesh");
		}
		for (int32 Section = 0; Section < SectionSlots.Num(); ++Section)
		{
			if (Built.Sections[Section].MaterialIndex != SectionSlots[Section])
			{
				return TEXT("a section of the built level has the wrong material");
			}
		}
		return nullptr;
	}
}
#endif

bool UArtImport::SetFarMesh(UStaticMesh* Near, UStaticMesh* Far, float ScreenSize, int32 Lod)
{
#if WITH_EDITOR
	const TCHAR* Problem = ArtImportDetail::AddLevel(Near, Far, ScreenSize, Lod);
	if (Problem)
	{
		UE_LOG(LogTemp, Warning, TEXT("ART IMPORT: level %d of %s failed: %s"), Lod, *GetNameSafe(Near), Problem);
	}
	return Problem == nullptr;
#else
	return false;
#endif
}
