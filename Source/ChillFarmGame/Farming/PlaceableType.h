#pragma once

#include "CoreMinimal.h"

#include "FarmCalendar.h"
#include "ItemType.h"

#include "PlaceableType.generated.h"

class UStaticMesh;


// What a placed thing does.
UENUM(BlueprintType)
enum class EPlaceableKind : uint8
{
	Fence,
	// Joins fences and lets the farmer through.
	Gate,
	Sprinkler,
	RainBarrel,
	Beehive,
	PreserveJar,
	Scarecrow,
	Campfire,
	// Turns rotten and spare crops into compost.
	CompostBin,
	// Turns a harvested crop into its seeds.
	SeedMaker,
	// Collects sap from the grown trees beside it.
	SapTap,
	// Catches crabs at the edge of water, one for every bait.
	CrabPot,
	// Planted once, bears fruit every year.
	FruitTree,
	// Workshops (Workshops). The mill, oven, press and churn work at once, the others by the clock.
	Mill,
	BreadOven,
	CiderPress,
	SmokeHouse,
	DryingRack,
	// Cider that waits in it gets better by the week.
	CiderCask,
	ButterChurn,
	// Milk that waits on it becomes cheese, and better cheese.
	CheeseShelf,
	Loom,
	// Lights itself in the dark (LampRules).
	LampPost,
};


// An item that can stand on a tile. The same asset is the item in the backpack and the thing on the ground, so
// picking it up gives back exactly what was placed.
UCLASS(BlueprintType)
class CHILLFARMGAME_API UPlaceableType : public UItemType
{
	GENERATED_BODY()

public:
	// Whether it stops the farmer. A gate never does, so nobody can lock themselves in.
	bool BlocksWalking() const { return Kind != EPlaceableKind::Gate; }

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable")
	EPlaceableKind Kind = EPlaceableKind::Fence;

	// Better versions of the same thing: a sprinkler's reach (Sprinklers::GetCovered).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable", meta = (ClampMin = "1"))
	int32 Tier = 1;

	// What a fruit tree bears, and when.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable")
	TObjectPtr<UItemType> Fruit = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable")
	TArray<EFarmSeason> FruitSeasons;

	// Drawn instead of the engine shapes when set. Not used for fences and gates, which need one mesh per shape.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Placeable")
	TSoftObjectPtr<UStaticMesh> Mesh;
};
