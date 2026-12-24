#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CropVisuals.generated.h"

class UCropSubsystem;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UStaticMesh;
struct FCropStage;


// Draws the crops of a UCropSubsystem: one instanced component per stage look (mesh and material).
//
// Holds no crop data. It rebuilds every instance whenever a crop changes, which is cheap for the
// hundreds of crops a farm has; per-instance updates can come later if fields get much bigger.
UCLASS(NotPlaceable, Transient)
class CHILLFARMGAME_API ACropVisuals : public AActor
{
	GENERATED_BODY()

public:
	ACropVisuals();

	void Bind(UCropSubsystem& InCrops);

	// Rebuilds every instance from the bound subsystem.
	void RebuildAll();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleCropsChanged(TConstArrayView<FIntPoint> InTiles);

	// Loads a stage's or giant crop's own model the first time. nullptr when it has none or it was not imported.
	UStaticMesh* FindModel(const TSoftObjectPtr<UStaticMesh>& InModel);

	UMaterialInterface* GetMaterial(const FCropStage& InStage);
	UHierarchicalInstancedStaticMeshComponent* GetComponent(UStaticMesh* InMesh, UMaterialInterface* InMaterial);

private:
	TWeakObjectPtr<UCropSubsystem> Crops;

	// The models looked for so far, with nullptr for the missing ones, so that they are only looked for once.
	UPROPERTY(Transient)
	TMap<FSoftObjectPath, TObjectPtr<UStaticMesh>> Models;

	// Tinted copies of the engine shapes' material, by color.
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UMaterialInstanceDynamic>> Tints;

	// One component per mesh and material pair, kept between rebuilds and emptied instead.
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Components;
};
