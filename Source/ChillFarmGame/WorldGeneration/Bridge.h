#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "BridgePlan.h"

#include "Bridge.generated.h"

class AFarmStation;
class FTileGrid;
class UStaticMeshComponent;


// An old bridge: broken ends and a sign on both banks until it is repaired, then a deck to walk on. Boards, posts
// and rails are models (FarmModels), or engine shapes without them. The game mode spawns one per site.
UCLASS()
class CHILLFARMGAME_API ABridge : public AActor
{
	GENERATED_BODY()

public:
	ABridge();

	void Build(const FBridgeSite& InSite, int32 InIndex, const FTileGrid& InGrid);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void Update();
	void AddModels(double InLength, double InTileSize);
	void AddPart(const TCHAR* InModel, const FVector& InLocation, const FVector& InScale, bool bInRepaired);
	UStaticMeshComponent* AddPart(const FVector& InCentre, const FVector& InSize, const FLinearColor& InColor, bool bInRepaired);

private:
	int32 Index = INDEX_NONE;

	// Shown once it is repaired; the first is the deck, the only part that is solid.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> WholeParts;

	// Shown until then.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> BrokenParts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AFarmStation>> Signs;
};
