#pragma once

#include "CoreMinimal.h"
#include "TileFarming.h"
#include "FarmTool.generated.h"

class UCropType;


// What the player holds. The tools are always carried; seeds come from the inventory.
UENUM(BlueprintType)
enum class EFarmTool : uint8
{
	Hand,
	Hoe,
	WateringCan,
	Seeds,
	Rod,
};


// One choice on the tool wheel: a tool, or the seeds of one crop.
USTRUCT(BlueprintType)
struct FFarmToolSlot
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Farmer")
	EFarmTool Tool = EFarmTool::Hand;

	// Only for Seeds: which crop gets planted.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Farmer")
	TObjectPtr<const UCropType> Seed = nullptr;

	static FFarmToolSlot MakeTool(EFarmTool InTool) { FFarmToolSlot Slot; Slot.Tool = InTool; return Slot; }
	static FFarmToolSlot MakeSeeds(const UCropType* InCrop) { FFarmToolSlot Slot; Slot.Tool = EFarmTool::Seeds; Slot.Seed = InCrop; return Slot; }

	bool operator==(const FFarmToolSlot& Other) const { return Tool == Other.Tool && Seed == Other.Seed; }
};


// What each tool does. Pure, like TileFarming: they name the action, the caller does it.
namespace FarmTools
{
	// The one action this tool can do: the hand harvests, the hoe tills, the can waters (or is filled, at
	// a water tile), seeds are planted. None when the tile does not allow it.
	CHILLFARMGAME_API TileFarming::EFarmAction ActionFor(EFarmTool InTool, const FTileData& InTile, const TileFarming::FFarmActionInput& InInput);

	// The tool an action is done with.
	CHILLFARMGAME_API EFarmTool ToolFor(TileFarming::EFarmAction InAction);

	CHILLFARMGAME_API FText GetToolName(const FFarmToolSlot& InSlot);
	CHILLFARMGAME_API FText GetToolDescription(EFarmTool InTool);
}
