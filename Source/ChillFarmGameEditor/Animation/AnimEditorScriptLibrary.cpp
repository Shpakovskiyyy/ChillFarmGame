#include "AnimEditorScriptLibrary.h"

#include "Animation/BlendSpace.h"
#include "Animation/Skeleton.h"
#include "EdGraph/EdGraph.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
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
	for (const auto& Rename : InVariableRenames)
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

bool UAnimEditorScriptLibrary::UseMeshProportions(USkeleton* InSkeleton, FName InPelvisBone)
{
	if (!InSkeleton) return false;

	const int32 Pelvis = InSkeleton->GetReferenceSkeleton().FindBoneIndex(InPelvisBone);
	if (Pelvis == INDEX_NONE) return false;

	InSkeleton->Modify();
	InSkeleton->SetBoneTranslationRetargetingMode(0, EBoneTranslationRetargetingMode::Skeleton, /*bChildrenToo=*/true);
	InSkeleton->SetBoneTranslationRetargetingMode(0, EBoneTranslationRetargetingMode::Animation);
	InSkeleton->SetBoneTranslationRetargetingMode(Pelvis, EBoneTranslationRetargetingMode::AnimationScaled);
	InSkeleton->MarkPackageDirty();
	return true;
}

namespace
{
	// The bone's place in component space in the mesh's reference pose; unset when it has no such bone.
	TOptional<FTransform> RefBoneToComponent(const USkeletalMesh& InMesh, FName InBoneName)
	{
		const auto& Bones = InMesh.GetRefSkeleton();
		const int32 Bone = Bones.FindBoneIndex(InBoneName);
		if (Bone == INDEX_NONE) return {};

		auto BoneToComponent = FTransform::Identity;
		for (int32 Index = Bone; Index != INDEX_NONE; Index = Bones.GetParentIndex(Index))
		{
			BoneToComponent *= Bones.GetRefBonePose()[Index];
		}
		return BoneToComponent;
	}
}

bool UAnimEditorScriptLibrary::CopyMeshSocket(USkeletalMesh* InSource, USkeletalMesh* InTarget, FName InSocketName, FVector InOffset)
{
	if (!InSource || !InTarget) return false;
	const auto* Socket = InSource->FindSocket(InSocketName);
	if (!Socket) return false;

	const auto SourceBone = RefBoneToComponent(*InSource, Socket->BoneName);
	const auto TargetBone = RefBoneToComponent(*InTarget, Socket->BoneName);
	if (!SourceBone || !TargetBone) return false;

	auto Placed = FTransform(Socket->RelativeRotation, Socket->RelativeLocation) * *SourceBone;
	Placed.AddToTranslation(TargetBone->GetLocation() - SourceBone->GetLocation() + InOffset);
	return SetMeshSocket(InTarget, InSocketName, Socket->BoneName, Placed);
}

bool UAnimEditorScriptLibrary::SetMeshSocket(USkeletalMesh* InMesh, FName InSocketName, FName InBoneName, const FTransform& InComponentTransform)
{
	if (!InMesh) return false;

	const auto BoneToComponent = RefBoneToComponent(*InMesh, InBoneName);
	if (!BoneToComponent) return false;
	const auto Local = InComponentTransform.GetRelativeTransform(*BoneToComponent);

	InMesh->Modify();
	auto& Sockets = InMesh->GetMeshOnlySocketList();
	const auto* Found = Sockets.FindByPredicate(
		[InSocketName](const USkeletalMeshSocket* Socket) { return Socket && Socket->SocketName == InSocketName; });
	auto* Socket = Found ? Found->Get() : nullptr;
	if (!Socket)
	{
		Socket = NewObject<USkeletalMeshSocket>(InMesh);
		Socket->SocketName = InSocketName;
		Sockets.Add(Socket);
	}
	Socket->Modify();
	Socket->BoneName = InBoneName;
	Socket->RelativeLocation = Local.GetLocation();
	Socket->RelativeRotation = Local.Rotator();
	Socket->RelativeScale = FVector::OneVector;
	InMesh->MarkPackageDirty();
	return true;
}
