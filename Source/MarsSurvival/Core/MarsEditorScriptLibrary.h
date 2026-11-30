#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "MarsEditorScriptLibrary.generated.h"

class UMaterial;
class UMaterialExpression;

/**
 * Editor scripting helpers used by Content/Python/setup_mars_project.py for things the stock
 * Python API does not expose (MP_WorldPositionOffset is hidden from Python in UE 5.3).
 */
UCLASS()
class MARSSURVIVAL_API UMarsEditorScriptLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Wires an expression's first output into the material's World Position Offset input. Editor only. */
	UFUNCTION(BlueprintCallable, Category = "Mars|Editor")
	static bool ConnectWorldPositionOffset(UMaterial* Material, UMaterialExpression* Expression);

	/**
	 * Creates (or rebuilds) the bevelled prop primitives SM_BevelCube and SM_BevelCylinder in /Game/MarsSurvival/Meshes:
	 * drop-in replacements for the engine's Cube and Cylinder (same 100 cm size, centred pivot, same UV layout)
	 * with chamfered edges that catch the light. Every prop part built by AMarsPropBuilder uses them. Editor only.
	 */
	UFUNCTION(BlueprintCallable, Category = "Mars|Editor")
	static bool BuildBevelShapes();
};
