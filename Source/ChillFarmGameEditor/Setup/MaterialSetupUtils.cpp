#include "MaterialSetupUtils.h"

#include "SkyController.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "FileHelpers.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTruncateLWC.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"

DEFINE_LOG_CATEGORY(LogCFGMaterialSetup);


UMaterialParameterCollection* MaterialSetup::LoadOrCreateCollection(const TCHAR* InPath, TArray<UPackage*>& OutPackages)
{
	if (auto* Existing = LoadObject<UMaterialParameterCollection>(nullptr, InPath, nullptr, LOAD_NoWarn | LOAD_Quiet)) return Existing;

	const FSoftObjectPath Path(InPath);
	UPackage* Package = CreatePackage(*Path.GetLongPackageName());
	auto* Collection = NewObject<UMaterialParameterCollection>(Package, FName(*Path.GetAssetName()), RF_Public | RF_Standalone | RF_Transactional);
	FAssetRegistryModule::AssetCreated(Collection);
	OutPackages.AddUnique(Package);
	UE_LOG(LogCFGMaterialSetup, Display, TEXT("Made %s"), *Path.GetAssetName());
	return Collection;
}

bool MaterialSetup::AddVectors(UMaterialParameterCollection& InCollection, TConstArrayView<FName> InNames)
{
	bool bChanged = false;
	for (const FName Name : InNames)
	{
		if (InCollection.VectorParameters.ContainsByPredicate([Name](const FCollectionVectorParameter& InParameter) { return InParameter.ParameterName == Name; })) continue;

		if (!bChanged) InCollection.PreEditChange(nullptr);
		FCollectionVectorParameter& Parameter = InCollection.VectorParameters.AddDefaulted_GetRef();
		Parameter.ParameterName = Name;
		Parameter.DefaultValue = FLinearColor::Transparent;
		bChanged = true;
		UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: added %s"), *InCollection.GetName(), *Name.ToString());
	}
	if (bChanged) InCollection.PostEditChange();
	return bChanged;
}

bool MaterialSetup::RemoveVectors(UMaterialParameterCollection& InCollection, TConstArrayView<FName> InNames)
{
	const auto Listed = [&InNames](const FCollectionVectorParameter& InParameter) { return InNames.Contains(InParameter.ParameterName); };
	if (!InCollection.VectorParameters.ContainsByPredicate(Listed)) return false;

	InCollection.PreEditChange(nullptr);
	const int32 Removed = InCollection.VectorParameters.RemoveAll(Listed);
	InCollection.PostEditChange();
	UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: removed %d parameter(s)"), *InCollection.GetName(), Removed);
	return true;
}

bool MaterialSetup::KeepReservedLast(UMaterialParameterCollection& InCollection)
{
	TArray<FCollectionVectorParameter>& Vectors = InCollection.VectorParameters;
	if (!Vectors.IsEmpty() && Vectors.Last().ParameterName == CollectionReserved) return false;

	InCollection.PreEditChange(nullptr);
	const int32 Index = Vectors.IndexOfByPredicate([](const FCollectionVectorParameter& InParameter) { return InParameter.ParameterName == CollectionReserved; });
	if (Index != INDEX_NONE)
	{
		// Moved, not remade: its id stays, so nothing that names it changes.
		const FCollectionVectorParameter Reserved = Vectors[Index];
		Vectors.RemoveAt(Index);
		Vectors.Add(Reserved);
	}
	else
	{
		FCollectionVectorParameter& Reserved = Vectors.AddDefaulted_GetRef();
		Reserved.ParameterName = CollectionReserved;
		Reserved.DefaultValue = FLinearColor::Transparent;
	}
	InCollection.PostEditChange();
	UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: %s is last"), *InCollection.GetName(), *CollectionReserved.ToString());
	return true;
}

UMaterialExpressionCollectionParameter* MaterialSetup::AddCollectionParameter(UMaterial& InMaterial, UMaterialParameterCollection& InCollection, FName InName, int32 InX, int32 InY)
{
	auto* Node = CastChecked<UMaterialExpressionCollectionParameter>(
		UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionCollectionParameter::StaticClass(), InX, InY));
	Node->Collection = &InCollection;
	Node->ParameterName = InName;
	Node->ParameterId = InCollection.GetParameterId(InName);
	return Node;
}

void MaterialSetup::AddCustomInput(UMaterialExpressionCustom& InCustom, FName InName, UMaterialExpression& InFrom, int32 InOutputIndex)
{
	FCustomInput& Input = InCustom.Inputs.AddDefaulted_GetRef();
	Input.InputName = InName;
	Input.Input.Connect(InOutputIndex, &InFrom);
}

UMaterialExpression* MaterialSetup::AddWorldPosition(UMaterial& InMaterial, int32 InX, int32 InY)
{
	auto* World = CastChecked<UMaterialExpressionWorldPosition>(UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionWorldPosition::StaticClass(), InX - 300, InY));
	World->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
	// The map is about 1 km across, well inside float precision.
	UMaterialExpression* Truncate = UMaterialEditingLibrary::CreateMaterialExpression(&InMaterial, UMaterialExpressionTruncateLWC::StaticClass(), InX, InY);
	UMaterialEditingLibrary::ConnectMaterialExpressions(World, TEXT(""), Truncate, TEXT(""));
	return Truncate;
}

UMaterialExpressionCustom* MaterialSetup::FindCustom(UMaterial& InMaterial, const TCHAR* InDescription)
{
	for (UMaterialExpression* Expression : InMaterial.GetExpressions())
	{
		auto* Custom = Cast<UMaterialExpressionCustom>(Expression);
		if (Custom && Custom->Desc == InDescription) return Custom;
	}
	return nullptr;
}

bool MaterialSetup::CheckCompiles(UMaterial& InMaterial)
{
	InMaterial.ForceRecompileForRendering();
	FMaterialResource* Resource = InMaterial.GetMaterialResource(GMaxRHIShaderPlatform);
	if (!Resource)
	{
		UE_LOG(LogCFGMaterialSetup, Warning, TEXT("%s: no material resource to check on this platform"), *InMaterial.GetName());
		return true;
	}
	Resource->FinishCompilation();
	for (const FString& Error : Resource->GetCompileErrors())
	{
		UE_LOG(LogCFGMaterialSetup, Error, TEXT("%s: %s"), *InMaterial.GetName(), *Error);
	}
	if (Resource->GetCompileErrors().IsEmpty()) UE_LOG(LogCFGMaterialSetup, Display, TEXT("%s: compiles"), *InMaterial.GetName());
	return Resource->GetCompileErrors().IsEmpty();
}

bool MaterialSetup::SavePackages(TArray<UPackage*>& InPackages)
{
	for (UPackage* Package : InPackages) Package->MarkPackageDirty();
	if (!InPackages.IsEmpty() && !UEditorLoadingAndSavingUtils::SavePackages(InPackages, false))
	{
		UE_LOG(LogCFGMaterialSetup, Error, TEXT("Saving failed. Is the editor open?"));
		return false;
	}
	return true;
}
