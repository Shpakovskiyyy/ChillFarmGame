#include "TileFarming.h"

#include "SoilFertility.h"
#include "SoilWater.h"

#include "HAL/IConsoleManager.h"


namespace TileFarmingPrivate
{
	TAutoConsoleVariable<int32> CVarWaterPourAmount(
		TEXT("CFG.Farming.WaterPourAmount"),
		40,
		TEXT("Water added to each farmland tile by one pour of the watering can."));

	TAutoConsoleVariable<int32> CVarRainWaterAmount(
		TEXT("CFG.Farming.RainWaterAmount"),
		50,
		TEXT("Water added to each farmland tile when rain begins."));
}


namespace TileFarming
{
	bool CanTill(const FTileData& InTile)
	{
		// Farmland stays flat: a field on a slope would be one nobody can stand level on.
		if (InTile.HasFlag(ETileFlags::Occupied) || InTile.IsSlope()) return false;
		return InTile.Type == ETileType::Grass || InTile.Type == ETileType::Dirt;
	}

	FTileMutation MakeTill()
	{
		// Only the surface changes. Moisture describes the land and stays as generated; crops and compost change
		// the fertility later.
		return FTileMutation().SetType(ETileType::Farmland);
	}

	int32 GetWaterPourAmount()
	{
		return FMath::Clamp(TileFarmingPrivate::CVarWaterPourAmount.GetValueOnGameThread(), 0, SoilWater::MaxLevel);
	}

	int32 GetRainWaterAmount()
	{
		return FMath::Clamp(TileFarmingPrivate::CVarRainWaterAmount.GetValueOnGameThread(), 0, SoilWater::MaxLevel);
	}

	bool CanWater(const FTileData& InTile)
	{
		return InTile.Type == ETileType::Farmland && InTile.Water < SoilWater::MaxLevel;
	}

	FTileMutation MakeWater(const FTileData& InTile, int32 InAmount)
	{
		return FTileMutation().SetWater(static_cast<uint8>(SoilWater::Add(InTile.Water, InAmount)));
	}

	bool IsActionAllowed(EFarmAction InAction, const FTileData& InTile, const FFarmActionInput& InInput)
	{
		switch (InAction)
		{
			case EFarmAction::Harvest: return InInput.bHasCrop && InInput.bCropRipe;
			case EFarmAction::Pick:    return InInput.bHasPick;
			case EFarmAction::ClearPests: return InInput.bHasCrop && InInput.bCropHasPests;
			case EFarmAction::Till:    return CanTill(InTile);
			case EFarmAction::Plant:   return InTile.Type == ETileType::Farmland && !InInput.bHasCrop && InInput.bHasSeed;
			case EFarmAction::Water:   return CanWater(InTile);
			case EFarmAction::Refill:  return InTile.Type == ETileType::Water && InInput.bCanHasRoom;
			case EFarmAction::ClearWeeds: return InTile.Type == ETileType::Farmland && InInput.bHasWeeds;
			case EFarmAction::Chop:    return InInput.bHasTree;
			case EFarmAction::Mine:    return InInput.bHasRock;
			case EFarmAction::Fish:    return InTile.Type == ETileType::Water;
			case EFarmAction::Fertilize:
				return InTile.Type == ETileType::Farmland && InInput.bHasCompost && (InInput.bCropTakesCompost || InTile.Fertility < SoilFertility::MaxFertility);
			case EFarmAction::DigUp:   return InInput.bHasCrop && !InInput.bCropRipe;
			default:                   return false;
		}
	}

	TArray<EFarmAction> GetAllowedActions(const FTileData& InTile, const FFarmActionInput& InInput)
	{
		// Plant before watering, so a fresh bed takes the seed first and the next click waters it.
		TArray<EFarmAction> Actions;
		for (const auto Action : { EFarmAction::Harvest, EFarmAction::Pick, EFarmAction::ClearWeeds, EFarmAction::ClearPests, EFarmAction::Till, EFarmAction::Plant,
			EFarmAction::Water, EFarmAction::Refill, EFarmAction::Chop, EFarmAction::Mine, EFarmAction::Fertilize, EFarmAction::DigUp })
		{
			if (IsActionAllowed(Action, InTile, InInput)) Actions.Add(Action);
		}
		return Actions;
	}

	EFarmAction ChooseAction(const FTileData& InTile, const FFarmActionInput& InInput)
	{
		const auto Actions = GetAllowedActions(InTile, InInput);
		// The two that only the wheel offers come last.
		if (Actions.IsEmpty() || Actions[0] == EFarmAction::Fertilize || Actions[0] == EFarmAction::DigUp) return EFarmAction::None;
		return Actions[0];
	}

	bool MakeActionMutation(EFarmAction InAction, const FTileData& InTile, FTileMutation& OutMutation,
		FName& OutStep)
	{
		switch (InAction)
		{
			case EFarmAction::Till:
				OutMutation = MakeTill();
				OutStep = TillStep;
				return true;
			case EFarmAction::Water:
				OutMutation = MakeWater(InTile, GetWaterPourAmount());
				OutStep = WaterStep;
				return true;
			case EFarmAction::Fertilize:
				OutMutation = FTileMutation().SetFertility(static_cast<uint8>(SoilFertility::AfterCompost(InTile.Fertility, SoilFertility::MaxFertility)));
				OutStep = FertilizeStep;
				return true;
			default: return false;
		}
	}
}
