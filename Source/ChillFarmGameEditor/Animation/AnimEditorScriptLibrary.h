#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AnimEditorScriptLibrary.generated.h"

class UBlendSpace;
class UBlueprint;
class USkeletalMesh;
class USkeleton;


// Editor-only animation calls that Python does not get from the engine, for asset scripts:
//   unreal.AnimEditorScriptLibrary.rebuild_blend_space(blend_space)
//   unreal.AnimEditorScriptLibrary.move_blueprint_logic_to_parent(blueprint, parent_class, renames, drops)
//   unreal.AnimEditorScriptLibrary.use_mesh_proportions(skeleton, 'pelvis')
//   unreal.AnimEditorScriptLibrary.set_mesh_socket(mesh, socket_name, bone_name, component_transform)
//   unreal.AnimEditorScriptLibrary.copy_mesh_socket(source_mesh, target_mesh, socket_name, component_offset)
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

	// Lets meshes with different proportions share one skeleton's animations: bone translations come from
	// each mesh's own reference pose, the pelvis keeps the animated translation scaled to the mesh's height,
	// and the root keeps it as authored.
	UFUNCTION(BlueprintCallable, Category = "Animation|Editor Scripting")
	static bool UseMeshProportions(USkeleton* InSkeleton, FName InPelvisBone);

	// Adds, or moves, a socket on this mesh only (other meshes of the skeleton do not get it). The transform is
	// given in the mesh's component space at the reference pose; it is stored relative to the bone.
	UFUNCTION(BlueprintCallable, Category = "Animation|Editor Scripting")
	static bool SetMeshSocket(USkeletalMesh* InMesh, FName InSocketName, FName InBoneName, const FTransform& InComponentTransform);

	// Gives the target mesh the source mesh's socket: on the same bone, turned the same way and as far from the
	// bone, plus the offset (component space, reference pose).
	UFUNCTION(BlueprintCallable, Category = "Animation|Editor Scripting")
	static bool CopyMeshSocket(USkeletalMesh* InSource, USkeletalMesh* InTarget, FName InSocketName, FVector InOffset);
};
