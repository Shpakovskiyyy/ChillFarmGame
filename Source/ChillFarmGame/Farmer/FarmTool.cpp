#include "FarmTool.h"

#include "CropType.h"

#define LOCTEXT_NAMESPACE "FarmTool"


namespace FarmTools
{
	TileFarming::EFarmAction ActionFor(EFarmTool InTool, const FTileData& InTile, const TileFarming::FFarmActionInput& InInput)
	{
		using TileFarming::EFarmAction;

		auto Action = EFarmAction::None;
		switch (InTool)
		{
			case EFarmTool::Hand:        Action = EFarmAction::Harvest; break;
			case EFarmTool::Hoe:         Action = EFarmAction::Till;    break;
			case EFarmTool::WateringCan: Action = InTile.Type == ETileType::Water ? EFarmAction::Refill : EFarmAction::Water; break;
			case EFarmTool::Seeds:       Action = EFarmAction::Plant;   break;
			case EFarmTool::Rod:         Action = EFarmAction::Fish;    break;
		}
		return TileFarming::IsActionAllowed(Action, InTile, InInput) ? Action : EFarmAction::None;
	}

	EFarmTool ToolFor(TileFarming::EFarmAction InAction)
	{
		switch (InAction)
		{
			case TileFarming::EFarmAction::Till:   return EFarmTool::Hoe;
			case TileFarming::EFarmAction::Water:
			case TileFarming::EFarmAction::Refill: return EFarmTool::WateringCan;
			case TileFarming::EFarmAction::Plant:  return EFarmTool::Seeds;
			case TileFarming::EFarmAction::Fish:   return EFarmTool::Rod;
			default:                               return EFarmTool::Hand;
		}
	}

	FText GetToolName(const FFarmToolSlot& InSlot)
	{
		switch (InSlot.Tool)
		{
			case EFarmTool::Hand:        return LOCTEXT("Hand", "Hand");
			case EFarmTool::Hoe:         return LOCTEXT("Hoe", "Hoe");
			case EFarmTool::WateringCan: return LOCTEXT("WateringCan", "Watering can");
			case EFarmTool::Rod:         return LOCTEXT("Rod", "Fishing rod");
			case EFarmTool::Seeds:
				return InSlot.Seed
					? FText::Format(LOCTEXT("SeedsOf", "{0} seeds"), InSlot.Seed->DisplayName)
					: LOCTEXT("Seeds", "Seeds");
		}
		return FText::GetEmpty();
	}

	FText GetToolDescription(EFarmTool InTool)
	{
		switch (InTool)
		{
			case EFarmTool::Hand:        return LOCTEXT("HandDesc", "Harvests ripe crops");
			case EFarmTool::Hoe:         return LOCTEXT("HoeDesc", "Tills grass and dirt into farmland");
			case EFarmTool::WateringCan: return LOCTEXT("WateringCanDesc", "Waters dry farmland, once a day. Fill it at any water");
			case EFarmTool::Seeds:       return LOCTEXT("SeedsDesc", "Plants on empty farmland");
			case EFarmTool::Rod:         return LOCTEXT("RodDesc", "Casts into water. Use it again when a fish bites");
		}
		return FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
