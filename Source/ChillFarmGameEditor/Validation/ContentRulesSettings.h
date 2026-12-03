#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ContentRulesSettings.generated.h"

// Rules UContentRulesValidator checks on the project's own content. Project Settings > Editor > Content Rules;
// saved to DefaultEditor.ini so CI uses the same rules as the editor.
UCLASS(Config = Editor, DefaultConfig, meta = (DisplayName = "Content Rules"))
class UContentRulesSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UContentRulesSettings();

	virtual FName GetCategoryName() const override { return TEXT("Editor"); }

	// Only assets under these package paths are checked. Marketplace and template content is left alone.
	UPROPERTY(Config, EditAnywhere, Category = "Scope")
	TArray<FString> CheckedRoots;

	// Folders that are not in source control (git-ignored marketplace packs, StarterContent).
	// A checked asset that references anything in them fails: on a clean checkout, and in CI, the reference is missing.
	UPROPERTY(Config, EditAnywhere, Category = "References")
	TArray<FString> ForbiddenReferenceRoots;

	// Art classes a data asset should only reference softly (TSoftObjectPtr), by asset class name.
	// A data asset with a hard reference to one of these is a warning: loading the data would load the art.
	// See Architecture.md, D41.
	UPROPERTY(Config, EditAnywhere, Category = "References")
	TArray<FName> SoftOnlyFromData;

	// Expected name prefix per asset class, by native class name. The asset's own class is looked up first,
	// then its parents, so AnimBlueprint wins over Blueprint and CropType falls through to DataAsset.
	// Several accepted prefixes can be given with "|", e.g. "A_|MM_". A missing prefix is a warning.
	UPROPERTY(Config, EditAnywhere, Category = "Naming")
	TMap<FName, FString> NamePrefixes;

	// Largest texture side the game should ship, after the texture's own Max Texture Size. Bigger is a warning.
	UPROPERTY(Config, EditAnywhere, Category = "Budgets", meta = (ClampMin = 64))
	int32 MaxTextureSize = 2048;
};
