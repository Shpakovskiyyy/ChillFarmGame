#include "ContentRulesValidator.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "ContentRulesSettings.h"
#include "Engine/DataAsset.h"
#include "Engine/Level.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "ContentRulesValidator"

namespace ContentRules
{
	bool StartsWithAny(const FString& InPath, const TArray<FString>& InRoots)
	{
		for (const auto& Root : InRoots) if (InPath.StartsWith(Root)) return true;
		return false;
	}

	// "A_|MM_" -> { "A_", "MM_" }
	TArray<FString> SplitPrefixes(const FString& InPrefixes)
	{
		TArray<FString> Prefixes;
		InPrefixes.ParseIntoArray(Prefixes, TEXT("|"));
		return Prefixes;
	}
}

bool UContentRulesValidator::CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const
{
	if (!InObject) return false;
	return ContentRules::StartsWithAny(InAssetData.PackageName.ToString(), GetDefault<UContentRulesSettings>()->CheckedRoots);
}

EDataValidationResult UContentRulesValidator::ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context)
{
	const auto bReferencesOk = CheckReferences(InAssetData, InAsset);
	CheckHardArtReferences(InAssetData, InAsset);
	CheckNamePrefix(InAssetData, InAsset);
	CheckTextureSize(InAsset);

	if (!bReferencesOk) return EDataValidationResult::Invalid;

	AssetPasses(InAsset);
	return EDataValidationResult::Valid;
}

bool UContentRulesValidator::CheckReferences(const FAssetData& InAssetData, UObject* InAsset)
{
	const auto& Forbidden = GetDefault<UContentRulesSettings>()->ForbiddenReferenceRoots;
	if (Forbidden.IsEmpty()) return true;

	auto& AssetRegistry = IAssetRegistry::GetChecked();

	// The asset's own package, and for a World Partition map every external actor package: the actors
	// placed in the map live there, not in the .umap, and Data Validation doesn't check them on their own.
	TArray<FName> Packages = { InAssetData.PackageName };
	if (InAsset->IsA<UWorld>())
	{
		FARFilter Filter;
		Filter.PackagePaths.Add(*ULevel::GetExternalActorsPath(InAssetData.PackageName.ToString()));
		Filter.bRecursivePaths = true;
		Filter.bIncludeOnlyOnDiskAssets = true;
		TArray<FAssetData> ExternalActors;
		AssetRegistry.GetAssets(Filter, ExternalActors);
		for (const auto& Actor : ExternalActors) Packages.AddUnique(Actor.PackageName);
	}

	auto bOk = true;
	for (const auto& Package : Packages)
	{
		// Hard and soft package references both count: a soft one is just as missing on a clean checkout,
		// it only fails later (at load time in game) instead of when the asset opens.
		TArray<FName> Dependencies;
		AssetRegistry.GetDependencies(Package, Dependencies, UE::AssetRegistry::EDependencyCategory::Package);

		for (const auto& Dependency : Dependencies)
		{
			const auto DependencyPath = Dependency.ToString();
			if (!ContentRules::StartsWithAny(DependencyPath, Forbidden)) continue;

			const auto Where = Package == InAssetData.PackageName
				? FText::GetEmpty()
				: FText::Format(LOCTEXT("FromExternalActor", " (from actor package {0})"), FText::FromName(Package));
			AssetFails(InAsset, FText::Format(
				LOCTEXT("ForbiddenReference", "References {0}{1}, which is outside source control (Project Settings > Content Rules > Forbidden Reference Roots). Migrate the asset into /Game/ChillFarmGame or remove the reference"),
				FText::FromString(DependencyPath), Where));
			bOk = false;
		}
	}
	return bOk;
}

void UContentRulesValidator::CheckHardArtReferences(const FAssetData& InAssetData, UObject* InAsset)
{
	const auto& SoftOnly = GetDefault<UContentRulesSettings>()->SoftOnlyFromData;
	if (SoftOnly.IsEmpty() || !InAsset->IsA<UDataAsset>()) return;

	auto& AssetRegistry = IAssetRegistry::GetChecked();
	TArray<FName> Dependencies;
	AssetRegistry.GetDependencies(InAssetData.PackageName, Dependencies, UE::AssetRegistry::EDependencyCategory::Package, UE::AssetRegistry::EDependencyQuery::Hard);

	for (const auto& Dependency : Dependencies)
	{
		TArray<FAssetData> Assets;
		AssetRegistry.GetAssetsByPackageName(Dependency, Assets, /*bIncludeOnlyOnDiskAssets*/ true);
		for (const auto& Asset : Assets)
		{
			if (!SoftOnly.Contains(Asset.AssetClassPath.GetAssetName())) continue;
			AssetWarning(InAsset, FText::Format(
				LOCTEXT("HardArtReference", "Has a hard reference to {0} {1}: loading this data loads it too. Make the property a TSoftObjectPtr and load it ahead of use (Architecture.md, D41)"),
				FText::FromName(Asset.AssetClassPath.GetAssetName()), FText::FromName(Asset.PackageName)));
		}
	}
}

void UContentRulesValidator::CheckNamePrefix(const FAssetData& InAssetData, UObject* InAsset)
{
	const auto& NamePrefixes = GetDefault<UContentRulesSettings>()->NamePrefixes;

	// Walk up from the most derived class so AnimBlueprint is matched before Blueprint,
	// and a UCropType data asset falls through to DataAsset. (A Blueprint asset's class is UBlueprint or a
	// subclass, so BP_ / ABP_ / WBP_ come from the asset type, not from the class it generates.)
	const FString* Prefixes = nullptr;
	for (const auto* Class = InAsset->GetClass(); Class && !Prefixes; Class = Class->GetSuperClass())
	{
		Prefixes = NamePrefixes.Find(Class->GetFName());
	}
	if (!Prefixes) return;

	const auto AssetName = InAssetData.AssetName.ToString();
	const auto Accepted = ContentRules::SplitPrefixes(*Prefixes);
	for (const auto& Prefix : Accepted) if (AssetName.StartsWith(Prefix, ESearchCase::CaseSensitive)) return;

	AssetWarning(InAsset, FText::Format(
		LOCTEXT("MissingPrefix", "{0} names should start with {1}"),
		FText::FromString(InAsset->GetClass()->GetName()),
		FText::FromString(FString::Join(Accepted, TEXT(" or ")))));
}

void UContentRulesValidator::CheckTextureSize(UObject* InAsset)
{
	const auto* Texture = Cast<UTexture2D>(InAsset);
	if (!Texture) return;

	const int32 Budget = GetDefault<UContentRulesSettings>()->MaxTextureSize;
	int32 Size = FMath::Max(Texture->Source.GetSizeX(), Texture->Source.GetSizeY());
	// The texture's own Max Texture Size caps what gets cooked, so a 4K source capped to 2K is fine.
	if (Texture->MaxTextureSize > 0) Size = FMath::Min(Size, Texture->MaxTextureSize);
	if (Size <= Budget) return;

	AssetWarning(InAsset, FText::Format(
		LOCTEXT("TextureTooBig", "Texture is {0}px on its long side, over the {1}px budget. Set Max Texture Size or resize the source"),
		FText::AsNumber(Size), FText::AsNumber(Budget)));
}

#undef LOCTEXT_NAMESPACE
