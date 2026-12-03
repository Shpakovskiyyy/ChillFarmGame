#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimEditorScriptLibrary.generated.h"

class UBlendSpace;
class UBlueprint;


// Editor-only animation calls that Python does not get from the engine, for asset scripts:
//   unreal.AnimEditorScriptLibrary.rebuild_blend_space(blend_space)
//   unreal.AnimEditorScriptLibrary.move_blueprint_logic_to_parent(blueprint, parent_class, renames, drops)
UCLASS()
class UAnimEditorScriptLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// Rebuilds a blend space's lookup grid from its samples. Setting the samples or axes from a script
	// (set_editor_property) does not do it: the blend space then keeps looking up its old grid, which
	// still points at the old sample order, so the wrong animation plays at a given speed.
	UFUNCTION(BlueprintCallable, Category = "Animation|Editor Scripting")
	static bool RebuildBlendSpace(UBlendSpace* InBlendSpace);

	// Hands a Blueprint's own logic to a C++ parent class that now does that work: empties its event graph,
	// renames each listed variable to the parent's property name, reparents it and drops its own copies of
	// those and the listed variables, so every read (property bindings too) reads the parent's property.
	// Then compiles it; false when that fails.
	UFUNCTION(BlueprintCallable, Category = "Animation|Editor Scripting")
	static bool MoveBlueprintLogicToParent(UBlueprint* InBlueprint, UClass* InNewParent, const TMap<FName, FName>& InVariableRenames, const TArray<FName>& InVariablesToDrop);
};
