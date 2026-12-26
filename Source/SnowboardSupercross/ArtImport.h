#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ArtImport.generated.h"

class UStaticMesh;

/** Editor help for Scripts/import_*.py. The engine's own call for detail levels does not work in a commandlet. */
UCLASS()
class UArtImport : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Makes Far the detail level Lod (1 or more) of Near. Near uses it below ScreenSize (part of the screen height).
	 * Add the levels in order. Give both meshes their materials first: Far keeps its own.
	 * Returns false and writes a warning if it fails. Always false in the packaged game.
	 */
	UFUNCTION(BlueprintCallable, Category = "Art import")
	static bool SetFarMesh(UStaticMesh* Near, UStaticMesh* Far, float ScreenSize, int32 Lod);
};
