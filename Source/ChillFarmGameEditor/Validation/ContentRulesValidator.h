#pragma once

#include "CoreMinimal.h"
#include "EditorValidatorBase.h"
#include "ContentRulesValidator.generated.h"

// The project's content rules (UContentRulesSettings), checked by Data Validation: when an asset is saved,
// from the Content Browser (right click > Validate), and in CI (the "Validate Content" node, -run=DataValidation).
//   - error:   a reference into a folder that isn't in source control, so a clean checkout can't load it;
//   - warning: a data asset with a hard reference to art (UContentRulesSettings::SoftOnlyFromData);
//   - warning: a name without the prefix for its class;
//   - warning: a texture bigger than the budget.
UCLASS()
class UContentRulesValidator : public UEditorValidatorBase
{
	GENERATED_BODY()

protected:
	virtual bool CanValidateAsset_Implementation(const FAssetData& InAssetData, UObject* InObject, FDataValidationContext& InContext) const override;
	virtual EDataValidationResult ValidateLoadedAsset_Implementation(const FAssetData& InAssetData, UObject* InAsset, FDataValidationContext& Context) override;

private:
	bool CheckReferences(const FAssetData& InAssetData, UObject* InAsset);
	void CheckHardArtReferences(const FAssetData& InAssetData, UObject* InAsset);
	void CheckNamePrefix(const FAssetData& InAssetData, UObject* InAsset);
	void CheckTextureSize(UObject* InAsset);
};
