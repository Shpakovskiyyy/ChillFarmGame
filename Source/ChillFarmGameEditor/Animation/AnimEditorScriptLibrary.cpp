#include "AnimEditorScriptLibrary.h"

#include "Animation/BlendSpace.h"
#include "EdGraph/EdGraph.h"
#include "Engine/Blueprint.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"


bool UAnimEditorScriptLibrary::RebuildBlendSpace(UBlendSpace* InBlendSpace)
{
	if (!InBlendSpace) return false;

	InBlendSpace->Modify();
	InBlendSpace->ValidateSampleData();
	InBlendSpace->ResampleData();
	InBlendSpace->MarkPackageDirty();
	return true;
}

bool UAnimEditorScriptLibrary::MoveBlueprintLogicToParent(UBlueprint* InBlueprint, UClass* InNewParent, const TMap<FName, FName>& InVariableRenames, const TArray<FName>& InVariablesToDrop)
{
	if (!InBlueprint || !InNewParent) return false;

	InBlueprint->Modify();
	for (UEdGraph* Graph : InBlueprint->UbergraphPages)
	{
		const TArray<UEdGraphNode*> Nodes = Graph->Nodes;
		for (UEdGraphNode* Node : Nodes) FBlueprintEditorUtils::RemoveNode(InBlueprint, Node, /*bDontRecompile=*/true);
	}

	// Renamed while the Blueprint still has the variables: that updates every read, property bindings included.
	TSet<FName> Drop(InVariablesToDrop);
	for (const TPair<FName, FName>& Rename : InVariableRenames)
	{
		if (Rename.Key != Rename.Value) FBlueprintEditorUtils::RenameMemberVariable(InBlueprint, Rename.Key, Rename.Value);
		Drop.Add(Rename.Value);
	}

	InBlueprint->ParentClass = InNewParent;
	// Not RemoveMemberVariable: it also deletes the nodes reading the variable, which now read the parent's.
	InBlueprint->NewVariables.RemoveAll([&Drop](const FBPVariableDescription& Variable) { return Drop.Contains(Variable.VarName); });

	FBlueprintEditorUtils::RefreshAllNodes(InBlueprint);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(InBlueprint);
	FKismetEditorUtilities::CompileBlueprint(InBlueprint);
	return InBlueprint->Status != BS_Error;
}
