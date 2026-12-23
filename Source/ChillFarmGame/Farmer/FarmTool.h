#pragma once

#include "CoreMinimal.h"
#include "TileFarming.h"
#include "FarmTool.generated.h"

class UCropType;
class UPlaceableType;


// What the player holds. The tools are always carried; seeds come from the inventory.
UENUM(BlueprintType)
enum class EFarmTool : uint8
{
	Hand,
	Hoe,
	WateringCan,
	Seeds,
	Axe,
	Pickaxe,
	// Something carried that can be put on a tile: a fence, a sprinkler.
	Placeable,
	Rod,
};


// One choice on the tool wheel: a tool, the seeds of one crop, or a thing to place.
USTRUCT(BlueprintType)
struct FFarmToolSlot
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Farmer")
	EFarmTool Tool = EFarmTool::Hand;

	// Only for Seeds: which crop gets planted.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Farmer")
	TObjectPtr<const UCropType> Seed = nullptr;

	// Only for Placeable: what gets placed.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Farmer")
	TObjectPtr<const UPlaceableType> Item = nullptr;

	static FFarmToolSlot MakeTool(EFarmTool InTool) { FFarmToolSlot Slot; Slot.Tool = InTool; return Slot; }
	static FFarmToolSlot MakeSeeds(const UCropType* InCrop) { FFarmToolSlot Slot; Slot.Tool = EFarmTool::Seeds; Slot.Seed = InCrop; return Slot; }
	static FFarmToolSlot MakePlaceable(const UPlaceableType* InItem) { FFarmToolSlot Slot; Slot.Tool = EFarmTool::Placeable; Slot.Item = InItem; return Slot; }

	bool operator==(const FFarmToolSlot& Other) const { return Tool == Other.Tool && Seed == Other.Seed && Item == Other.Item; }
};


// What each tool does. Pure, like TileFarming: they name the action, the caller does it.
namespace FarmTools
{
	// The one action this tool can do: the hand harvests or pulls weeds, the hoe tills or clears weeds, the can waters (or is filled, at
	// a water tile), seeds are planted, the axe fells trees, the pickaxe breaks rocks. None when the tile does not
	// allow it, and always for a thing to place: that is not a farm action (PlacedThings::Place).
	CHILLFARMGAME_API TileFarming::EFarmAction ActionFor(EFarmTool InTool, const FTileData& InTile, const TileFarming::FFarmActionInput& InInput);

	// The tool an action is done with.
	CHILLFARMGAME_API EFarmTool ToolFor(TileFarming::EFarmAction InAction);

	CHILLFARMGAME_API FText GetToolName(const FFarmToolSlot& InSlot);
	CHILLFARMGAME_API FText GetToolDescription(EFarmTool InTool);
}
