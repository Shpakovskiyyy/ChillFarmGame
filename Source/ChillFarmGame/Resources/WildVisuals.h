#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "WildVisuals.generated.h"

class UInstancedStaticMeshComponent;
class UWildSubsystem;


// Shows berries on bushes, and herbs and mushrooms on the ground, with engine shapes until there is art. One per
// world, spawned by UWildSubsystem. No collision: the bush or the ground is what is clicked.
//
// Changes are gathered and drawn once in the next frame: a new map clears many bushes one by one.
UCLASS(NotPlaceable, Transient)
class AWildVisuals : public AActor
{
	GENERATED_BODY()

public:
	AWildVisuals();

	virtual void Tick(float DeltaSeconds) override;

	void Bind(UWildSubsystem& InWild);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandleChanged(TConstArrayView<FIntPoint> InTiles);
	void RedrawBerries();
	void RedrawForage();
	void RedrawGems();
	UInstancedStaticMeshComponent* MakePart(const TCHAR* InName);
	void SetLook(UInstancedStaticMeshComponent& InPart, const TCHAR* InMesh, const FLinearColor& InColor);

private:
	UPROPERTY(VisibleAnywhere, Category = "Wild")
	TObjectPtr<UInstancedStaticMeshComponent> Berries;

	UPROPERTY(VisibleAnywhere, Category = "Wild")
	TObjectPtr<UInstancedStaticMeshComponent> Stems;

	UPROPERTY(VisibleAnywhere, Category = "Wild")
	TObjectPtr<UInstancedStaticMeshComponent> Caps;

	UPROPERTY(VisibleAnywhere, Category = "Wild")
	TObjectPtr<UInstancedStaticMeshComponent> Herbs;

	UPROPERTY(VisibleAnywhere, Category = "Wild")
	TObjectPtr<UInstancedStaticMeshComponent> Clay;

	// One for each clarity (GemRocks).
	UPROPERTY(VisibleAnywhere, Category = "Wild")
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Gems;

	// The bushes drawn with berries now.
	TSet<FIntPoint> DrawnBushes;
	TSet<FIntPoint> DrawnGems;
	bool bBerriesDirty = false;
	bool bForageDirty = false;
	bool bGemsDirty = false;

	TWeakObjectPtr<UWildSubsystem> Wild;
};
